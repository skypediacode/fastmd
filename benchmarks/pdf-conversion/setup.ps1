# Creates the isolated, disposable environments used by run_benchmark.py.
# Nothing is installed system-wide. Usage: .\setup.ps1 -Work D:\pdfbench
param([Parameter(Mandatory)][string]$Work)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
New-Item -ItemType Directory -Force $Work, "$Work\envs", "$Work\tessdata" | Out-Null

function New-Venv([string]$Name, [string[]]$Packages, [switch]$Cuda) {
    $venv = "$Work\envs\$Name"
    uv venv --quiet --allow-existing --python 3.12 $venv
    $python = "$venv\Scripts\python.exe"
    if ($Cuda) {
        uv pip install --quiet --python $python torch torchvision --index-url https://download.pytorch.org/whl/cu128
    }
    uv pip install --quiet --python $python @Packages
    uv pip freeze --python $python | Set-Content "$Work\envs\$Name.freeze.txt"
    Write-Host "ready: $Name"
}

New-Venv harness     @('psutil==7.1.3', 'pypdfium2==5.16.1', 'pillow')
New-Venv markitdown  @('markitdown[pdf]==0.1.10')
New-Venv pymupdf4llm @('pymupdf4llm==2.3', 'pymupdf==2.3')
New-Venv anydocpy    @('firecrawl-anydoc==0.2.5')
New-Venv docling -Cuda @('docling==2.159.2')
New-Venv marker  -Cuda @('marker-pdf==2.2.1')
New-Venv mineru  -Cuda @('mineru[core]==4.5.6')

# Poppler and Tesseract from conda-forge, through a portable micromamba.
# Delete $Work\envs\native to rebuild it.
if (-not (Test-Path "$Work\mm\Library\bin\micromamba.exe")) {
    New-Item -ItemType Directory -Force "$Work\mm" | Out-Null
    Invoke-WebRequest https://micro.mamba.pm/api/micromamba/win-64/latest -OutFile "$Work\mm.tar.bz2"
    tar -xf "$Work\mm.tar.bz2" -C "$Work\mm"
}
if (-not (Test-Path "$Work\envs\native\Library\bin\tesseract.exe")) {
    & "$Work\mm\Library\bin\micromamba.exe" create --yes --quiet --root-prefix "$Work\mmroot" `
    --prefix "$Work\envs\native" -c conda-forge tesseract poppler
}
# Docling reads Tesseract TSV output, which needs this config beside the models.
New-Item -ItemType Directory -Force "$Work\tessdata\configs" | Out-Null
Set-Content "$Work\tessdata\configs\tsv" 'tessedit_create_tsv 1'
foreach ($lang in 'vie', 'eng', 'osd') {
    $kind = if ($lang -eq 'osd') { 'tessdata' } else { 'tessdata_best' }
    Invoke-WebRequest "https://github.com/tesseract-ocr/$kind/raw/main/$lang.traineddata" -OutFile "$Work\tessdata\$lang.traineddata"
}
