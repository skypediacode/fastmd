param(
    # Four-part package version; defaults to the CMakeLists.txt version plus ".0".
    [string]$Version,
    [ValidateSet("x64", "arm64")]
    [string]$Architecture = "x64",
    [string]$Config = "Release",
    [switch]$Clean,
    [switch]$SkipToolSync
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$Root = Split-Path $PSScriptRoot -Parent
if (!$Version) {
    $cmake = Get-Content (Join-Path $Root "CMakeLists.txt") -Raw -Encoding utf8
    if ($cmake -notmatch 'project\(FastMD VERSION (\d+\.\d+\.\d+)\b') {
        throw "Cannot read the application version from CMakeLists.txt."
    }
    $Version = "$($Matches[1]).0"
}
$BuildScript = Join-Path $Root "scripts\build.ps1"
$PackageScript = Join-Path $Root "scripts\build-and-create-portable-app.ps1"
$DistDir = Join-Path $Root "dist"
$AppDistName = if ($Architecture -eq "x64") { "FastMD" } else { "FastMD-$Architecture" }
$AppDistDir = Join-Path $DistDir $AppDistName
$LayoutDir = Join-Path $DistDir "msix-layout"
$AssetsDir = Join-Path $LayoutDir "Assets"
$ManifestPath = Join-Path $LayoutDir "AppxManifest.xml"
$OutputMsixName = if ($Architecture -eq "x64") { "FastMD-$Version.msix" } else { "FastMD-$Version-$Architecture.msix" }
$OutputMsix = Join-Path $DistDir $OutputMsixName
$OutputUpload = [System.IO.Path]::ChangeExtension($OutputMsix, ".msixupload")
$CertDir = Join-Path $Root "cert"
$PfxPath = Join-Path $CertDir "FastMD-Test.pfx"
$CerPath = Join-Path $CertDir "FastMD-Test.cer"
$WorkDir = Join-Path $DistDir "msix-work"
$ValidationDir = Join-Path $DistDir "msix-validate"
$SignedValidationDir = Join-Path $DistDir "msix-validate-signed"
$LegacySigningDir = Join-Path $DistDir "msix-signing"
$PackageAssetsDir = Join-Path $Root "windows-store-images\PackageAssets"
$PriConfigPath = Join-Path $WorkDir "priconfig.xml"
$ResourcesPriPath = Join-Path $LayoutDir "resources.pri"
$SdkBinRoot = "C:\Program Files (x86)\Windows Kits\10\bin"

$PackageName = "skypediacode.FastMDMarkdownandTextEditor"
$DisplayName = "FastMD: Markdown and Text Editor"
$PublisherName = "CN=6B167262-0869-40FF-A221-EE00F958F1FB"
$PublisherDisplayName = "skypediacode"
$Description = "FastMD is a fast, lightweight Markdown and Text Editor."
$Executable = "FastMD.exe"
$AliasExecutable = "FastMDLauncher.exe"
$AppDisplayName = "FastMD"
$ShellExtensionDll = "FastMDShellExtension.dll"
# Must match CLSID_FastMDExplorerCommand in src/shellext/FastMDShellExtension.cpp.
$ShellExtensionClsid = "74C889E4-66D1-4D59-B0FB-114B1740A1F8"
$ContextMenuVerbId = "EditWithFastMD"
# The local test certificate password is never stored in source. Supply it with
# FASTMD_TEST_CERT_PASSWORD or the git-ignored file cert\test-cert-password.txt.
# When no certificate exists yet, a random password is generated into that file.
$TestCertPasswordFile = Join-Path $CertDir "test-cert-password.txt"
function Get-TestCertPassword {
    param([switch]$CreateIfMissing)

    $text = $env:FASTMD_TEST_CERT_PASSWORD
    if ([string]::IsNullOrEmpty($text) -and (Test-Path $TestCertPasswordFile)) {
        $text = (Get-Content -LiteralPath $TestCertPasswordFile -Raw -Encoding utf8).Trim()
    }
    if ([string]::IsNullOrEmpty($text)) {
        if (!$CreateIfMissing) {
            throw "Test certificate password not found. Set FASTMD_TEST_CERT_PASSWORD or create $TestCertPasswordFile."
        }
        $bytes = New-Object byte[] 24
        $rng = [System.Security.Cryptography.RandomNumberGenerator]::Create()
        try { $rng.GetBytes($bytes) } finally { $rng.Dispose() }
        $text = [Convert]::ToBase64String($bytes)
        New-Item -ItemType Directory -Path $CertDir -Force | Out-Null
        [System.IO.File]::WriteAllText($TestCertPasswordFile, $text, (New-Object System.Text.UTF8Encoding($false)))
    }
    return (ConvertTo-SecureString $text -AsPlainText -Force)
}

function Assert-PathExists {
    param(
        [string]$Path,
        [string]$Label
    )

    if (!(Test-Path $Path)) {
        throw "$Label not found at $Path"
    }
}

function Reset-Directory {
    param([string]$Path)

    if (Test-Path $Path) {
        Remove-Item $Path -Recurse -Force
    }

    New-Item -ItemType Directory -Path $Path -Force | Out-Null
}

function Assert-PngDimensions {
    param(
        [string]$Path,
        [int]$ExpectedWidth,
        [int]$ExpectedHeight,
        [string]$Label
    )

    Assert-PathExists $Path $Label

    Add-Type -AssemblyName System.Drawing
    $image = [System.Drawing.Image]::FromFile($Path)
    try {
        if ($image.Width -ne $ExpectedWidth -or $image.Height -ne $ExpectedHeight) {
            throw "$Label must be ${ExpectedWidth}x${ExpectedHeight}px, found $($image.Width)x$($image.Height)px at $Path"
        }
    }
    finally {
        $image.Dispose()
    }
}

function Get-LatestSdkToolPath {
    param([string]$ToolName)

    if (!(Test-Path $SdkBinRoot)) {
        throw "Windows SDK bin root not found at $SdkBinRoot"
    }

    $versionDirs = Get-ChildItem $SdkBinRoot -Directory |
        Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
        Sort-Object { [version]$_.Name } -Descending

    foreach ($versionDir in $versionDirs) {
        $candidate = Join-Path $versionDir.FullName "x64\$ToolName"
        if (Test-Path $candidate) {
            return $candidate
        }
    }

    throw "$ToolName not found in the Windows SDK under $SdkBinRoot"
}

function Get-LatestSdkToolPathOrNull {
    param([string]$ToolName)

    try {
        return Get-LatestSdkToolPath -ToolName $ToolName
    } catch {
        return $null
    }
}

function Copy-PackageAssets {
    param([string]$DestinationDir)

    Assert-PathExists $PackageAssetsDir "PackageAssets folder"

    $requiredAssets = @(
        @{ Source = "StoreLogo.scale-100.png"; Name = "StoreLogo.scale-100.png" },
        @{ Source = "StoreLogo.scale-125.png"; Name = "StoreLogo.scale-125.png" },
        @{ Source = "StoreLogo.scale-150.png"; Name = "StoreLogo.scale-150.png" },
        @{ Source = "StoreLogo.scale-200.png"; Name = "StoreLogo.scale-200.png" },
        @{ Source = "StoreLogo.scale-400.png"; Name = "StoreLogo.scale-400.png" },
        @{ Source = "Square150x150Logo.png"; Name = "Square150x150Logo.png" },
        @{ Source = "Square44x44Logo.png"; Name = "Square44x44Logo.png" },
        @{ Source = "Square71x71Logo.png"; Name = "Square71x71Logo.png" },
        @{ Source = "Square310x310Logo.png"; Name = "Square310x310Logo.png" },
        @{ Source = "Wide310x150Logo.png"; Name = "Wide310x150Logo.png" },
        @{ Source = "SplashScreen.scale-100.png"; Name = "SplashScreen.scale-100.png" }
    )

    # Fail early when the two easy-to-misconfigure assets have the wrong canvas size.
    Assert-PngDimensions -Path (Join-Path $PackageAssetsDir "StoreLogo.scale-100.png") -ExpectedWidth 100 -ExpectedHeight 100 -Label "Store logo scale-100 asset"
    Assert-PngDimensions -Path (Join-Path $PackageAssetsDir "StoreLogo.scale-125.png") -ExpectedWidth 125 -ExpectedHeight 125 -Label "Store logo scale-125 asset"
    Assert-PngDimensions -Path (Join-Path $PackageAssetsDir "StoreLogo.scale-150.png") -ExpectedWidth 150 -ExpectedHeight 150 -Label "Store logo scale-150 asset"
    Assert-PngDimensions -Path (Join-Path $PackageAssetsDir "StoreLogo.scale-200.png") -ExpectedWidth 200 -ExpectedHeight 200 -Label "Store logo scale-200 asset"
    Assert-PngDimensions -Path (Join-Path $PackageAssetsDir "StoreLogo.scale-400.png") -ExpectedWidth 400 -ExpectedHeight 400 -Label "Store logo scale-400 asset"
    Assert-PngDimensions -Path (Join-Path $PackageAssetsDir "Wide310x150Logo.png") -ExpectedWidth 310 -ExpectedHeight 150 -Label "Wide tile asset"
    Assert-PngDimensions -Path (Join-Path $PackageAssetsDir "SplashScreen.scale-100.png") -ExpectedWidth 620 -ExpectedHeight 300 -Label "Splash screen scale-100 asset"

    foreach ($asset in $requiredAssets) {
        $sourcePath = Join-Path $PackageAssetsDir $asset.Source
        $destinationPath = Join-Path $DestinationDir $asset.Name
        Assert-PathExists $sourcePath "Store asset"
        Copy-Item $sourcePath $destinationPath -Force
    }

    # Windows 11 uses Square44x44Logo target-size assets for taskbar and Start pins.
    # Include both unplated theme variants so Windows does not add a system backplate.
    $appListTargetSizes = @(16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 256)
    $appListVariants = @(
        "",
        "_altform-unplated",
        "_altform-lightunplated",
        "_altform-colorful_theme-light"
    )
    foreach ($size in $appListTargetSizes) {
        foreach ($variant in $appListVariants) {
            $assetName = "Square44x44Logo.targetsize-$size$variant.png"
            $sourcePath = Join-Path $PackageAssetsDir $assetName
            if (Test-Path $sourcePath) {
                Assert-PngDimensions -Path $sourcePath -ExpectedWidth $size -ExpectedHeight $size -Label $assetName
                Copy-Item $sourcePath (Join-Path $DestinationDir $assetName) -Force
            }
        }
    }

    # Optional DPI-specific splash assets. Windows selects the best match through resources.pri.
    $optionalScaledSplashAssets = @(
        @{ Source = "SplashScreen.scale-140.png"; Width = 868; Height = 420 },
        @{ Source = "SplashScreen.scale-180.png"; Width = 1116; Height = 540 },
        @{ Source = "SplashScreen.scale-200.png"; Width = 1240; Height = 600 }
    )

    foreach ($asset in $optionalScaledSplashAssets) {
        $sourcePath = Join-Path $PackageAssetsDir $asset.Source
        if (Test-Path $sourcePath) {
            Assert-PngDimensions -Path $sourcePath -ExpectedWidth $asset.Width -ExpectedHeight $asset.Height -Label $asset.Source
            Copy-Item $sourcePath (Join-Path $DestinationDir $asset.Source) -Force
        }
    }

    $optionalAssets = @(
        @{ Source = "Square44x44Logo.targetsize-44_altform-unplated.png"; Name = "Square44x44Logo.targetsize-44_altform-unplated.png" },
        @{ Source = "Square150x150Logo.targetsize-150_altform-unplated.png"; Name = "Square150x150Logo.targetsize-150_altform-unplated.png" }
    )

    foreach ($asset in $optionalAssets) {
        $sourcePath = Join-Path $PackageAssetsDir $asset.Source
        $destinationPath = Join-Path $DestinationDir $asset.Name
        if (Test-Path $sourcePath) {
            Copy-Item $sourcePath $destinationPath -Force
        }
    }
}

function Generate-ResourcesPri {
    param(
        [string]$MakePriPath,
        [string]$ProjectRoot,
        [string]$ConfigPath,
        [string]$ManifestPath,
        [string]$OutputPath,
        [string]$IndexName
    )

    & $MakePriPath createconfig /cf $ConfigPath /dq en-US
    if ($LASTEXITCODE -ne 0) {
        throw "makepri.exe createconfig failed"
    }

    & $MakePriPath new /pr $ProjectRoot /cf $ConfigPath /mn $ManifestPath /of $OutputPath /in $IndexName /o
    if ($LASTEXITCODE -ne 0) {
        throw "makepri.exe new failed"
    }
}

function Write-AppxManifest {
    param(
        [string]$Path,
        [string]$VersionText
    )

    $manifest = @"
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10" xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10" xmlns:uap5="http://schemas.microsoft.com/appx/manifest/uap/windows10/5" xmlns:desktop4="http://schemas.microsoft.com/appx/manifest/desktop/windows10/4" xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities" xmlns:com="http://schemas.microsoft.com/appx/manifest/com/windows10" xmlns:desktop5="http://schemas.microsoft.com/appx/manifest/desktop/windows10/5" IgnorableNamespaces="uap uap5 desktop4 rescap com desktop5">
  <Identity Name="$PackageName" Publisher="$PublisherName" Version="$VersionText" ProcessorArchitecture="$Architecture" />
  <Properties>
    <DisplayName>$DisplayName</DisplayName>
    <PublisherDisplayName>$PublisherDisplayName</PublisherDisplayName>
    <Description>$Description</Description>
    <Logo>Assets\StoreLogo.png</Logo>
  </Properties>
  <Resources>
    <Resource Language="en-us" />
  </Resources>
  <Dependencies>
    <TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.17763.0" MaxVersionTested="10.0.26100.0" />
  </Dependencies>
  <Capabilities>
    <rescap:Capability Name="runFullTrust" />
  </Capabilities>
  <Applications>
    <Application Id="FASTMD" Executable="$Executable" EntryPoint="Windows.FullTrustApplication" desktop4:Subsystem="windows" desktop4:SupportsMultipleInstances="true">
      <uap:VisualElements DisplayName="$AppDisplayName" Description="$AppDisplayName" BackgroundColor="#E3E3E3" Square150x150Logo="Assets\Square150x150Logo.png" Square44x44Logo="Assets\Square44x44Logo.png">
        <uap:DefaultTile Wide310x150Logo="Assets\Wide310x150Logo.png" Square310x310Logo="Assets\Square310x310Logo.png" Square71x71Logo="Assets\Square71x71Logo.png" />
        <uap:SplashScreen Image="Assets\SplashScreen.png" BackgroundColor="white" />
      </uap:VisualElements>
      <Extensions>
        <uap:Extension Category="windows.fileTypeAssociation">
          <uap:FileTypeAssociation Name="fastmddocument">
            <uap:SupportedFileTypes>
              <uap:FileType>.md</uap:FileType>
              <uap:FileType>.markdown</uap:FileType>
              <uap:FileType>.txt</uap:FileType>
            </uap:SupportedFileTypes>
          </uap:FileTypeAssociation>
        </uap:Extension>
        <uap5:Extension Category="windows.appExecutionAlias" Executable="$AliasExecutable" EntryPoint="Windows.FullTrustApplication">
          <uap5:AppExecutionAlias desktop4:Subsystem="console">
            <uap5:ExecutionAlias Alias="fastmd.exe" />
          </uap5:AppExecutionAlias>
        </uap5:Extension>
        <com:Extension Category="windows.comServer">
          <com:ComServer>
            <com:SurrogateServer DisplayName="FastMD Shell Extension">
              <com:Class Id="$ShellExtensionClsid" Path="$ShellExtensionDll" ThreadingModel="STA" />
            </com:SurrogateServer>
          </com:ComServer>
        </com:Extension>
        <desktop4:Extension Category="windows.fileExplorerContextMenus">
          <desktop4:FileExplorerContextMenus>
            <desktop5:ItemType Type="*">
              <desktop5:Verb Id="$ContextMenuVerbId" Clsid="$ShellExtensionClsid" />
            </desktop5:ItemType>
            <desktop5:ItemType Type="Directory">
              <desktop5:Verb Id="$ContextMenuVerbId" Clsid="$ShellExtensionClsid" />
            </desktop5:ItemType>
            <desktop5:ItemType Type="Directory\Background">
              <desktop5:Verb Id="$ContextMenuVerbId" Clsid="$ShellExtensionClsid" />
            </desktop5:ItemType>
          </desktop4:FileExplorerContextMenus>
        </desktop4:Extension>
      </Extensions>
    </Application>
  </Applications>
</Package>
"@

    $manifestText = $manifest.TrimStart() -replace "`r?`n", "`r`n"
    $utf8NoBom = [System.Text.UTF8Encoding]::new($false)
    [System.IO.File]::WriteAllText($Path, $manifestText, $utf8NoBom)
}

function Test-AppxManifest {
    param([string]$Path)

    [xml]$xml = Get-Content -Path $Path -Raw
    $ns = New-Object System.Xml.XmlNamespaceManager($xml.NameTable)
    $ns.AddNamespace("pkg", "http://schemas.microsoft.com/appx/manifest/foundation/windows10")
    $ns.AddNamespace("uap", "http://schemas.microsoft.com/appx/manifest/uap/windows10")
    $ns.AddNamespace("uap5", "http://schemas.microsoft.com/appx/manifest/uap/windows10/5")
    $ns.AddNamespace("desktop4", "http://schemas.microsoft.com/appx/manifest/desktop/windows10/4")
    $ns.AddNamespace("rescap", "http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities")
    $ns.AddNamespace("com", "http://schemas.microsoft.com/appx/manifest/com/windows10")
    $ns.AddNamespace("desktop5", "http://schemas.microsoft.com/appx/manifest/desktop/windows10/5")

    $identity = $xml.SelectSingleNode("/pkg:Package/pkg:Identity", $ns)
    if (-not $identity -or $identity.ProcessorArchitecture -ne $Architecture) {
        $actualArchitecture = if ($identity) { $identity.ProcessorArchitecture } else { "missing" }
        throw "Manifest validation failed: ProcessorArchitecture must be $Architecture, found $actualArchitecture."
    }

    $apps = $xml.SelectNodes("/pkg:Package/pkg:Applications/pkg:Application", $ns)
    if ($apps.Count -ne 1) {
        throw "Manifest validation failed: expected exactly one Application entry, found $($apps.Count)."
    }

    $app = $apps.Item(0)
    if ($app.Executable -ne $Executable) {
        throw "Manifest validation failed: Executable must be $Executable, found $($app.Executable)."
    }

    if ($app.EntryPoint -ne "Windows.FullTrustApplication") {
        throw "Manifest validation failed: EntryPoint must be Windows.FullTrustApplication."
    }

    if ($app.GetAttribute("Subsystem", "http://schemas.microsoft.com/appx/manifest/desktop/windows10/4") -ne "windows") {
        throw "Manifest validation failed: Application desktop4:Subsystem must be windows."
    }

    # Required by makeappx for a console App Execution Alias. FastMD.exe already
    # runs one process per launch and forwards to the running window itself.
    if ($app.GetAttribute("SupportsMultipleInstances", "http://schemas.microsoft.com/appx/manifest/desktop/windows10/4") -ne "true") {
        throw "Manifest validation failed: Application desktop4:SupportsMultipleInstances must be true for the console fastmd.exe alias."
    }

    $desktopFamily = $xml.SelectSingleNode("/pkg:Package/pkg:Dependencies/pkg:TargetDeviceFamily[@Name='Windows.Desktop']", $ns)
    if (-not $desktopFamily) {
        throw "Manifest validation failed: Windows.Desktop target family missing."
    }

    $runFullTrust = $xml.SelectSingleNode("/pkg:Package/pkg:Capabilities/rescap:Capability[@Name='runFullTrust']", $ns)
    if (-not $runFullTrust) {
        throw "Manifest validation failed: runFullTrust capability missing."
    }

    # The alias is console so terminals wait for FastMDLauncher.exe and get its
    # exit code; the Application itself (Start, file types, Explorer) stays windows.
    $executionAlias = $xml.SelectSingleNode("/pkg:Package/pkg:Applications/pkg:Application/pkg:Extensions/uap5:Extension[@Category='windows.appExecutionAlias' and @Executable='$AliasExecutable' and @EntryPoint='Windows.FullTrustApplication']/uap5:AppExecutionAlias[@desktop4:Subsystem='console']/uap5:ExecutionAlias[@Alias='fastmd.exe']", $ns)
    if (-not $executionAlias) {
        throw "Manifest validation failed: fastmd.exe App Execution Alias (desktop4:Subsystem console) missing."
    }

    $aliasLauncher = Join-Path (Split-Path $Path -Parent) $AliasExecutable
    if (-not (Test-Path $aliasLauncher)) {
        throw "Manifest validation failed: $AliasExecutable is missing from the package layout."
    }
    # The PE subsystem, not the manifest, is what cmd/PowerShell read to decide
    # whether to wait: 3 = IMAGE_SUBSYSTEM_WINDOWS_CUI.
    $launcherBytes = [System.IO.File]::ReadAllBytes($aliasLauncher)
    $peOffset = [BitConverter]::ToInt32($launcherBytes, 0x3C)
    $launcherSubsystem = [BitConverter]::ToUInt16($launcherBytes, $peOffset + 0x5C)
    if ($launcherSubsystem -ne 3) {
        throw "Manifest validation failed: $AliasExecutable must be a console-subsystem executable, found subsystem $launcherSubsystem."
    }

    $visualElements = $xml.SelectSingleNode("/pkg:Package/pkg:Applications/pkg:Application/uap:VisualElements", $ns)
    if (-not $visualElements) {
        throw "Manifest validation failed: uap:VisualElements missing."
    }

    $defaultTile = $xml.SelectSingleNode("/pkg:Package/pkg:Applications/pkg:Application/uap:VisualElements/uap:DefaultTile", $ns)
    if (-not $defaultTile -or $defaultTile.Wide310x150Logo -ne "Assets\Wide310x150Logo.png") {
        throw "Manifest validation failed: Wide310x150Logo is missing or incorrect."
    }

    $splashScreen = $xml.SelectSingleNode("/pkg:Package/pkg:Applications/pkg:Application/uap:VisualElements/uap:SplashScreen", $ns)
    if (-not $splashScreen) {
        throw "Manifest validation failed: uap:SplashScreen missing."
    }

    if ($splashScreen.Image -ne "Assets\SplashScreen.png") {
        throw "Manifest validation failed: SplashScreen image path is incorrect."
    }

    if ($splashScreen.BackgroundColor -ne "white") {
        throw "Manifest validation failed: SplashScreen background must be white."
    }

    $comClass = $xml.SelectSingleNode("/pkg:Package/pkg:Applications/pkg:Application/pkg:Extensions/com:Extension[@Category='windows.comServer']/com:ComServer/com:SurrogateServer/com:Class", $ns)
    if (-not $comClass -or $comClass.Id -ne $ShellExtensionClsid -or $comClass.Path -ne $ShellExtensionDll) {
        throw "Manifest validation failed: windows.comServer Class Id/Path must match the shell extension CLSID/DLL."
    }

    $itemTypes = $xml.SelectNodes("/pkg:Package/pkg:Applications/pkg:Application/pkg:Extensions/desktop4:Extension[@Category='windows.fileExplorerContextMenus']/desktop4:FileExplorerContextMenus/desktop5:ItemType", $ns)
    if ($itemTypes.Count -ne 3) {
        throw "Manifest validation failed: expected exactly three desktop5:ItemType entries ('*' all-files, 'Directory', and 'Directory\Background'), found $($itemTypes.Count)."
    }

    foreach ($itemTypeValue in @("*", "Directory", "Directory\Background")) {
        $itemType = $xml.SelectSingleNode("/pkg:Package/pkg:Applications/pkg:Application/pkg:Extensions/desktop4:Extension[@Category='windows.fileExplorerContextMenus']/desktop4:FileExplorerContextMenus/desktop5:ItemType[@Type='$itemTypeValue']", $ns)
        if (-not $itemType) {
            throw "Manifest validation failed: desktop5:ItemType Type='$itemTypeValue' is missing."
        }
        $verb = $itemType.SelectSingleNode("desktop5:Verb[@Id='$ContextMenuVerbId' and @Clsid='$ShellExtensionClsid']", $ns)
        if (-not $verb) {
            throw "Manifest validation failed: desktop5:Verb for ItemType Type='$itemTypeValue' is missing or has the wrong Clsid."
        }
    }

    $shellExtensionDllPath = Join-Path (Split-Path $Path -Parent) $ShellExtensionDll
    if (-not (Test-Path $shellExtensionDllPath)) {
        throw "Manifest validation failed: $ShellExtensionDll is missing from the package layout."
    }

    # Without the Qt Image Formats add-on (qtimageformats, installed via the Qt
    # Maintenance Tool) installed on the build machine, windeployqt silently
    # ships an Image viewer that cannot open half its advertised formats
    # (WebP/TIFF). Fail loudly instead.
    $imageFormatsDir = Join-Path (Split-Path $Path -Parent) "imageformats"
    foreach ($requiredPlugin in @("qwebp.dll", "qtiff.dll")) {
        if (-not (Test-Path (Join-Path $imageFormatsDir $requiredPlugin))) {
            throw "Manifest validation failed: $requiredPlugin is missing from $imageFormatsDir -- install the Qt Image Formats add-on via the Qt Maintenance Tool before packaging."
        }
    }

    $shortcutExtensions = $xml.SelectNodes("//*[local-name()='Extension' and @Category='windows.shortcut']")
    if ($shortcutExtensions.Count -ne 0) {
        throw "Manifest validation failed: windows.shortcut extension must not be present."
    }

    if ((Get-Content -Path $Path -Raw) -match 'ModificationPackage') {
        throw "Manifest validation failed: ModificationPackage must not be present."
    }

    if ((Get-Content -Path $Path -Raw) -match 'MainPackageDependency') {
        throw "Manifest validation failed: MainPackageDependency must not be present."
    }
}

function Get-LinkerForPeInspection {
    $fromPath = Get-Command "link.exe" -ErrorAction SilentlyContinue
    if ($fromPath) {
        return $fromPath.Source
    }

    $msvcRoot = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC"
    if (Test-Path $msvcRoot) {
        $linker = Get-ChildItem $msvcRoot -Recurse -Filter "link.exe" |
            Where-Object { $_.FullName -match '\\Hostx64\\x64\\link\.exe$' } |
            Sort-Object FullName -Descending |
            Select-Object -First 1
        if ($linker) {
            return $linker.FullName
        }
    }

    throw "MSVC link.exe is required to inspect package PE dependencies."
}

function Get-PeMachine {
    param([string]$Path)

    $stream = [System.IO.File]::Open($Path, [System.IO.FileMode]::Open,
        [System.IO.FileAccess]::Read, [System.IO.FileShare]::Read)
    try {
        $reader = [System.IO.BinaryReader]::new($stream)
        try {
            if ($reader.ReadUInt16() -ne 0x5A4D) { throw "$Path is not a PE file." }
            $stream.Position = 0x3C
            $peOffset = $reader.ReadInt32()
            if ($peOffset -lt 0 -or $peOffset + 6 -gt $stream.Length) {
                throw "$Path has an invalid PE header offset."
            }
            $stream.Position = $peOffset
            if ($reader.ReadUInt32() -ne 0x00004550) { throw "$Path is not a PE file." }
            return $reader.ReadUInt16()
        }
        finally { $reader.Dispose() }
    }
    finally { $stream.Dispose() }
}

function Get-PeImports {
    param(
        [string]$Linker,
        [string]$Path
    )

    $output = & $Linker /dump /dependents $Path 2>&1
    if ($LASTEXITCODE -ne 0) {
        throw "link.exe could not inspect dependencies for $Path`n$output"
    }

    $imports = @($output |
        Select-String -Pattern '^\s+(\S+\.(?:dll|drv))\s*$' |
        ForEach-Object { $_.Matches[0].Groups[1].Value.ToLowerInvariant() })
    # Every PE FastMD ships imports something; an empty result means the dump
    # format changed and the checks built on it would silently pass.
    if ($imports.Count -eq 0) {
        throw "No dependencies parsed for $Path"
    }
    return $imports
}

function Test-IsDebugQtBinary {
    param([string[]]$Imports)

    return $Imports | Where-Object {
        $_ -match '^qt6.+d\.dll$' -or $_ -in @('msvcp140d.dll', 'vcruntime140d.dll', 'ucrtbased.dll')
    } | Select-Object -First 1
}

function Get-PeArchitectureKind {
    param(
        [string]$Linker,
        [string]$Path,
        [uint16]$Machine
    )

    if ($Machine -eq 0xAA64) { return "ARM64" }
    if ($Machine -eq 0x8664) {
        $headers = & $Linker /dump /headers $Path 2>&1 | Out-String
        if ($LASTEXITCODE -ne 0) {
            throw "link.exe could not inspect headers for $Path`n$headers"
        }
        if ($headers -match '\(ARM64X\)') { return "ARM64X" }
        return "AMD64"
    }
    if ($Machine -eq 0x014C) { return "x86" }
    return ("0x{0:X4}" -f $Machine)
}

function Test-PackageNativeDependencyClosure {
    param(
        [string]$PackageDirectory,
        [string]$TargetArchitecture
    )

    $linker = Get-LinkerForPeInspection
    $nativeFiles = @(Get-ChildItem $PackageDirectory -Recurse -File |
        Where-Object { $_.Extension -in @('.exe', '.dll') })
    $payloadByName = @{}
    $payloadLocations = @{}
    foreach ($file in $nativeFiles) {
        $key = $file.Name.ToLowerInvariant()
        if ($payloadByName.ContainsKey($key)) {
            if ($key -eq 'vcruntime140.dll') {
                $rootCopy = Join-Path $PackageDirectory "vcruntime140.dll"
                $weavonCopy = Join-Path $PackageDirectory "tools\weavon\vcruntime140.dll"
                $copies = @($payloadLocations[$key]) + @($file.FullName) | Sort-Object -Unique
                $allowedPaths = @($rootCopy, $weavonCopy) | ForEach-Object { [IO.Path]::GetFullPath($_).ToLowerInvariant() }
                $copyPaths = $copies | ForEach-Object { [IO.Path]::GetFullPath($_).ToLowerInvariant() }
                $exactLayout = $copyPaths.Count -eq 2 -and
                    (($copyPaths | Where-Object { $_ -in $allowedPaths }).Count -eq 2)
                $identical = $exactLayout
                foreach ($copy in $copies) {
                    $sameHash = (Get-FileHash $copies[0] -Algorithm SHA256).Hash -eq
                        (Get-FileHash $copy -Algorithm SHA256).Hash
                    $machine = Get-PeMachine -Path $copy
                    $compatible = if ($TargetArchitecture -eq 'arm64') {
                        $machine -eq 0xAA64
                    } else {
                        $machine -eq 0x8664
                    }
                    if (-not $sameHash -or -not $compatible) { $identical = $false }
                }
                if ($exactLayout -and $identical) {
                    $payloadLocations[$key] = $copies
                    continue
                }
                throw "Ambiguous or conflicting package DLL: $key copies do not match the exact root/tools/weavon layout, SHA-256, and $TargetArchitecture architecture."
            }
            throw "Ambiguous package DLL resolution: $key appears in both $($payloadByName[$key]) and $($file.FullName)."
        }
        $payloadByName[$key] = $file.FullName
        $payloadLocations[$key] = @($file.FullName)
    }

    # These are Windows/API-set dependencies, not package payloads. Everything
    # else must resolve to a unique DLL in this layout.
    $systemDlls = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    @('kernel32.dll', 'kernelbase.dll', 'ntdll.dll', 'user32.dll', 'gdi32.dll',
      'advapi32.dll', 'ole32.dll', 'oleaut32.dll', 'shell32.dll', 'shlwapi.dll',
      'combase.dll', 'rpcrt4.dll', 'ws2_32.dll', 'winmm.dll', 'dwmapi.dll',
      'version.dll', 'runtimeobject.dll', 'bcrypt.dll', 'crypt32.dll', 'secur32.dll',
      'imm32.dll', 'uxtheme.dll', 'opengl32.dll', 'setupapi.dll', 'winspool.drv',
      'comdlg32.dll', 'oleacc.dll', 'winhttp.dll', 'wininet.dll', 'urlmon.dll',
      'propsys.dll', 'windowscodecs.dll', 'dnsapi.dll', 'iphlpapi.dll', 'netapi32.dll',
      'userenv.dll', 'wtsapi32.dll', 'powrprof.dll', 'dxgi.dll', 'd3d11.dll',
      'd3d12.dll', 'dcomp.dll', 'd2d1.dll', 'dwrite.dll', 'd3d9.dll',
      'uiautomationcore.dll', 'mpr.dll', 'authz.dll', 'icuuc.dll', 'wintrust.dll',
      'hid.dll', 'usp10.dll', 'msimg32.dll', 'winmmbase.dll', 'normaliz.dll',
      'clbcatq.dll', 'activeds.dll', 'msctf.dll', 'wevtapi.dll', 'wldp.dll',
      'cryptbase.dll', 'ncrypt.dll', 'profapi.dll', 'imagehlp.dll',
      'bcryptprimitives.dll') | ForEach-Object { [void]$systemDlls.Add($_) }

    $errors = [System.Collections.Generic.List[string]]::new()
    foreach ($file in $nativeFiles) {
        $relativePath = $file.FullName.Substring($PackageDirectory.Length).TrimStart('\')
        $imports = Get-PeImports -Linker $linker -Path $file.FullName
        if (Test-IsDebugQtBinary -Imports $imports) {
            $errors.Add("$relativePath is a debug build and must not ship.")
            continue
        }

        foreach ($import in $imports) {
            if ($systemDlls.Contains($import) -or $import -like 'api-ms-win-*' -or $import -like 'ext-ms-win-*') {
                continue
            }
            if (-not $payloadByName.ContainsKey($import)) {
                $errors.Add("$relativePath imports $import, which is neither a Windows system/API-set DLL nor a package payload.")
                continue
            }

            $resolved = $payloadByName[$import]
            if ($import -eq 'vcruntime140.dll' -and
                $relativePath -match '^tools\\weavon\\') {
                $resolved = Join-Path $PackageDirectory "tools\weavon\vcruntime140.dll"
            } elseif ($import -eq 'vcruntime140.dll' -and
                $relativePath -notmatch '^tools\\') {
                $resolved = Join-Path $PackageDirectory "vcruntime140.dll"
            }
            $kind = Get-PeArchitectureKind -Linker $linker -Path $resolved -Machine (Get-PeMachine -Path $resolved)
            $compatible = if ($TargetArchitecture -eq 'arm64') {
                $kind -in @('ARM64', 'ARM64X')
            } else {
                $kind -in @('AMD64', 'ARM64X')
            }
            if (-not $compatible) {
                $errors.Add("$relativePath imports $import from $resolved ($kind), which is incompatible with the $TargetArchitecture package process.")
            }
        }
    }

    if ($errors.Count -gt 0) {
        throw "Native package dependency-closure validation failed:`n$($errors -join "`n")"
    }
    Write-Host "Native package dependency closure: PASS ($TargetArchitecture)" -ForegroundColor Green
}

function Validate-MsixPackage {
    param(
        [string]$PackagePath,
        [string]$ValidationDir,
        [string]$ToolPath
    )

    Reset-Directory $ValidationDir
    & $ToolPath unpack /p $PackagePath /d $ValidationDir /o
    if ($LASTEXITCODE -ne 0) {
        throw "makeappx.exe unpack failed"
    }

    $extractedManifest = Join-Path $ValidationDir "AppxManifest.xml"
    if (!(Test-Path $extractedManifest)) {
        throw "Validated package did not contain AppxManifest.xml"
    }

    Test-AppxManifest -Path $extractedManifest
    Test-PackageNativeDependencyClosure -PackageDirectory $ValidationDir -TargetArchitecture $Architecture

    $debugFiles = @(Get-ChildItem $ValidationDir -Recurse -File |
        Where-Object { $_.Extension -in @('.pdb', '.ilk') })
    if ($debugFiles.Count -gt 0) {
        throw "Debug files must not ship in the MSIX:`n$(($debugFiles.FullName) -join "`n")"
    }
}

# Partner Center's preferred upload: a zip holding the package and an .appxsym,
# itself a zip of the binaries' public PDBs, named as the binaries reference
# them. Without symbols the Store reports no usable stack traces. The packaged
# binaries must be the ones the build directory's PDBs were linked with.
function New-StoreUpload {
    param(
        [string]$PackagePath,
        [string]$PackageLayoutDir,
        [string]$BuildDir,
        [string]$SymbolPath,
        [string]$UploadPath
    )

    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    foreach ($path in @($SymbolPath, $UploadPath)) {
        if (Test-Path $path) { Remove-Item $path -Force }
    }

    $symbols = [System.IO.Compression.ZipFile]::Open($SymbolPath, 'Create')
    try {
        foreach ($binary in @($Executable, $AliasExecutable, $ShellExtensionDll)) {
            $packaged = Join-Path $PackageLayoutDir $binary
            $built = Join-Path $BuildDir $binary
            if ((Get-FileHash $packaged).Hash -ne (Get-FileHash $built).Hash) {
                throw "$binary in the package differs from $built, so its symbols would not match."
            }
            $baseName = [System.IO.Path]::GetFileNameWithoutExtension($binary)
            $publicPdb = Join-Path $BuildDir "$baseName.public.pdb"
            Assert-PathExists $publicPdb "Public symbols for $binary"
            [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $symbols, $publicPdb, "$baseName.pdb", 'Optimal') | Out-Null
        }
    }
    finally {
        $symbols.Dispose()
    }

    $upload = [System.IO.Compression.ZipFile]::Open($UploadPath, 'Create')
    try {
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $upload, $PackagePath, (Split-Path $PackagePath -Leaf), 'NoCompression') | Out-Null
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $upload, $SymbolPath, (Split-Path $SymbolPath -Leaf), 'NoCompression') | Out-Null
    }
    finally {
        $upload.Dispose()
    }
}

function Ensure-TestCertificate {
    param(
        [string]$PfxFile,
        [string]$CerFile
    )

    New-Item -ItemType Directory -Path (Split-Path $PfxFile -Parent) -Force | Out-Null

    if (Test-Path $PfxFile) {
        Write-Host "Reusing existing test certificate: $PfxFile" -ForegroundColor Cyan
        if (!(Test-Path $CerFile)) {
            $existingCert = Get-PfxCertificate -FilePath $PfxFile
            Export-Certificate -Cert $existingCert -FilePath $CerFile | Out-Null
        }
        return
    }

    Write-Host "Generating local self-signed code signing certificate..." -ForegroundColor Cyan
    $subject = $PublisherName
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject -CertStoreLocation "Cert:\CurrentUser\My" -Provider "Microsoft Enhanced RSA and AES Cryptographic Provider" -KeyAlgorithm RSA -KeyLength 2048 -KeyExportPolicy Exportable -HashAlgorithm SHA256 -KeySpec Signature -KeyUsage DigitalSignature -NotAfter (Get-Date).AddYears(5)

    Export-PfxCertificate -Cert $cert -FilePath $PfxFile -Password (Get-TestCertPassword -CreateIfMissing) | Out-Null
    Export-Certificate -Cert $cert -FilePath $CerFile | Out-Null

    Write-Host "Created local test certificate files:" -ForegroundColor Cyan
    Write-Host "  $PfxFile"
    Write-Host "  $CerFile"
}

function Sign-Msix {
    param(
        [string]$PackagePath,
        [string]$SigntoolPath,
        [string]$PfxFile,
        [System.Security.SecureString]$Password
    )

    if (!(Test-Path $PfxFile)) {
        throw "Cannot sign package because the certificate file was not found: $PfxFile"
    }

    $plainTextPassword = [System.Net.NetworkCredential]::new("", $Password).Password
    & $SigntoolPath sign /fd SHA256 /f $PfxFile /p $plainTextPassword /v $PackagePath
    if ($LASTEXITCODE -ne 0) {
        throw "signtool.exe sign failed"
    }
}

function Test-CurrentUserTrustHint {
    param([string]$CerFile)

    if (!(Test-Path $CerFile)) {
        return
    }

    Write-Host ""
    Write-Host "Local install trust setup:" -ForegroundColor Yellow
    Write-Host "  If this machine does not yet trust the certificate, install this file once:"
    Write-Host "    $CerFile"
    Write-Host "  Target store:"
    Write-Host "    Current User"
    Write-Host "        Trusted People"
    Write-Host "  This is a one-time setup for the development machine."
    Write-Host "  After that, future runs will reuse the same certificate and the MSIX can be installed locally by double-clicking."
    Write-Host ""
}

function Remove-TempBuildArtifacts {
    $paths = @(
        $LayoutDir,
        $WorkDir,
        $ValidationDir,
        $SignedValidationDir,
        $LegacySigningDir,
        (Join-Path $DistDir "AppxManifest.xml")
    )

    foreach ($path in $paths) {
        if (Test-Path $path) {
            Remove-Item $path -Recurse -Force
        }
    }

    Get-ChildItem $DistDir -File -Filter "FastMD-*_template.xml" -ErrorAction SilentlyContinue | Remove-Item -Force
}

Assert-PathExists $BuildScript "build.ps1"
Assert-PathExists $PackageScript "build-and-create-portable-app.ps1"

$MakeAppx = Get-LatestSdkToolPath -ToolName "makeappx.exe"
$MakePri = Get-LatestSdkToolPathOrNull -ToolName "makepri.exe"
$Signtool = Get-LatestSdkToolPathOrNull -ToolName "signtool.exe"
if (-not $MakePri) {
    throw "makepri.exe not found in the Windows SDK under $SdkBinRoot"
}
if (-not $Signtool) {
    throw "signtool.exe not found in the Windows SDK under $SdkBinRoot"
}

Write-Host "[1/6] Building and deploying app..." -ForegroundColor Cyan
Push-Location $Root
try {
    Write-Host "[2/6] Creating deployed package..." -ForegroundColor Cyan
    & $PackageScript -Architecture $Architecture -Config $Config -Clean:$Clean -SkipArchive -SkipToolSync:$SkipToolSync
    if ($LASTEXITCODE -ne 0) {
        throw "build-and-create-portable-app.ps1 failed"
    }
}
finally {
    Pop-Location
}

Assert-PathExists $AppDistDir "Packaged app folder"

Write-Host "[3/6] Staging MSIX layout..." -ForegroundColor Cyan
Reset-Directory $LayoutDir
Reset-Directory $WorkDir
New-Item -ItemType Directory -Path $AssetsDir -Force | Out-Null
Copy-Item (Join-Path $AppDistDir '*') -Destination $LayoutDir -Recurse -Force
$architectureBuildDir = if ($Architecture -eq "x64") { "build" } else { "build-$Architecture" }
$ShellExtensionBuildPath = Join-Path $Root "$architectureBuildDir\$ShellExtensionDll"
Assert-PathExists $ShellExtensionBuildPath "FastMDShellExtension.dll build output"
Copy-Item $ShellExtensionBuildPath -Destination (Join-Path $LayoutDir $ShellExtensionDll) -Force
Copy-PackageAssets -DestinationDir $AssetsDir
Write-AppxManifest -Path $ManifestPath -VersionText $Version
Test-AppxManifest -Path $ManifestPath
Test-PackageNativeDependencyClosure -PackageDirectory $LayoutDir -TargetArchitecture $Architecture
Generate-ResourcesPri -MakePriPath $MakePri -ProjectRoot $LayoutDir -ConfigPath $PriConfigPath -ManifestPath $ManifestPath -OutputPath $ResourcesPriPath -IndexName $PackageName

Write-Host "[4/6] Packaging MSIX..." -ForegroundColor Cyan
if (Test-Path $OutputMsix) {
    Remove-Item $OutputMsix -Force
}
& $MakeAppx pack /d $LayoutDir /p $OutputMsix /o
if ($LASTEXITCODE -ne 0) {
    throw "makeappx.exe pack failed"
}

Write-Host "[5/6] Validating package..." -ForegroundColor Cyan
Validate-MsixPackage -PackagePath $OutputMsix -ValidationDir $ValidationDir -ToolPath $MakeAppx

Write-Host "[6/6] Preparing local test signing..." -ForegroundColor Cyan
Ensure-TestCertificate -PfxFile $PfxPath -CerFile $CerPath
Sign-Msix -PackagePath $OutputMsix -SigntoolPath $Signtool -PfxFile $PfxPath -Password (Get-TestCertPassword)
Test-CurrentUserTrustHint -CerFile $CerPath

Validate-MsixPackage -PackagePath $OutputMsix -ValidationDir $SignedValidationDir -ToolPath $MakeAppx

Write-Host "Creating Store upload with symbols..." -ForegroundColor Cyan
New-StoreUpload -PackagePath $OutputMsix -PackageLayoutDir $SignedValidationDir `
    -BuildDir (Join-Path $Root $architectureBuildDir) `
    -SymbolPath (Join-Path $WorkDir "FastMD-$Version-$Architecture.appxsym") -UploadPath $OutputUpload

Write-Host "[Build summary]" -ForegroundColor Cyan
$size = (Get-Item $OutputMsix).Length
$sizeMiB = [Math]::Round($size / 1MB, 2)

Write-Host ""
Write-Host "Package path: $OutputMsix"
Write-Host "Package size: $sizeMiB MiB"
Write-Host "Store upload (package + public symbols): $OutputUpload"
Write-Host "Manifest path: $ManifestPath"
Write-Host "Validation result: PASS"

Remove-TempBuildArtifacts

