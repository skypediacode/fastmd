# sync-bundled-tools.ps1
#
# THE single place to change the version of an external tool FastMD bundles.
#
# To upgrade a tool: change one number in the param block below, then run
#   .\scripts\sync-bundled-tools.ps1
# (or just run a release build - every packaging path calls this script).
#
# Everything else - downloading, extracting, rebuilding, re-pinning the
# SHA-256, and the version strings in Help > Licenses - follows from that
# number. See dev-docs/BUNDLED_TOOLS.md.
param(
    # Weavon ships prebuilt Windows binaries, so this is a GitHub release tag
    # (without its leading "v"). Change it together with the archive digest
    # below, copied from that release's SHA256SUMS.txt.
    # Releases: https://github.com/weavon/weavon/releases
    [string]$WeavonVersion = "0.3.2",
    [string]$WeavonArchiveSha256 = "92f5db52bcf80481eea0c924f81c9cc408882e97c93b972f79776dee196345d9",
    [string]$WeavonCommit = "41bbdc4b3bd28f93251314496dbd6c2b802cecfb",

    # AnyDoc is a crates.io *library*, so there is no binary to download: this
    # pins the crate that tools\anydoc-wrapper compiles against, and the
    # wrapper is rebuilt locally with cargo.
    # Versions: https://crates.io/crates/anydoc/versions
    [string]$AnyDocVersion = "0.2.5",

    [ValidateSet("all", "weavon", "anydoc")]
    [string]$Tool = "all",

    # Both converters must match the architecture of the FastMD package.
    [ValidateSet("x64", "arm64")]
    [string]$Architecture = "x64",

    # Re-fetch / rebuild even when the pinned version is already in place.
    [switch]$Force,

    # Report the latest upstream release of each tool and exit, changing
    # nothing. This is the "is there a new version?" check.
    [switch]$Check
)

$ErrorActionPreference = "Stop"
# Invoke-WebRequest is roughly an order of magnitude slower with the progress
# bar enabled.
$ProgressPreference = "SilentlyContinue"

$Root = Split-Path $PSScriptRoot -Parent

function Get-Stamp([string]$path) {
    if (Test-Path $path) { return (Get-Content $path -Raw).Trim() }
    return ""
}

function Set-Pin([string]$dir, [string]$version, [string]$exe) {
    Set-Content (Join-Path $dir "VERSION.txt") $version -NoNewline
    $hash = (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant()
    Set-Content (Join-Path $dir "SHA256.txt") $hash -NoNewline
    Write-Host ("  Pinned {0} -> {1}" -f $version, $hash.Substring(0, 16)) -ForegroundColor DarkGray
}

function Sync-Weavon {
    $dir   = Join-Path $Root "tools\weavon"
    $exe   = Join-Path $dir "weavon.exe"
    $stamp = Join-Path $dir "VERSION.txt"
    $hashFile = Join-Path $dir "SHA256.txt"

    # tools\pandoc was this script's previous converter directory. Weavon
    # replaced it; remove the stale ~230MB binary so no build can stage it.
    $legacy = Join-Path $Root "tools\pandoc"
    if (Test-Path $legacy) {
        Remove-Item $legacy -Recurse -Force
        Write-Host "  Removed obsolete tools\pandoc." -ForegroundColor DarkGray
    }

    $installed = Get-Stamp $stamp
    $pinnedExeHash = (Get-Stamp $hashFile).ToLowerInvariant()
    if (!$Force -and (Test-Path $exe) -and $installed -eq $WeavonVersion -and $pinnedExeHash -and
        (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant() -eq $pinnedExeHash) {
        Write-Host "  Weavon $WeavonVersion already bundled." -ForegroundColor DarkGray
        return
    }

    $asset   = "weavon-v$WeavonVersion-x86_64-pc-windows-msvc"
    $url     = "https://github.com/weavon/weavon/releases/download/v$WeavonVersion/$asset.zip"
    $zip     = Join-Path $dir "$asset.zip"
    $extract = Join-Path $dir "_extract"

    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    Write-Host "  Downloading Weavon $WeavonVersion (~7MB)..." -ForegroundColor Cyan
    try {
        Invoke-WebRequest -Uri $url -OutFile $zip -UseBasicParsing
    } catch {
        throw "Could not download $url`nCheck that Weavon $WeavonVersion exists at https://github.com/weavon/weavon/releases"
    }

    try {
        # The pin is the archive digest published in the release's SHA256SUMS.txt.
        # A mismatch means a different or altered archive: never install it.
        $archiveHash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($archiveHash -ne $WeavonArchiveSha256.ToLowerInvariant()) {
            throw "SHA-256 mismatch for $asset.zip: expected $WeavonArchiveSha256, got $archiveHash"
        }

        if (Test-Path $extract) { Remove-Item $extract -Recurse -Force }
        Expand-Archive -Path $zip -DestinationPath $extract -Force
        $found = Get-ChildItem $extract -Recurse -Filter "weavon.exe" | Select-Object -First 1
        if (-not $found) { throw "weavon.exe not found inside $url" }
        $releaseRoot = $found.DirectoryName

        # The executable plus every licence and notice the release ships with
        # it. The release README is documentation, not a notice, and stays out.
        $licenceDir = Join-Path $dir "third_party"
        if (Test-Path $licenceDir) { Remove-Item $licenceDir -Recurse -Force }
        Copy-Item $found.FullName -Destination $exe -Force
        foreach ($name in @("LICENSE-MIT", "LICENSE-APACHE", "THIRD_PARTY_NOTICES.md", "THIRD_PARTY_LICENSES.html")) {
            $source = Join-Path $releaseRoot $name
            if (!(Test-Path $source)) { throw "$name not found inside $url" }
            Copy-Item $source -Destination (Join-Path $dir $name) -Force
        }
        $licences = Join-Path $releaseRoot "third_party"
        if (!(Test-Path $licences)) { throw "third_party not found inside $url" }
        Copy-Item $licences -Destination $dir -Recurse -Force
    } finally {
        if (Test-Path $zip)     { Remove-Item $zip -Force }
        if (Test-Path $extract) { Remove-Item $extract -Recurse -Force }
    }

    # Weavon also prints the Pandoc version it is compatible with; the first
    # number on the line is Weavon's own.
    $probe = (& $exe --version 2>$null | Select-Object -First 1)
    if ($probe -notmatch ('^weavon\s+' + [regex]::Escape($WeavonVersion) + '\b')) {
        throw "Downloaded weavon.exe reports '$probe' but $WeavonVersion was requested."
    }
    Write-Host "  Weavon $WeavonVersion installed." -ForegroundColor Green
    Set-Pin $dir $WeavonVersion $exe
}

function Sync-Arm64Weavon {
    $dir = Join-Path $Root "tools\weavon-arm64"
    $exe = Join-Path $dir "weavon.exe"
    $hashFile = Join-Path $dir "SHA256.txt"
    $stamp = Join-Path $dir "VERSION.txt"
    $runtime = Join-Path $dir "vcruntime140.dll"
    $runtimeHashFile = Join-Path $dir "VCRUNTIME140.SHA256.txt"
    if (!$Force -and (Test-Path $exe) -and (Test-Path $runtime) -and (Test-Path $runtimeHashFile) -and
        (Get-Stamp $stamp) -eq "$WeavonVersion $WeavonCommit" -and
        (Get-Stamp $hashFile) -eq (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant() -and
        (Get-Stamp $runtimeHashFile) -eq (Get-FileHash $runtime -Algorithm SHA256).Hash.ToLowerInvariant()) {
        Write-Host "  Weavon $WeavonVersion arm64 already built." -ForegroundColor DarkGray
        return
    }
    $redistRoot = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Redist\MSVC"
    $runtimeSource = Get-ChildItem $redistRoot -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^\d+\.\d+\.\d+$' } |
        Sort-Object { [version]$_.Name } -Descending |
        ForEach-Object { Join-Path $_.FullName "arm64\Microsoft.VC143.CRT\vcruntime140.dll" } |
        Where-Object { Test-Path $_ } |
        Select-Object -First 1
    if (-not $runtimeSource) {
        throw "Official ARM64 Microsoft VC143 redist runtime vcruntime140.dll was not found."
    }
    if (!$Force -and (Test-Path $exe) -and
        (Get-Stamp $stamp) -eq "$WeavonVersion $WeavonCommit" -and
        (Get-Stamp $hashFile) -eq (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant()) {
        Copy-Item $runtimeSource $runtime -Force
        Set-Content $runtimeHashFile (Get-FileHash $runtime -Algorithm SHA256).Hash.ToLowerInvariant() -NoNewline
        Write-Host "  Installed the matching ARM64 VC redist runtime for Weavon." -ForegroundColor Green
        return
    }
    $source = Join-Path $Root "build-weavon-source"
    if (!(Test-Path (Join-Path $source ".git"))) {
        & git clone --no-checkout https://github.com/weavon/weavon.git $source
        if ($LASTEXITCODE -ne 0) { throw "Cannot clone Weavon source" }
    }
    & git -C $source fetch --force origin "refs/tags/v${WeavonVersion}:refs/tags/v${WeavonVersion}"
    if ($LASTEXITCODE -ne 0) { throw "Cannot fetch Weavon tag" }
    $resolved = (& git -C $source rev-parse "refs/tags/v${WeavonVersion}^{commit}").Trim()
    if ($LASTEXITCODE -ne 0 -or $resolved -ne $WeavonCommit) { throw "Weavon tag does not match pinned commit $WeavonCommit" }
    & git -C $source checkout --detach $WeavonCommit
    if ($LASTEXITCODE -ne 0) { throw "Cannot check out Weavon commit" }
    if (& git -C $source status --porcelain --untracked-files=all) { throw "Weavon source cache has local changes" }
    $oldFlags = $env:RUSTFLAGS
    $oldZopfli = $env:WEAVON_ZOPFLI
    # Build with the compiler upstream releases with.
    $channel = [regex]::Match((Get-Content (Join-Path $source "rust-toolchain.toml") -Raw), 'channel\s*=\s*"([^"]+)"').Groups[1].Value
    $installed = if ($channel) { & rustup target list --installed --toolchain $channel 2>$null }
    if ($installed -notcontains "aarch64-pc-windows-msvc") {
        throw "The Weavon build requires Rust $channel. Run: rustup toolchain install $channel --profile minimal --target aarch64-pc-windows-msvc"
    }
    Push-Location $source
    try {
        $cargoHome = if ($env:CARGO_HOME) { $env:CARGO_HOME } else { Join-Path $env:USERPROFILE ".cargo" }
        $env:WEAVON_ZOPFLI = "1"
        $env:RUSTFLAGS = "-Cllvm-args=-homogeneous-prolog-epilog -Cllvm-args=-machine-outliner-reruns=1 -C link-arg=/OPT:REF -C link-arg=/OPT:ICF=5 -C link-arg=/INCREMENTAL:NO -C link-arg=/DEBUG:NONE --remap-path-prefix=$cargoHome\registry\src\= --remap-path-prefix=$source=w"
        & cargo "+$channel" build --locked --profile dist --target aarch64-pc-windows-msvc -p weavon-cli --bin weavon
        if ($LASTEXITCODE -ne 0) { throw "Weavon ARM64 build failed" }
    } finally {
        Pop-Location
        $env:RUSTFLAGS = $oldFlags
        $env:WEAVON_ZOPFLI = $oldZopfli
    }
    $built = Join-Path $source "target\aarch64-pc-windows-msvc\dist\weavon.exe"
    if (!(Test-Path $built)) { throw "Weavon build did not produce $built" }
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    Copy-Item $built $exe -Force
    Set-Content $stamp "$WeavonVersion $WeavonCommit" -NoNewline
    Set-Content $hashFile (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant() -NoNewline

    $redistRoot = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Redist\MSVC"
    $runtimeSource = Get-ChildItem $redistRoot -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^\d+\.\d+\.\d+$' } |
        Sort-Object { [version]$_.Name } -Descending |
        ForEach-Object { Join-Path $_.FullName "arm64\Microsoft.VC143.CRT\vcruntime140.dll" } |
        Where-Object { Test-Path $_ } |
        Select-Object -First 1
    if (-not $runtimeSource) {
        throw "Official ARM64 Microsoft VC143 redist runtime vcruntime140.dll was not found."
    }
    Copy-Item $runtimeSource (Join-Path $dir "vcruntime140.dll") -Force
    Set-Content (Join-Path $dir "VCRUNTIME140.SHA256.txt") (
        Get-FileHash (Join-Path $dir "vcruntime140.dll") -Algorithm SHA256
    ).Hash.ToLowerInvariant() -NoNewline
}

function Sync-AnyDoc {
    $dir      = Join-Path $Root "tools\anydoc"
    $wrapper  = Join-Path $Root "tools\anydoc-wrapper"
    $rustTarget = if ($Architecture -eq "arm64") {
        "aarch64-pc-windows-msvc"
    } else {
        "x86_64-pc-windows-msvc"
    }
    $artifactDir = Join-Path $dir $Architecture
    $exe      = Join-Path $artifactDir "fastmd-anydoc.exe"
    $hashFile = Join-Path $artifactDir "SHA256.txt"
    $stamp    = Join-Path $dir "VERSION.txt"
    $manifest = Join-Path $wrapper "Cargo.toml"

    # The crate pin lives in Cargo.toml; this keeps it in step with the number
    # at the top of this script so there is still only one place to edit.
    $toml   = Get-Content $manifest -Raw
    $wanted = 'anydoc = "={0}"' -f $AnyDocVersion
    $repinned = $false
    if ($toml -notmatch [regex]::Escape($wanted)) {
        $updated = [regex]::Replace($toml, 'anydoc\s*=\s*"=[\d][\w.\-+]*"', $wanted)
        if ($updated -eq $toml) {
            throw "Could not find an 'anydoc = `"=x.y.z`"' dependency pin in $manifest"
        }
        Set-Content $manifest $updated -NoNewline
        Write-Host "  Pinned anydoc = $AnyDocVersion in Cargo.toml" -ForegroundColor Cyan
        $repinned = $true
    }

    # VERSION.txt is intentionally shared: it records the pinned crate version,
    # not which target was last built. When that pin changes, Cargo.toml becomes
    # newer than an old target artifact, ensuring that a following x64 then
    # Arm64 sync rebuilds both without needing duplicated version manifests.
    $manifestChangedSinceBuild = (Test-Path $exe) -and
        ((Get-Item $manifest).LastWriteTimeUtc -gt (Get-Item $exe).LastWriteTimeUtc)
    if (!$Force -and !$repinned -and !$manifestChangedSinceBuild -and (Test-Path $exe) -and (Test-Path $hashFile) -and (Get-Stamp $stamp) -eq $AnyDocVersion) {
        Write-Host "  AnyDoc $Architecture wrapper $AnyDocVersion already built." -ForegroundColor DarkGray
        return
    }

    # Rust is not a FastMD build requirement: without it the importer is simply
    # absent and FastMD says so at runtime (see tools/anydoc/NOTICE.txt).
    # rustup's PATH entry only reaches shells started after the install, so fall
    # back to its default location rather than claiming Rust is missing.
    $cargo = (Get-Command cargo -ErrorAction SilentlyContinue).Source
    if (-not $cargo) {
        $fallback = Join-Path $env:USERPROFILE ".cargo\bin\cargo.exe"
        if (Test-Path $fallback) { $cargo = $fallback }
    }
    if (-not $cargo) {
        Write-Warning "Rust toolchain not found - skipping the AnyDoc wrapper. Install from https://rustup.rs and re-run to enable Import as Markdown."
        return
    }

    $rustup = (Get-Command rustup -ErrorAction SilentlyContinue).Source
    if (-not $rustup) {
        $fallback = Join-Path $env:USERPROFILE ".cargo\bin\rustup.exe"
        if (Test-Path $fallback) { $rustup = $fallback }
    }
    if (-not $rustup) {
        throw "rustup is required to verify the Rust target for AnyDoc. Install Rust with rustup, then run: rustup target add $rustTarget"
    }

    Push-Location $wrapper
    try {
        # Resolve from the wrapper directory so a rust-toolchain.toml added in
        # the future is honoured rather than accidentally checking the shell's
        # default toolchain.
        $activeToolchain = ((& $rustup show active-toolchain) -replace '\s+\(.*$', '').Trim()
    }
    finally {
        Pop-Location
    }
    if (!$activeToolchain) {
        throw "Could not determine the Rust toolchain selected for $wrapper."
    }
    $installedTargets = & $rustup target list --installed --toolchain $activeToolchain
    if ($LASTEXITCODE -ne 0 -or $installedTargets -notcontains $rustTarget) {
        throw "Rust target $rustTarget is not installed for toolchain $activeToolchain. Run: rustup target add $rustTarget --toolchain $activeToolchain"
    }

    Write-Host "  Building $Architecture AnyDoc wrapper against anydoc $AnyDocVersion..." -ForegroundColor Cyan
    & $cargo build --release --target $rustTarget --manifest-path $manifest
    if ($LASTEXITCODE -ne 0) {
        throw "cargo build failed. If anydoc $AnyDocVersion moved its API, update tools\anydoc-wrapper\src\main.rs (see dev-docs/BUNDLED_TOOLS.md)."
    }

    $built = Join-Path $wrapper "target\$rustTarget\release\fastmd-anydoc.exe"
    if (!(Test-Path $built)) { throw "cargo build succeeded but $built is missing" }
    New-Item -ItemType Directory -Path $artifactDir -Force | Out-Null
    Copy-Item $built -Destination $exe -Force
    Write-Host "  AnyDoc $Architecture wrapper $AnyDocVersion installed." -ForegroundColor Green
    Set-Content $stamp $AnyDocVersion -NoNewline
    $hash = (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant()
    Set-Content $hashFile $hash -NoNewline
    Write-Host ("  Pinned {0} {1} -> {2}" -f $Architecture, $AnyDocVersion, $hash.Substring(0, 16)) -ForegroundColor DarkGray
}

# Keeps the Help > Licenses versions from silently rotting: they are compiled
# from this header, which is generated here and committed.
function Write-VersionHeader {
    $header = Join-Path $Root "src\BundledToolVersions.h"
    $text = @"
#pragma once

// Generated by scripts/sync-bundled-tools.ps1 - do not edit by hand.
// Change a version there and re-run it; see dev-docs/BUNDLED_TOOLS.md.

#define FASTMD_WEAVON_VERSION "$WeavonVersion"
#define FASTMD_ANYDOC_VERSION "$AnyDocVersion"
"@ -replace "`r`n", "`n"

    $current = if (Test-Path $header) { (Get-Content $header -Raw) -replace "`r`n", "`n" } else { "" }
    # Only write on a real change, so an unchanged sync does not invalidate the
    # build cache for every file that includes this header.
    if ($current -ne $text) {
        Set-Content $header $text -NoNewline
        Write-Host "  Updated src\BundledToolVersions.h" -ForegroundColor Cyan
    }
}

function Get-LatestRelease([string]$repo) {
    try {
        $release = Invoke-RestMethod "https://api.github.com/repos/$repo/releases/latest" `
            -Headers @{ "User-Agent" = "fastmd-sync-bundled-tools" }
        return $release.tag_name.TrimStart("v")
    } catch {
        return $null
    }
}

function Test-Upstream {
    Write-Host "[tools] Checking upstream releases..." -ForegroundColor Cyan
    $behind = $false
    foreach ($t in @(
        @{ Name = "Weavon"; Repo = "weavon/weavon";    Pinned = $WeavonVersion },
        @{ Name = "AnyDoc"; Repo = "firecrawl/anydoc"; Pinned = $AnyDocVersion }
    )) {
        $latest = Get-LatestRelease $t.Repo
        if (-not $latest) {
            Write-Warning ("  {0,-7} pinned {1} - could not reach github.com/{2}" -f $t.Name, $t.Pinned, $t.Repo)
        } elseif ($latest -eq $t.Pinned) {
            Write-Host ("  {0,-7} {1} is current." -f $t.Name, $t.Pinned) -ForegroundColor Green
        } else {
            Write-Host ("  {0,-7} {1} -> {2} available." -f $t.Name, $t.Pinned, $latest) -ForegroundColor Yellow
            $behind = $true
        }
    }
    if ($behind) {
        Write-Host "`nTo upgrade: edit the version at the top of this script, then re-run it." -ForegroundColor Cyan
        Write-Host "Read the release notes first - see dev-docs/BUNDLED_TOOLS.md for what can break silently." -ForegroundColor DarkGray
    }
}

if ($Check) {
    Test-Upstream
    return
}

Write-Host "[tools] Syncing bundled tools..." -ForegroundColor Cyan
if ($Tool -eq "all" -or $Tool -eq "weavon") {
    Sync-Weavon
    if ($Architecture -eq "arm64") { Sync-Arm64Weavon }
}
if ($Tool -eq "all" -or $Tool -eq "anydoc") { Sync-AnyDoc }
Write-VersionHeader
Write-Host "[tools] Done. Commit any changes to tools\weavon / VERSION.txt / SHA256.txt files / Cargo.toml / BundledToolVersions.h." -ForegroundColor Green
