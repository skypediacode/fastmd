# Measures startup time, idle private working set and installed size for the
# FastMD editor comparison. Run with PowerShell 7 (pwsh). Results go to
# benchmarks/results/*.json; the report summarises them.
[CmdletBinding()]
param(
    [ValidateSet('Size', 'Startup', 'Idle', 'All')]
    [string]$Mode = 'All',
    [string[]]$Apps,
    [Parameter(Mandatory)][string]$NotepadPlusPlusDir,
    [int]$Warmup = 2,
    [int]$Runs = 10,
    [int]$IdleSamples = 3,
    [int]$SettleSeconds = 30,
    [int]$IdleSampleSpacingSeconds = 5,
    [int]$TimeoutSeconds = 60,
    # Idle mode: by default the app is launched with no document (cold start to an empty window).
    # Startup always passes the fixture. -OpenFixture makes Idle pass it too (earlier protocol).
    [switch]$OpenFixture
)

$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
$fixture = (Resolve-Path (Join-Path $repo 'benchmarks\fixtures\benchmark-fixture.md')).Path
$fixtureName = Split-Path $fixture -Leaf
$resultsDir = Join-Path $repo 'benchmarks\results'
New-Item -ItemType Directory -Force -Path $resultsDir | Out-Null

# Dir: install folder whose processes are owned by the app (matched by ExecutablePath).
# Marker: command-line token that isolates an app's processes (used for VS Code's clean profile).
# Procs: process names that may own the document window.
$vscodeProfile = 'C:\temp\vscode-test'
$specs = @(
    @{ Name = 'FastMD'; Exe = 'E:\myApps\fastmd\dist\FastMD\FastMD.exe'; Args = @(); Dir = 'E:\myApps\fastmd\dist\FastMD'; SizeDir = 'E:\myApps\fastmd\dist\FastMD'; Procs = @('FastMD') }
    @{ Name = 'Notepad'; Exe = 'C:\WINDOWS\system32\notepad.exe'; Args = @(); Dir = 'C:\Program Files\WindowsApps\Microsoft.WindowsNotepad_11.2609.11.0_x64__8wekyb3d8bbwe'; SizeDir = 'C:\Program Files\WindowsApps\Microsoft.WindowsNotepad_11.2609.11.0_x64__8wekyb3d8bbwe'; Procs = @('Notepad') }
    @{ Name = 'Notepad++'; Exe = (Join-Path $NotepadPlusPlusDir 'notepad++.exe'); Args = @(); Dir = $NotepadPlusPlusDir; SizeDir = $NotepadPlusPlusDir; Procs = @('notepad++') }
    @{ Name = 'VS Code'; Exe = 'C:\Program Files\Microsoft VS Code\bin\code.cmd'; Shim = $true; Args = @('--user-data-dir', $vscodeProfile, '--extensions-dir', $vscodeProfile); Dir = $null; Marker = 'vscode-test'; SizeDir = 'C:\Program Files\Microsoft VS Code'; Procs = @('Code') }
    @{ Name = 'Zed'; Exe = 'C:\Users\holet\AppData\Local\Programs\Zed\bin\zed.exe'; Args = @('-n'); Dir = 'C:\Users\holet\AppData\Local\Programs\Zed'; SizeDir = 'C:\Users\holet\AppData\Local\Programs\Zed'; Procs = @('Zed', 'zed') }
    @{ Name = 'MarkText'; Exe = 'C:\Users\holet\AppData\Local\Programs\marktext\marktext.exe'; Args = @(); Dir = 'C:\Users\holet\AppData\Local\Programs\marktext'; SizeDir = 'C:\Users\holet\AppData\Local\Programs\marktext'; Procs = @('marktext') }
    @{ Name = 'Typora'; Exe = 'C:\Users\holet\AppData\Local\Programs\Typora\Typora.exe'; Args = @(); Dir = 'C:\Users\holet\AppData\Local\Programs\Typora'; SizeDir = 'C:\Users\holet\AppData\Local\Programs\Typora'; Procs = @('Typora') }
    @{ Name = 'Markdown Monster'; Exe = 'C:\Program Files\Markdown Monster\MarkdownMonster.exe'; Args = @(); Dir = 'C:\Program Files\Markdown Monster'; SizeDir = 'C:\Program Files\Markdown Monster'; Procs = @('MarkdownMonster') }
)
if ($Apps) { $specs = @($specs | Where-Object { $Apps -contains $_.Name }) }

if (-not ('FastMdWindowProbe' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class FastMdWindowProbe
{
    private delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] private static extern bool EnumWindows(EnumProc cb, IntPtr lParam);
    [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern int GetWindowTextLengthW(IntPtr hWnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern int GetWindowTextW(IntPtr hWnd, StringBuilder s, int n);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    // Returns "pid<TAB>title" for every visible top-level window with a title.
    public static string[] VisibleTitles()
    {
        var list = new List<string>();
        EnumWindows((h, l) =>
        {
            if (!IsWindowVisible(h)) return true;
            int len = GetWindowTextLengthW(h);
            if (len <= 0) return true;
            var sb = new StringBuilder(len + 1);
            GetWindowTextW(h, sb, sb.Capacity);
            uint pid;
            GetWindowThreadProcessId(h, out pid);
            list.Add(pid + "\t" + sb.ToString());
            return true;
        }, IntPtr.Zero);
        return list.ToArray();
    }
}
'@
}

function Get-OwnedProcesses {
    param($Spec)
    $all = @(Get-CimInstance -ClassName Win32_Process -Property ProcessId, ParentProcessId, Name, ExecutablePath, CommandLine)
    $owned = @{}
    foreach ($p in $all) {
        $hit = $false
        if ($Spec.Dir -and $p.ExecutablePath -and $p.ExecutablePath.StartsWith($Spec.Dir, [StringComparison]::OrdinalIgnoreCase)) { $hit = $true }
        if ($Spec.Marker -and $p.CommandLine -and $p.CommandLine.Contains($Spec.Marker)) { $hit = $true }
        if ($hit) { $owned[[int]$p.ProcessId] = $p }
    }
    # Helper processes (renderers, GPU, WebView2) are children of an owned process.
    $changed = $true
    while ($changed) {
        $changed = $false
        foreach ($p in $all) {
            if (-not $owned.ContainsKey([int]$p.ProcessId) -and $owned.ContainsKey([int]$p.ParentProcessId)) {
                $owned[[int]$p.ProcessId] = $p; $changed = $true
            }
        }
    }
    $owned.Values
}

function Start-BenchApp {
    param($Spec)
    $arguments = @($Spec.Args)
    if ($script:OpenDocument) { $arguments += $fixture }
    if ($Spec.Shim) {
        Start-Process -FilePath $Spec.Exe -ArgumentList $arguments -WindowStyle Hidden | Out-Null
    } else {
        Start-Process -FilePath $Spec.Exe -ArgumentList $arguments | Out-Null
    }
}

# Readiness: a visible top-level window owned by a process of this app that started
# after the launch.
# Without a document (Idle, default): the first titled window is ready. A title naming the
# fixture means the app restored it from a previous session; the run is flagged Restored.
# With a document (Startup, or Idle with -OpenFixture): the window must name the fixture.
function Wait-BenchReady {
    param($Spec, [datetime]$LaunchTime, [System.Diagnostics.Stopwatch]$Clock)
    while ($Clock.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
        foreach ($entry in [FastMdWindowProbe]::VisibleTitles()) {
            $tab = $entry.IndexOf("`t")
            $windowPid = [int]$entry.Substring(0, $tab)
            $title = $entry.Substring($tab + 1)
            $restored = $title -like "*$fixtureName*"
            if ($script:OpenDocument -and -not $restored) { continue }
            $proc = Get-Process -Id $windowPid -ErrorAction SilentlyContinue
            if (-not $proc) { continue }
            if ($Spec.Procs -notcontains $proc.ProcessName) { continue }
            if ($proc.StartTime -lt $LaunchTime.AddMilliseconds(-100)) { continue }
            return [pscustomobject]@{ Ms = $Clock.Elapsed.TotalMilliseconds; Title = $title; Restored = $restored }
        }
        Start-Sleep -Milliseconds 5
    }
    return $null
}

function Stop-BenchApp {
    param($Spec)
    $owned = @(Get-OwnedProcesses $Spec)
    foreach ($o in $owned) {
        $proc = Get-Process -Id $o.ProcessId -ErrorAction SilentlyContinue
        if ($proc -and $proc.MainWindowHandle -ne 0) { [void]$proc.CloseMainWindow() }
    }
    $deadline = (Get-Date).AddSeconds(8)
    while ((Get-Date) -lt $deadline) {
        if (@(Get-OwnedProcesses $Spec).Count -eq 0) { break }
        Start-Sleep -Milliseconds 200
    }
    foreach ($o in @(Get-OwnedProcesses $Spec)) { Stop-Process -Id $o.ProcessId -Force -ErrorAction SilentlyContinue }
    $deadline = (Get-Date).AddSeconds(5)
    while ((Get-Date) -lt $deadline -and @(Get-OwnedProcesses $Spec).Count -gt 0) { Start-Sleep -Milliseconds 200 }
    return (@(Get-OwnedProcesses $Spec).Count -eq 0)
}

# Private working set per process via QueryWorkingSet/QueryWorkingSetEx (valid pages that
# are not shared). Used instead of the "Working Set - Private" performance counter, whose
# instance-to-PID mapping dropped processes in testing.
if (-not ('PrivateWsProbe' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class PrivateWsProbe
{
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    [DllImport("psapi.dll", SetLastError = true)] static extern bool QueryWorkingSet(IntPtr h, IntPtr buf, uint cb);
    [DllImport("psapi.dll", SetLastError = true)] static extern bool QueryWorkingSetEx(IntPtr h, IntPtr buf, uint cb);

    // Returns private working set in bytes, -1 if the process cannot be opened, -2 if unreadable.
    public static long PrivateBytes(int pid)
    {
        IntPtr h = OpenProcess(0x0410, false, pid);
        if (h == IntPtr.Zero) return -1;
        try
        {
            int ps = IntPtr.Size;
            int size = 1 << 20;
            IntPtr buf;
            while (true)
            {
                buf = Marshal.AllocHGlobal(size);
                if (QueryWorkingSet(h, buf, (uint)size)) break;
                Marshal.FreeHGlobal(buf);
                if (Marshal.GetLastWin32Error() != 24) return -2;
                size *= 2;
            }
            int n = (int)Marshal.ReadIntPtr(buf).ToInt64();
            var addrs = new long[n];
            for (int i = 0; i < n; i++)
                addrs[i] = Marshal.ReadIntPtr(buf, ps + i * ps).ToInt64() & ~0xFFFL;
            Marshal.FreeHGlobal(buf);

            long priv = 0;
            const int chunk = 4096;
            for (int start = 0; start < n; start += chunk)
            {
                int count = Math.Min(chunk, n - start);
                int bytes = count * 2 * ps;
                IntPtr b2 = Marshal.AllocHGlobal(bytes);
                for (int i = 0; i < count; i++)
                {
                    Marshal.WriteIntPtr(b2, i * 2 * ps, new IntPtr(addrs[start + i]));
                    Marshal.WriteIntPtr(b2, i * 2 * ps + ps, IntPtr.Zero);
                }
                if (QueryWorkingSetEx(h, b2, (uint)bytes))
                {
                    for (int i = 0; i < count; i++)
                    {
                        long attr = Marshal.ReadIntPtr(b2, i * 2 * ps + ps).ToInt64();
                        if ((attr & 1L) != 0 && (attr & (1L << 15)) == 0) priv++;
                    }
                }
                Marshal.FreeHGlobal(b2);
            }
            return priv * 4096L;
        }
        finally { CloseHandle(h); }
    }
}
'@
}

function Get-PrivateWorkingSetMiB {
    param([int[]]$ProcessIds)
    $total = 0L; $count = 0; $unreadable = 0
    foreach ($id in $ProcessIds) {
        $bytes = [PrivateWsProbe]::PrivateBytes($id)
        if ($bytes -lt 0) { $unreadable++; continue }
        $total += $bytes; $count++
    }
    [pscustomobject]@{ MiB = [math]::Round($total / 1MB, 2); Processes = $count; Unreadable = $unreadable }
}

function Measure-Size {
    param($Spec)
    if (-not (Test-Path -LiteralPath $Spec.SizeDir)) {
        return [pscustomobject]@{ App = $Spec.Name; Dir = $Spec.SizeDir; Bytes = $null; MiB = $null; Files = 0; Errors = 1 }
    }
    $errors = @()
    $files = @(Get-ChildItem -LiteralPath $Spec.SizeDir -Recurse -File -Force -ErrorAction SilentlyContinue -ErrorVariable +errors)
    $bytes = [long](($files | Measure-Object -Property Length -Sum).Sum)
    [pscustomobject]@{ App = $Spec.Name; Dir = $Spec.SizeDir; Bytes = $bytes; MiB = [math]::Round($bytes / 1MB, 1); Files = $files.Count; Errors = $errors.Count }
}

function Measure-Startup {
    param($Spec)
    $script:OpenDocument = $true
    $rows = @()
    for ($i = 1; $i -le $Warmup + $Runs; $i++) {
        if (@(Get-OwnedProcesses $Spec).Count -gt 0) { [void](Stop-BenchApp $Spec) }
        $launch = Get-Date
        $clock = [System.Diagnostics.Stopwatch]::StartNew()
        Start-BenchApp $Spec
        $ready = Wait-BenchReady -Spec $Spec -LaunchTime $launch -Clock $clock
        $closed = Stop-BenchApp $Spec
        $ms = $null; $title = $null; $restored = $false
        if ($ready) { $ms = [math]::Round($ready.Ms, 1); $title = $ready.Title; $restored = [bool]$ready.Restored }
        $rows += [pscustomobject]@{ App = $Spec.Name; Phase = $(if ($i -le $Warmup) { 'warmup' } else { 'measured' }); Run = $i; Ms = $ms; Title = $title; Restored = $restored; ClosedCleanly = $closed }
        Write-Host ("{0} run {1}: {2} ms  closed={3}  restored={4}  [{5}]" -f $Spec.Name, $i, $ms, $closed, $restored, $title)
    }
    $rows
}

function Measure-Idle {
    param($Spec)
    $script:OpenDocument = [bool]$OpenFixture
    if (@(Get-OwnedProcesses $Spec).Count -gt 0) { [void](Stop-BenchApp $Spec) }
    $launch = Get-Date
    $clock = [System.Diagnostics.Stopwatch]::StartNew()
    Start-BenchApp $Spec
    $ready = Wait-BenchReady -Spec $Spec -LaunchTime $launch -Clock $clock
    if (-not $ready) {
        [void](Stop-BenchApp $Spec)
        return [pscustomobject]@{ App = $Spec.Name; Ready = $false; Samples = @() }
    }
    Start-Sleep -Seconds $SettleSeconds
    $samples = @()
    for ($s = 1; $s -le $IdleSamples; $s++) {
        if ($s -gt 1) { Start-Sleep -Seconds $IdleSampleSpacingSeconds }
        $owned = @(Get-OwnedProcesses $Spec)
        $ws = Get-PrivateWorkingSetMiB -ProcessIds ([int[]]($owned | ForEach-Object { $_.ProcessId }))
        $samples += [pscustomobject]@{ Sample = $s; MiB = $ws.MiB; Processes = $ws.Processes; Unreadable = $ws.Unreadable; OwnedProcesses = $owned.Count }
        Write-Host ("{0} idle sample {1}: {2} MiB across {3} processes" -f $Spec.Name, $s, $ws.MiB, $owned.Count)
    }
    # Visible top-level windows of the app at the last sample, so the idle state can be verified.
    $ownedIds = @(Get-OwnedProcesses $Spec | ForEach-Object { [int]$_.ProcessId })
    $windowTitles = @(foreach ($entry in [FastMdWindowProbe]::VisibleTitles()) {
        $tab = $entry.IndexOf("`t")
        if ($ownedIds -contains [int]$entry.Substring(0, $tab)) { $entry.Substring($tab + 1) }
    })
    [void](Stop-BenchApp $Spec)
    [pscustomobject]@{ App = $Spec.Name; Ready = $true; Restored = [bool]$ready.Restored; ReadyMs = [math]::Round($ready.Ms, 1); Title = $ready.Title; WindowTitles = $windowTitles; Samples = $samples }
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$result = [ordered]@{
    Started = (Get-Date).ToString('o')
    Fixture = $fixture
    Settings = [ordered]@{ Warmup = $Warmup; Runs = $Runs; IdleSamples = $IdleSamples; SettleSeconds = $SettleSeconds; TimeoutSeconds = $TimeoutSeconds; OpenFixture = [bool]$OpenFixture }
    Size = @(); Startup = @(); Idle = @()
}

if ($Mode -in 'Size', 'All') {
    foreach ($spec in $specs) { $result['Size'] += @(Measure-Size $spec) }
}
if ($Mode -in 'Startup', 'Idle', 'All') {
    New-Item -ItemType Directory -Force -Path $vscodeProfile | Out-Null
    foreach ($spec in $specs) {
        if ($Mode -in 'Startup', 'All') { $result['Startup'] += @(Measure-Startup $spec) }
        if ($Mode -in 'Idle', 'All') { $result['Idle'] += @(Measure-Idle $spec) }
    }
}

$out = Join-Path $resultsDir "raw-$stamp.json"
$result | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $out -Encoding UTF8
Write-Host "Wrote $out"
