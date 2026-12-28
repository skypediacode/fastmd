"""Run every converter configuration on one PDF; save raw outputs and measurements.

Usage (harness venv from setup.ps1):
  python run_benchmark.py --pdf test.pdf --work WORK [--runs 3] [--only REGEX] [--offline]

Outputs go to outputs/<config>/ and results/measurements.json. Raw outputs are
never edited. Peak memory is the Windows Job Object's peak committed memory for
the whole process tree, plus a 50 ms sample of the summed working set.
"""
import argparse
import ctypes
import json
import os
import pathlib
import re
import shutil
import statistics
import subprocess
import sys
import threading
import time
from ctypes import wintypes

import psutil

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]


class Basic(ctypes.Structure):
    _fields_ = [("t1", ctypes.c_int64), ("t2", ctypes.c_int64), ("LimitFlags", wintypes.DWORD),
                ("min", ctypes.c_size_t), ("max", ctypes.c_size_t), ("procs", wintypes.DWORD),
                ("affinity", ctypes.c_size_t), ("prio", wintypes.DWORD), ("sched", wintypes.DWORD)]


class Extended(ctypes.Structure):
    _fields_ = [("basic", Basic), ("io", ctypes.c_uint64 * 6), ("proc_limit", ctypes.c_size_t),
                ("job_limit", ctypes.c_size_t), ("peak_proc", ctypes.c_size_t),
                ("peak_job", ctypes.c_size_t)]


class Job:
    """Kills stragglers on close and reports the tree's peak commit."""

    def __init__(self):
        k = ctypes.WinDLL("kernel32", use_last_error=True)
        k.CreateJobObjectW.restype = wintypes.HANDLE
        k.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
        k.QueryInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p,
                                                wintypes.DWORD, ctypes.c_void_p]
        k.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
        k.CloseHandle.argtypes = [wintypes.HANDLE]
        self.k = k
        self.handle = k.CreateJobObjectW(None, None)
        info = Extended()
        info.basic.LimitFlags = 0x2000  # KILL_ON_JOB_CLOSE
        k.SetInformationJobObject(self.handle, 9, ctypes.byref(info), ctypes.sizeof(info))

    def add(self, process):
        self.k.AssignProcessToJobObject(self.handle, int(process._handle))

    def peak(self):
        info = Extended()
        self.k.QueryInformationJobObject(self.handle, 9, ctypes.byref(info), ctypes.sizeof(info), None)
        return info.peak_job

    def close(self):
        self.k.CloseHandle(self.handle)


def measure(command, env, log, timeout):
    job = Job()
    peak_rss = [0]
    done = threading.Event()
    with open(log, "wb") as stream:
        start = time.perf_counter()
        # CREATE_SUSPENDED: the process joins the job before it can allocate or exit.
        process = subprocess.Popen(command, env=env, stdout=stream, stderr=subprocess.STDOUT,
                                   cwd=log.parent, creationflags=0x4)
        job.add(process)
        psutil.Process(process.pid).resume()

        def sample():
            while not done.is_set():
                total = 0
                try:
                    root = psutil.Process(process.pid)
                    for p in [root, *root.children(recursive=True)]:
                        total += p.memory_info().rss
                except psutil.Error:
                    pass
                peak_rss[0] = max(peak_rss[0], total)
                done.wait(0.05)

        sampler = threading.Thread(target=sample, daemon=True)
        sampler.start()
        try:
            code = process.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            code = "timeout"
        seconds = time.perf_counter() - start
        done.set()
        sampler.join()
    commit = job.peak()
    job.close()
    return {"exit": code, "seconds": round(seconds, 3), "peak_rss_mb": round(peak_rss[0] / 2**20, 1),
            "peak_commit_mb": round(commit / 2**20, 1)}


def configurations(work):
    """name -> (command, extra env). {pdf} and {dir} are substituted per run."""
    envs = work / "envs"

    def py(env, *args):
        return [str(envs / env / "Scripts" / "python.exe"), "-I", str(HERE / "adapters.py"), *args,
                "{pdf}", "{dir}"]

    def exe(env, name):
        return str(envs / env / "Scripts" / f"{name}.exe")

    native = envs / "native" / "Library" / "bin"
    weavon = str(ROOT / "tools" / "weavon" / "weavon.exe")
    gfm = ["-t", "gfm+tex_math_dollars-tex_math_gfm-raw_html", "--wrap=none", "--eol=lf"]
    docling = [exe("docling", "docling"), "convert", "{pdf}", "--to", "md", "--output", "{dir}",
               "--image-export-mode", "placeholder"]
    marker = [exe("marker", "marker_single"), "{pdf}", "--output_dir", "{dir}"]
    # Never --remote: that uploads the document to mineru.net.
    mineru = [exe("mineru", "mineru-kit"), "parse", "{pdf}", "-o", "{dir}/out.md"]
    cpu = {"CUDA_VISIBLE_DEVICES": "-1"}
    # MinerU runs its ONNX models on DirectML even with CUDA hidden.
    mcpu = {**cpu, "MINERU_DEVICE_MODE": "cpu", "MINERU_MODEL_ONNX_DEVICE": "cpu"}
    tess = {"PATH": f"{native};{os.environ['PATH']}", "TESSDATA_PREFIX": str(work / "tessdata")}
    configs = {
        "anydoc-bundled": ([str(ROOT / "tools/anydoc/x64/fastmd-anydoc.exe"),
                            "--input", "{pdf}", "--output", "{dir}/out.md"], {}),
        "anydoc-patched": ([str(work / "patched" / "fastmd-anydoc.exe"),
                            "--input", "{pdf}", "--output", "{dir}/out.md"], {}),
        "anydoc-workaround-wholedoc": ([str(work / "patched" / "pdfprobe.exe"), "{pdf}",
                                        "{dir}/out.md"], {}),
        "anydoc-upstream-0.2.5": (py("anydocpy", "anydoc"), {}),
        "weavon-default": ([weavon, "{pdf}", "-o", "{dir}/out.md"], {}),
        "weavon-gfm": ([weavon, "{pdf}", "--sandbox", *gfm, "-o", "{dir}/out.md"], {}),
        "weavon-extract": ([weavon, "extract", "{pdf}", "-o", "{dir}/out.md"], {}),
        "weavon-ocr-tesseract": ([weavon, "extract", "{pdf}", "--timeout", "600", "--ocr",
                                  # Weavon reads backslashes in --ocr as escapes.
                                  " ".join(p.as_posix() for p in (
                                      envs / "harness/Scripts/python.exe", HERE / "ocr_page.py",
                                      native / "tesseract.exe", work / "tessdata")),
                                  "-o", "{dir}/out.md"], {}),
        "markitdown": ([exe("markitdown", "markitdown"), "{pdf}", "-o", "{dir}/out.md"], {}),
        "pymupdf4llm-default": (py("pymupdf4llm", "pymupdf4llm"), {}),
        "pymupdf4llm-images": (py("pymupdf4llm", "pymupdf4llm", "--images"), {}),
        "pymupdf4llm-ocr-vie": (py("pymupdf4llm", "pymupdf4llm", "--force-ocr"),
                                {"TESSDATA_PREFIX": str(work / "tessdata")}),
        "docling-default-cpu": (docling, cpu),
        "docling-default-gpu": (docling, {}),
        "docling-native-cpu": ([*docling, "--no-ocr"], cpu),
        "docling-native-gpu": ([*docling, "--no-ocr"], {}),
        "docling-formula-cpu": ([*docling, "--no-ocr", "--enrich-formula"], cpu),
        "docling-tesseract-vie": ([*docling, "--ocr-mode", "full_page", "--ocr-engine", "tesseract",
                                   "--ocr-lang", "vie,eng"], {**cpu, **tess}),
        "marker-noocr-cpu": ([*marker, "--mode", "no_ocr"], cpu),
        "marker-default-cpu": (marker, cpu),
        "marker-default-gpu": (marker, {}),
        "mineru-flash": ([*mineru, "--tier", "flash"], mcpu),
        "mineru-basic-cpu": ([*mineru, "--tier", "basic"], mcpu),
        "mineru-basic-gpu": ([*mineru, "--tier", "basic"], {}),
        "mineru-basic-ocr-gpu": ([*mineru, "--tier", "basic", "--ocr-mode", "ocr"], {}),
        "mineru-standard-gpu": ([*mineru, "--tier", "standard"], {}),
        "poppler": ([str(native / "pdftotext.exe"), "-enc", "UTF-8", "{pdf}", "{dir}/out.md"], {}),
        "poppler-layout": ([str(native / "pdftotext.exe"), "-enc", "UTF-8", "-layout", "{pdf}",
                            "{dir}/out.md"], {}),
        "tesseract-vie-eng": (py("harness", "tesseract", "--tesseract", str(native / "tesseract.exe"),
                                 "--tessdata", str(work / "tessdata")), {}),
    }
    return configs


def environment(work, offline):
    env = dict(os.environ)
    env.update({
        "PYTHONUTF8": "1",
        "HF_HOME": str(work / "models" / "hf"),
        "TORCH_HOME": str(work / "models" / "torch"),
        "MODEL_CACHE_DIR": str(work / "models" / "datalab"),
        "MINERU_TOOLS_CONFIG_JSON": str(work / "models" / "mineru.json"),
        "MODELSCOPE_CACHE": str(work / "models" / "modelscope"),
        "HF_HUB_DISABLE_TELEMETRY": "1",
        "DO_NOT_TRACK": "1",
        "MINERU_HOME": str(work / "models" / "mineru-home"),
        "MINERU_TELEMETRY_DISABLED": "1",
    })
    if offline:
        env.update({"HF_HUB_OFFLINE": "1", "TRANSFORMERS_OFFLINE": "1"})
    return env


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--pdf", type=pathlib.Path, required=True)
    parser.add_argument("--work", type=pathlib.Path, required=True)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--only", default=".*")
    parser.add_argument("--offline", action="store_true", help="block model downloads")
    parser.add_argument("--timeout", type=int, default=3600)
    parser.add_argument("--label", default="measurements", help="results/<label>.json")
    parser.add_argument("--outputs", type=pathlib.Path, default=HERE / "outputs")
    args = parser.parse_args()

    results_file = HERE / "results" / f"{args.label}.json"
    results_file.parent.mkdir(exist_ok=True)
    results = json.loads(results_file.read_text("utf-8")) if results_file.exists() else {}
    work = args.work.resolve()
    for name, (command, extra) in configurations(work).items():
        if not re.search(args.only, name):
            continue
        target = args.outputs.resolve() / name
        runs = []
        for index in range(args.runs):
            shutil.rmtree(target, ignore_errors=True)
            target.mkdir(parents=True)
            substituted = [part.replace("{pdf}", str(args.pdf.resolve())).replace("{dir}", str(target))
                           for part in command]
            if not pathlib.Path(substituted[0]).exists():
                runs = [{"exit": "missing executable"}]
                break
            run = measure(substituted, {**environment(work, args.offline), **extra},
                          target / "run.log", args.timeout)
            runs.append(run)
            print(name, index + 1, run, flush=True)
            if run["exit"] != 0:
                break
        # Keep machine-specific paths (and the user name in them) out of the results.
        def portable(text):
            for real, alias in ((str(work), "<work>"), (str(ROOT), "<repo>")):
                text = text.replace(real, alias).replace(real.replace("\\", "/"), alias)
            return re.sub(r"<work>[^;]*;" + re.escape(os.environ["PATH"]), "<work>/envs/native;<PATH>", text)

        entry = {"command": [portable(c) for c in command],
                 "env": {k: portable(v) for k, v in extra.items()}, "offline": args.offline, "runs": runs}
        if runs and all(r.get("exit") == 0 for r in runs):
            entry["median_seconds"] = statistics.median(r["seconds"] for r in runs)
            entry["peak_rss_mb"] = max(r["peak_rss_mb"] for r in runs)
            entry["peak_commit_mb"] = max(r["peak_commit_mb"] for r in runs)
        results[name] = entry
        results_file.write_text(json.dumps(results, indent=1), encoding="utf-8")


if __name__ == "__main__":
    sys.exit(main())
