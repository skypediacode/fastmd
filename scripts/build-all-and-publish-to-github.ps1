# Build and validate the Store packages and the portable ZIPs, then publish the recorded
# commit, its annotated vX.Y.Z tag and a GitHub Release to skypediacode/fastmd. The
# release carries the changelog section as notes and three assets: a copy of the
# permanent Store launcher (FastMD.Installer.exe, from the store-installer release,
# checked against its pinned SHA-256) and the portable ZIPs for x64 and arm64.
#
# The script never commits. Update and commit the version (CMakeLists.txt) and
# the changelog first. See scripts/README.md, "Store release workflow".
[CmdletBinding(SupportsShouldProcess)]
param(
    # Optional; must match the version in CMakeLists.txt.
    [ValidatePattern('^v?\d+\.\d+\.\d+$')]
    [string]$Version,
    [ValidateSet('Release')]
    [string]$Config = 'Release',
    [switch]$Clean,
    # Resume after a publish failure: reuse the packages recorded in
    # dist\build-receipt.json, after verifying them against HEAD and the version.
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$Repository = 'skypediacode/fastmd'
$GhAccount = 'skypediacode'
$Branch = 'main'
$ReceiptPath = Join-Path $Root 'dist\build-receipt.json'
# The permanent Store launcher served by the store-installer release. Only this
# exact file is attached to version releases.
$StoreLauncherName = 'FastMD.Installer.exe'
$StoreLauncherSha256 = 'bbefb47d09f82c88f28c4be25ae32dc2d7d5e45781633d5373e985f925a20a2b'

function Invoke-Native {
    # Runs a native command and returns its exit code and separated output
    # without letting stderr text raise errors (Windows PowerShell 5.1 does).
    param([string]$Exe, [string[]]$Arguments)
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $raw = @(& $Exe @Arguments 2>&1)
        $code = $LASTEXITCODE
    }
    finally { $ErrorActionPreference = $previous }
    $out = @(); $err = @()
    foreach ($item in $raw) {
        if ($item -is [System.Management.Automation.ErrorRecord]) { $err += $item.ToString() }
        else { $out += [string]$item }
    }
    [pscustomobject]@{ ExitCode = $code; Out = $out; Err = $err }
}

function Invoke-Git {
    param([string[]]$Arguments, [switch]$AllowFailure)
    $result = Invoke-Native -Exe 'git' -Arguments (@('-C', $Root) + $Arguments)
    if ($result.ExitCode -ne 0 -and !$AllowFailure) {
        throw "git $($Arguments -join ' ') failed (exit $($result.ExitCode)): $($result.Err -join ' ')"
    }
    $result
}

function Invoke-Gh {
    param([string[]]$Arguments)
    $result = Invoke-Native -Exe 'gh' -Arguments $Arguments
    if ($result.ExitCode -ne 0) {
        throw "gh $($Arguments -join ' ') failed (exit $($result.ExitCode)); this is a GitHub CLI, network or authentication failure, not a missing release: $($result.Err -join ' ')"
    }
    $result
}

function Get-ChangelogNotes {
    param([string]$Path, [string]$Number)
    $text = [System.IO.File]::ReadAllText($Path, [System.Text.Encoding]::UTF8)
    $heading = '(?m)^## \[' + [regex]::Escape($Number) + '\][^\r\n]*\r?\n'
    $headingMatches = [regex]::Matches($text, $heading)
    if ($headingMatches.Count -ne 1) {
        throw "CHANGELOG.md must contain exactly one section for $Number (found $($headingMatches.Count))."
    }
    $rest = $text.Substring($headingMatches[0].Index + $headingMatches[0].Length)
    $next = [regex]::Match($rest, '(?m)^## \[')
    if ($next.Success) { $rest = $rest.Substring(0, $next.Index) }
    $notes = $rest.Trim()
    if (!$notes) { throw "The CHANGELOG.md section for $Number is empty." }
    $notes
}

function Get-ReleaseAssetNames {
    param([string]$Number)
    @($StoreLauncherName, "FastMD-Portable-$Number-x64.zip", "FastMD-Portable-$Number-arm64.zip")
}

function Get-PackageList {
    param([string]$MsixVersion, [string]$Number)
    foreach ($suffix in @('', '-arm64')) {
        foreach ($extension in @('msix', 'msixupload')) {
            Join-Path $Root "dist\FastMD-$MsixVersion$suffix.$extension"
        }
    }
    foreach ($name in Get-ReleaseAssetNames $Number) { Join-Path $Root "dist\$name" }
}

function Assert-StoreLauncher {
    param([string]$Path)
    $hash = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    if ($hash -ne $StoreLauncherSha256.ToUpperInvariant()) {
        throw "$StoreLauncherName does not match the pinned Store launcher SHA-256; nothing was published."
    }
}

function Get-Receipt {
    # Returns $null unless the receipt matches the version, commit and files.
    param([string]$Number, [string]$Commit, [string]$MsixVersion)
    if (!(Test-Path -LiteralPath $ReceiptPath -PathType Leaf)) { throw 'No build receipt (dist\build-receipt.json); run without -SkipBuild.' }
    $receipt = Get-Content -LiteralPath $ReceiptPath -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($receipt.version -ne $Number) { throw "Build receipt is for version $($receipt.version), not $Number." }
    if ($receipt.commit -ne $Commit) { throw "Build receipt is for commit $($receipt.commit), not HEAD $Commit." }
    $expected = @(Get-PackageList $MsixVersion $Number)
    $recorded = @{}
    foreach ($package in @($receipt.packages)) { $recorded[[string]$package.name] = [string]$package.sha256 }
    foreach ($path in $expected) {
        $name = Split-Path $path -Leaf
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Package missing: $path" }
        if (!$recorded.ContainsKey($name)) { throw "Package not in build receipt: $name" }
        if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $recorded[$name]) {
            throw "Package does not match the build receipt: $name"
        }
    }
}

$previousOptionalLocks = $env:GIT_OPTIONAL_LOCKS
$env:GIT_OPTIONAL_LOCKS = '0'
$notesFile = $null
try {
    # ---- 1. Preflight (read-only; also runs for -WhatIf) -----------------------
    $top = (Invoke-Git @('rev-parse', '--show-toplevel')).Out | Select-Object -First 1
    if ([IO.Path]::GetFullPath($top) -ne [IO.Path]::GetFullPath($Root)) {
        throw "The repository root must be $Root (git reports $top)."
    }
    $current = (Invoke-Git @('symbolic-ref', '--short', '-q', 'HEAD') -AllowFailure).Out | Select-Object -First 1
    if ($current -ne $Branch) { throw "Releases are made from '$Branch'; the current branch is '$current'." }
    $dirty = @((Invoke-Git @('status', '--porcelain=v1', '--untracked-files=normal')).Out | Where-Object { $_ })
    if ($dirty.Count) { throw "The working tree is not clean ($($dirty.Count) change(s)); commit or stash first." }
    $originUrl = ((Invoke-Git @('config', '--get', 'remote.origin.url') -AllowFailure).Out | Select-Object -First 1)
    if (!$originUrl -or $originUrl -notmatch '^(https://github\.com/|git@github\.com:)skypediacode/fastmd(?:\.git)?/?$') {
        throw "origin must be $Repository (found '$originUrl')."
    }
    $login = ((Invoke-Gh @('api', 'user', '--jq', '.login')).Out | Select-Object -First 1)
    if ($login -ne $GhAccount) { throw "The active gh account is '$login'; run 'gh auth switch' to use '$GhAccount'." }

    $cmake = [System.IO.File]::ReadAllText((Join-Path $Root 'CMakeLists.txt'), [System.Text.Encoding]::UTF8)
    if ($cmake -notmatch 'project\(FastMD VERSION (\d+\.\d+\.\d+)\b') {
        throw 'Cannot read the application version from CMakeLists.txt.'
    }
    $number = $Matches[1]
    if ($Version -and ($Version -replace '^v', '') -ne $number) {
        throw "Requested version $Version does not match application version $number. Update version files first."
    }
    $tag = "v$number"
    $msixVersion = "$number.0"
    $notes = Get-ChangelogNotes -Path (Join-Path $Root 'CHANGELOG.md') -Number $number
    $assetNames = @(Get-ReleaseAssetNames $number)
    $assetPaths = @($assetNames | ForEach-Object { Join-Path $Root "dist\$_" })

    $head = ((Invoke-Git @('rev-parse', 'HEAD')).Out | Select-Object -First 1)

    # Remote main must be an ancestor of HEAD (equal or behind HEAD).
    $remoteMain = ''
    $ls = Invoke-Git @('ls-remote', '--heads', 'origin', "refs/heads/$Branch")
    foreach ($line in $ls.Out) { if ($line -match '^([0-9a-f]{40})\s+refs/heads/main$') { $remoteMain = $Matches[1] } }
    if ($remoteMain) {
        $known = Invoke-Git @('cat-file', '-e', "$remoteMain^{commit}") -AllowFailure
        if ($known.ExitCode -ne 0) { throw "Local $Branch is behind or diverged from origin/$Branch ($remoteMain is not available locally)." }
        $ancestor = Invoke-Git @('merge-base', '--is-ancestor', $remoteMain, $head) -AllowFailure
        if ($ancestor.ExitCode -eq 1) { throw "Local $Branch is behind or diverged from origin/$Branch." }
        if ($ancestor.ExitCode -ne 0) { throw "Cannot compare with origin/${Branch}: $($ancestor.Err -join ' ')" }
    }

    # Tag and release state.
    $remoteTagObject = ''; $remoteTagCommit = ''
    $tagLs = Invoke-Git @('ls-remote', 'origin', "refs/tags/$tag", "refs/tags/$tag^{}")
    foreach ($line in $tagLs.Out) {
        if ($line -match "^([0-9a-f]{40})\s+refs/tags/$([regex]::Escape($tag))$") { $remoteTagObject = $Matches[1] }
        elseif ($line -match "^([0-9a-f]{40})\s+refs/tags/$([regex]::Escape($tag))\^\{\}$") { $remoteTagCommit = $Matches[1] }
    }
    if ($remoteTagObject -and !$remoteTagCommit) { $remoteTagCommit = $remoteTagObject }
    $localTag = (Invoke-Git @('rev-parse', '-q', '--verify', "refs/tags/$tag") -AllowFailure)
    $hasLocalTag = ($localTag.ExitCode -eq 0)
    if ($hasLocalTag) {
        $kind = ((Invoke-Git @('cat-file', '-t', "refs/tags/$tag")).Out | Select-Object -First 1)
        if ($kind -ne 'tag') { throw "Local tag $tag is not an annotated tag." }
        $localTagCommit = ((Invoke-Git @('rev-parse', "refs/tags/$tag^{commit}")).Out | Select-Object -First 1)
        if ($localTagCommit -ne $head) { throw "Local tag $tag points to $localTagCommit, not HEAD $head." }
    }
    if ($remoteTagCommit -and $remoteTagCommit -ne $head) { throw "Remote tag $tag points to $remoteTagCommit, not HEAD $head." }

    $releaseState = 'none'; $releaseUrl = "https://github.com/$Repository/releases/tag/$tag"; $releaseAssets = @()
    $list = Invoke-Gh @('api', "repos/$Repository/releases?per_page=100", '--paginate', '--jq', '.[] | {tag_name: .tag_name, draft: .draft, url: .html_url, assets: [.assets[].name]} | tojson')
    foreach ($line in $list.Out) {
        if (!$line.Trim()) { continue }
        $entry = $line | ConvertFrom-Json
        if ($entry.tag_name -ne $tag) { continue }
        if ($entry.draft) { throw "A draft release for $tag exists; resolve it manually." }
        $releaseState = 'published'; $releaseUrl = $entry.url; $releaseAssets = @($entry.assets)
    }
    if ($releaseState -eq 'published' -and !$remoteTagObject) { throw "A release for $tag exists without a remote tag; resolve it manually." }
    $missingAssets = @($assetNames | Where-Object { $releaseAssets -notcontains $_ })

    $plan = @()
    $done = ($remoteMain -eq $head -and $remoteTagCommit -eq $head -and $releaseState -eq 'published' -and !$missingAssets.Count)
    if (!$done) {
        if ($SkipBuild) {
            Get-Receipt -Number $number -Commit $head -MsixVersion $msixVersion
            $plan += 'verify existing packages against the build receipt'
        }
        else { $plan += "build, validate and package FastMD $msixVersion (x64 and Arm64), the portable ZIPs and the Store launcher" }
        if ($remoteMain -ne $head) { $plan += "fast-forward push $head to origin/$Branch" }
        if (!$remoteTagObject) {
            if (!$hasLocalTag) { $plan += "create annotated tag $tag at $head" }
            $plan += "push tag $tag"
        }
        if ($releaseState -eq 'none') { $plan += "create GitHub Release 'FastMD $number' from tag $tag (notes + $($assetNames -join ', '))" }
        elseif ($missingAssets.Count) { $plan += "upload $($missingAssets -join ', ') to the existing release $tag" }
    }

    Write-Host "Version: $number   Tag: $tag   Commit: $head" -ForegroundColor Cyan
    if ($done) {
        Write-Host "Status: already published; nothing to do." -ForegroundColor Green
        Write-Host "Release: $releaseUrl"
        return
    }
    foreach ($step in $plan) { Write-Host "  plan: $step" }
    if (!$PSCmdlet.ShouldProcess("FastMD $number ($head)", 'Build, push, tag and create a GitHub Release')) {
        Write-Host 'Status: dry run; nothing was changed.' -ForegroundColor Yellow
        return
    }

    # ---- 2. Build ----------------------------------------------------------------
    if (!$SkipBuild) {
        $buildArguments = @{ Config = $Config; Clean = $Clean; Version = $number }
        & (Join-Path $PSScriptRoot 'build-store-release.ps1') @buildArguments
        $after = ((Invoke-Git @('rev-parse', 'HEAD')).Out | Select-Object -First 1)
        if ($after -ne $head) { throw "HEAD changed during the build ($head -> $after); nothing was published." }
        $changes = @((Invoke-Git @('status', '--porcelain=v1', '--untracked-files=normal')).Out | Where-Object { $_ })
        if ($changes.Count) { throw "The build changed the working tree ($($changes.Count) change(s)); nothing was published." }

        # The permanent launcher, exactly as the store-installer release serves it.
        Invoke-Gh @('release', 'download', 'store-installer', '--repo', $Repository, '--pattern', $StoreLauncherName, '--dir', (Join-Path $Root 'dist'), '--clobber') | Out-Null
        $launcherPath = Join-Path $Root "dist\$StoreLauncherName"
        if (!(Test-Path -LiteralPath $launcherPath -PathType Leaf)) { throw "Could not download $StoreLauncherName from the store-installer release." }
        Assert-StoreLauncher -Path $launcherPath

        $portableArchives = @{ x64 = 'dist\FastMD-Portable.zip'; arm64 = 'dist\FastMD-Portable-arm64.zip' }
        foreach ($architecture in @('x64', 'arm64')) {
            & (Join-Path $PSScriptRoot 'build-and-create-portable-app.ps1') -Architecture $architecture -Config $Config -SkipToolSync
            $archive = Join-Path $Root $portableArchives[$architecture]
            if (!(Test-Path -LiteralPath $archive -PathType Leaf)) { throw "Missing portable archive: $archive; nothing was published." }
            Copy-Item -LiteralPath $archive -Destination (Join-Path $Root "dist\FastMD-Portable-$number-$architecture.zip") -Force
        }
        $changes = @((Invoke-Git @('status', '--porcelain=v1', '--untracked-files=normal')).Out | Where-Object { $_ })
        if ($changes.Count) { throw "The portable build changed the working tree ($($changes.Count) change(s)); nothing was published." }

        $packages = @()
        foreach ($path in @(Get-PackageList $msixVersion $number)) {
            if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing release package: $path" }
            $packages += [pscustomobject]@{ name = (Split-Path $path -Leaf); sha256 = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash }
        }
        $receipt = [pscustomobject]@{ version = $number; commit = $head; packages = $packages }
        [System.IO.File]::WriteAllText($ReceiptPath, ($receipt | ConvertTo-Json -Depth 4), (New-Object System.Text.UTF8Encoding($false)))
    }

    # ---- 3. Publish --------------------------------------------------------------
    if ($remoteMain -ne $head) {
        [void](Invoke-Git @('push', 'origin', "${head}:refs/heads/$Branch"))
        Write-Host "Pushed $head to origin/$Branch."
    }
    if (!$remoteTagObject) {
        if (!$hasLocalTag) {
            [void](Invoke-Git @('tag', '-a', $tag, $head, '-m', "FastMD $number"))
            Write-Host "Created annotated tag $tag."
        }
        [void](Invoke-Git @('push', 'origin', "refs/tags/${tag}:refs/tags/$tag"))
        Write-Host "Pushed tag $tag."
    }
    if ($releaseState -eq 'none') {
        $notesFile = Join-Path ([IO.Path]::GetTempPath()) ("fastmd-notes-" + [guid]::NewGuid().ToString('N') + '.md')
        [System.IO.File]::WriteAllText($notesFile, $notes, (New-Object System.Text.UTF8Encoding($false)))
        $created = Invoke-Gh (@('release', 'create', $tag) + $assetPaths + @('--repo', $Repository, '--verify-tag', '--title', "FastMD $number", '--notes-file', $notesFile))
        $createdUrl = $created.Out | Where-Object { $_ -match '^https://' } | Select-Object -Last 1
        if ($createdUrl) { $releaseUrl = $createdUrl }
    }
    elseif ($missingAssets.Count) {
        $missingPaths = @($missingAssets | ForEach-Object { Join-Path $Root "dist\$_" })
        [void](Invoke-Gh (@('release', 'upload', $tag) + $missingPaths + @('--repo', $Repository)))
        Write-Host "Uploaded $($missingAssets -join ', ') to the existing release $tag."
    }
    Write-Host 'Status: published.' -ForegroundColor Green
    Write-Host "Release: $releaseUrl"
    Write-Host "Packages are in dist\. Test them, then upload both .msixupload files to Partner Center; nothing was submitted. The GitHub Release carries $($assetNames -join ', ')."
}
finally {
    if ($notesFile -and (Test-Path -LiteralPath $notesFile)) { Remove-Item -LiteralPath $notesFile -Force -ErrorAction SilentlyContinue }
    $env:GIT_OPTIONAL_LOCKS = $previousOptionalLocks
    if ($null -eq $previousOptionalLocks) { Remove-Item Env:\GIT_OPTIONAL_LOCKS -ErrorAction SilentlyContinue }
}
