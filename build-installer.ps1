[CmdletBinding()]
param(
    [string]$StandaloneDirectory = '',
    [string]$OutputDirectory = '',
    [string]$ISCC = '',
    [switch]$IncludeFruitFly,
    [switch]$AllowDirty,
    [switch]$TestPackage
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repositoryRoot = [IO.Path]::GetFullPath($PSScriptRoot)
$isRelease = -not ($AllowDirty -or $TestPackage)
if ($IncludeFruitFly -and -not $isRelease) {
    throw 'Only clean release builds may include the separate fruit fly example.'
}

function Invoke-RepositoryGit {
    param([string[]]$Arguments)
    $result = & git -c "safe.directory=$($repositoryRoot.Replace('\', '/'))" -C $repositoryRoot @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Git failed: $($Arguments[0])" }
    return $result
}

$sourceState = @(Invoke-RepositoryGit -Arguments @('status', '--porcelain'))
if ($sourceState.Count -gt 0 -and -not $AllowDirty) {
    throw 'Commit the release sources first, or use -AllowDirty for a local preview only.'
}
$commit = (Invoke-RepositoryGit -Arguments @('rev-parse', 'HEAD')).Trim()
$builtExecutable = Join-Path $repositoryRoot 'x64\Release\OCTview3R.exe'
if (-not (Test-Path -LiteralPath $builtExecutable)) { throw 'Build Release before packaging.' }
$exeInfo = (Get-Item -LiteralPath $builtExecutable).VersionInfo
$version = $exeInfo.ProductVersion
$citation = Get-Content -LiteralPath (Join-Path $repositoryRoot 'CITATION.cff') -Raw
if ($version -notmatch '^\d+\.\d+\.\d+$' -or $exeInfo.FileVersion -ne "$version.0" -or
    $citation -notmatch ('(?m)^version: "' + [regex]::Escape($version) + '"\s*$')) {
    throw 'Rebuild Release: EXE product/file versions and CITATION.cff must match.'
}
if ([string]::IsNullOrWhiteSpace($OutputDirectory)) {
    $packageName = if ($isRelease) { "release-$version" } else { "preview-$version" }
    $OutputDirectory = Join-Path $repositoryRoot "dist\$packageName"
}
$OutputDirectory = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
$localPackage = Join-Path $repositoryRoot 'OCTview3R\_standalone'
foreach ($reserved in @($localPackage, "$localPackage.zip")) {
    if (($OutputDirectory + '\').StartsWith($reserved + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Choose an output directory outside the managed standalone package.'
    }
}
if ((Test-Path -LiteralPath $OutputDirectory) -and
    @(Get-ChildItem -LiteralPath $OutputDirectory -Force).Count -gt 0) {
    throw 'Output directory is not empty. Use a fresh -OutputDirectory; existing releases are never overwritten.'
}
if ([string]::IsNullOrWhiteSpace($ISCC)) {
    $compiler = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($compiler) { $ISCC = $compiler.Source }
}
if (-not $ISCC -or -not (Test-Path -LiteralPath $ISCC -PathType Leaf)) {
    throw 'Provide the Inno Setup 7.1+ compiler using -ISCC <path-to-ISCC.exe>.'
}
$compilerVersion = & $ISCC --version
if ($LASTEXITCODE -ne 0 -or $compilerVersion -notmatch '^7\.\d+\.\d+$' -or [version]$compilerVersion -lt [version]'7.1.0') {
    throw 'This installer requires Inno Setup 7.1 or later in the 7.x series.'
}

$payloadRoot = Join-Path $OutputDirectory 'payload'
$payloadDirectory = Join-Path $payloadRoot 'OCTview3R'
$deployRuntime = [string]::IsNullOrWhiteSpace($StandaloneDirectory)
if ($deployRuntime) {
    # Never use the previous local release as the starting point for a new one.
    $savedPath, $savedPlugins, $savedVC = $env:PATH, $env:QT_PLUGIN_PATH, $env:VCINSTALLDIR
    try {
        & (Join-Path $repositoryRoot 'deploy-runtime.ps1') -Configuration Release -InstallerPayload -DestinationRoot $payloadRoot
    } finally {
        $env:PATH, $env:QT_PLUGIN_PATH, $env:VCINSTALLDIR = $savedPath, $savedPlugins, $savedVC
    }
    $StandaloneDirectory = $payloadDirectory
} else {
    $StandaloneDirectory = (Get-Item -LiteralPath $StandaloneDirectory).FullName.TrimEnd('\')
    if (($OutputDirectory + '\').StartsWith($StandaloneDirectory + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw 'The output directory must be outside the supplied runtime.'
    }
}
$requiredFiles = @('OCTview3R.exe', 'Qt5Core.dll', 'Qt5Gui.dll', 'Qt5Widgets.dll',
    'Qt5OpenGL.dll', 'Qt5Svg.dll', 'platforms\qwindows.dll', 'imageformats\qsvg.dll',
    'iconengines\qsvgicon.dll', 'vtkCommonCore-8.2.dll', 'vtkRenderingOpenGL2-8.2.dll',
    'vtkRenderingVolumeOpenGL2-8.2.dll', 'vcruntime140.dll', 'vcruntime140_1.dll',
    'msvcp140.dll', 'vcomp140.dll', 'qt.conf', 'LICENSE.txt', 'THIRD_PARTY_NOTICES.md')
foreach ($relativePath in $requiredFiles) {
    if (-not (Test-Path -LiteralPath (Join-Path $StandaloneDirectory $relativePath) -PathType Leaf)) {
        throw "Standalone package is missing $relativePath"
    }
}
$inputFiles = @(Get-ChildItem -LiteralPath $StandaloneDirectory -Recurse -Force)
if (@($inputFiles | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint }).Count) {
    throw 'Reparse points are not permitted in the payload.'
}
if (@($inputFiles | Where-Object { -not $_.PSIsContainer -and $_.Extension -match '^\.(pdb|ilk|obj|tif|tiff|oct|vtk|vti|vtp|vtr)$' }).Count) {
    throw 'Debug files or research datasets were found in the runtime payload.'
}
if ((Get-FileHash $builtExecutable).Hash -ne (Get-FileHash (Join-Path $StandaloneDirectory 'OCTview3R.exe')).Hash) {
    throw 'The standalone EXE differs from the current Release build. Refresh deployment first.'
}

if (-not $deployRuntime) {
    New-Item -ItemType Directory -Path $payloadDirectory -Force | Out-Null
    # A previous manifest would otherwise record its own outdated hash.
    Get-ChildItem -LiteralPath $StandaloneDirectory -Force |
        Where-Object { $_.Name -ne 'BUILD-MANIFEST.json' } |
        Copy-Item -Destination $payloadDirectory -Recurse
}
# Refresh documentation in the isolated payload.
foreach ($name in @('README.md', 'AUTHORS.md', 'CITATION.cff', 'THIRD_PARTY_NOTICES.md', 'CHANGELOG.md')) {
    Copy-Item -LiteralPath (Join-Path $repositoryRoot $name) -Destination $payloadDirectory -Force
}
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'packaging\START_HERE.txt') -Destination $payloadDirectory -Force
New-Item -ItemType Directory -Path (Join-Path $payloadDirectory 'packaging') -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $repositoryRoot "packaging\RELEASE_NOTES-$version.md") -Destination (Join-Path $payloadDirectory 'packaging')
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'packaging\INSTALLER_README.txt') -Destination (Join-Path $payloadDirectory 'INSTALLATION.txt')
$docsDirectory = Join-Path $payloadDirectory 'docs'
New-Item -ItemType Directory -Path $docsDirectory -Force | Out-Null
foreach ($name in @('architecture.md', 'developer-guide.md', 'public-release-checklist.md', 'history-cleanup.md', 'release-test.md')) {
    Copy-Item -LiteralPath (Join-Path $repositoryRoot "docs\$name") -Destination $docsDirectory
}
# Include the illustrated data notes, but not the original TIFF, for offline use.
foreach ($relativePath in @('paper\figures\octview3r-interface.png', 'docs\images\octview3r-about.png',
    'paper\figures\fruit-fly-compare.png', 'OCTview3R\ImageData\README.md')) {
    $destination = Join-Path $payloadDirectory $relativePath
    New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $repositoryRoot $relativePath) -Destination $destination
}

# Ship the actual Qt runtime license texts, not only installer-distribution notices.
$qtSourceDirectory = [IO.Path]::GetFullPath((Join-Path $env:QTDIR '..\Src'))
$qtLicenseDirectory = Join-Path $payloadDirectory 'licenses\qt-runtime'
New-Item -ItemType Directory -Path $qtLicenseDirectory -Force | Out-Null
foreach ($name in @('LICENSE.GPLv3', 'LICENSE.LGPLv3', 'LICENSE.LGPLv21')) {
    $licensePath = Join-Path $qtSourceDirectory $name
    if (-not (Test-Path -LiteralPath $licensePath)) { throw "Missing Qt runtime license: $licensePath" }
    Copy-Item -LiteralPath $licensePath -Destination $qtLicenseDirectory
}
foreach ($module in @('qtbase', 'qtsvg')) {
    $thirdPartyDirectory = Join-Path $qtSourceDirectory "$module\src\3rdparty"
    if (-not (Test-Path -LiteralPath $thirdPartyDirectory)) { continue }
    Get-ChildItem -LiteralPath $thirdPartyDirectory -Recurse -File |
        Where-Object { $_.Name -match 'LICENSE|COPYING|NOTICE|COPYRIGHT|^FTL\.TXT$|^README' } |
        ForEach-Object {
            $relativePath = $_.FullName.Substring($qtSourceDirectory.Length).TrimStart('\')
            $destination = Join-Path $qtLicenseDirectory $relativePath
            New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
            Copy-Item -LiteralPath $_.FullName -Destination $destination
        }
}

$manifest = [ordered]@{
    application = 'OCTview3R'; version = $version; platform = 'windows-x64'
    source_commit = $commit; source_dirty = ($sourceState.Count -gt 0)
    test_package = [bool]$TestPackage; compiler = "Inno Setup $compilerVersion"
    built_utc = [DateTime]::UtcNow.ToString('o')
    files = @(Get-ChildItem -LiteralPath $payloadDirectory -Recurse -Force -File | Sort-Object FullName |
        ForEach-Object { [ordered]@{
            path = $_.FullName.Substring($payloadDirectory.Length + 1).Replace('\', '/')
            bytes = $_.Length; sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        } })
}
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $payloadDirectory 'BUILD-MANIFEST.json') -Encoding UTF8
$compilerArguments = @('--quiet', "--define=PayloadDir=$payloadDirectory", "--define=AppVersion=$version", "--define=BuildOutputDir=$OutputDirectory")
if ($TestPackage) {
    $compilerArguments += '--define=AppIdValue=OCTview3R.InstallerSmokeTest.x64'
    $compilerArguments += '--define=InstallerTestBuild=1'
}
& $ISCC @compilerArguments (Join-Path $repositoryRoot 'packaging\OCTview3R.iss')
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed: $LASTEXITCODE" }

$zipName = "OCTview3R-$version-windows-x64-portable.zip"
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($payloadDirectory, (Join-Path $OutputDirectory $zipName),
    [IO.Compression.CompressionLevel]::Optimal, $true)
$artifactNames = @("OCTview3R-$version-windows-x64-setup.exe", $zipName)
# A preview or smoke build cannot represent a clean source release.
if ($isRelease) {
    $sourceName = "OCTview3R-$version-source.zip"
    $sourcePath = Join-Path $OutputDirectory $sourceName
    Invoke-RepositoryGit -Arguments @('archive', '--format=zip', "--prefix=OCTview3R-$version/", "--output=$sourcePath", $commit)
    $artifactNames += $sourceName
    if ($IncludeFruitFly) {
        $exampleName = "OCTview3R-$version-fruit-fly.zip"
        & (Join-Path $repositoryRoot 'packaging\package-fruit-fly.ps1') -Destination (Join-Path $OutputDirectory $exampleName)
        $artifactNames += $exampleName
    }
}
$artifactNames | ForEach-Object {
    $hash = (Get-FileHash -LiteralPath (Join-Path $OutputDirectory $_) -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $_"
} | Set-Content -LiteralPath (Join-Path $OutputDirectory 'SHA256SUMS.txt') -Encoding ASCII
Write-Host "Installer and portable ZIP created: $OutputDirectory"
if ($isRelease) {
    & (Join-Path $repositoryRoot 'packaging\update-standalone.ps1') -PayloadDirectory $payloadDirectory
} else {
    Write-Warning 'LOCAL PREVIEW ONLY: standalone package unchanged. Do not publish these artifacts.'
}
