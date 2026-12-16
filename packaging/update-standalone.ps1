[CmdletBinding()]
param([Parameter(Mandatory)][string]$PayloadDirectory)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem

# All renames stay on the repository volume, even with an external -OutputDirectory.
$root = (Get-Item -LiteralPath (Join-Path $PSScriptRoot '..')).FullName
$app = Join-Path $root 'OCTview3R'
$dist = Join-Path $root 'dist'
$target = Join-Path $app '_standalone'
$targetZip = "$target.zip"
foreach ($path in @($app, $dist, $target, $targetZip)) {
    if (Test-Path -LiteralPath $path) {
        $item = Get-Item -LiteralPath $path -Force
        if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            ($item.PSIsContainer -ne ($path -ne $targetZip))) {
            throw "Unexpected file type or link at $path"
        }
    }
}
if (-not (Test-Path -LiteralPath $app -PathType Container)) { throw "Missing application directory: $app" }

$PayloadDirectory = (Get-Item -LiteralPath $PayloadDirectory).FullName
$manifestFile = Join-Path $PayloadDirectory 'BUILD-MANIFEST.json'
$manifest = Get-Content -LiteralPath $manifestFile -Raw -Encoding UTF8 | ConvertFrom-Json
if ($manifest.application -ne 'OCTview3R' -or $manifest.source_dirty -or $manifest.test_package) {
    throw 'Only a clean OCTview3R release can replace the standalone package.'
}
$hashes = @{ 'BUILD-MANIFEST.json' = (Get-FileHash -LiteralPath $manifestFile).Hash }
foreach ($file in $manifest.files) {
    $hashes.Add($file.path, $file.sha256)
}
if (-not $hashes.ContainsKey('OCTview3R.exe')) { throw 'Missing executable in release manifest.' }

$id = [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0, 8)
$stage = Join-Path $dist "standalone-stage-$id"
$backup = Join-Path $dist "standalone-backup-$id"
$next = Join-Path $stage '_standalone'
$nextZip = "$next.zip"
$previous = Join-Path $backup '_standalone'
$previousZip = "$previous.zip"

New-Item -ItemType Directory -Path $stage | Out-Null
Copy-Item -LiteralPath $PayloadDirectory -Destination $next -Recurse -Force
[IO.Compression.ZipFile]::CreateFromDirectory($next, $nextZip, [IO.Compression.CompressionLevel]::Optimal, $true)

# Match both copies to the release, including the manifest itself. Windows
# PowerShell 5.1 and PowerShell 7 use different ZIP path separators.
$archive = [IO.Compression.ZipFile]::OpenRead($nextZip)
try {
    foreach ($entry in $archive.Entries) {
        $name = $entry.FullName.Replace('\', '/')
        if ($name.EndsWith('/')) { continue }
        if (-not $name.StartsWith('_standalone/')) { throw "Invalid standalone ZIP path: $name" }
        $relative = $name.Substring('_standalone/'.Length)
        if (-not $hashes.ContainsKey($relative) -or
            (Get-FileHash -LiteralPath (Join-Path $next $relative)).Hash -ne $hashes[$relative]) {
            throw "Standalone file does not match the release: $relative"
        }
        $stream = $entry.Open()
        try {
            if ((Get-FileHash -InputStream $stream).Hash -ne $hashes[$relative]) {
                throw "Standalone ZIP checksum mismatch: $relative"
            }
        } finally { $stream.Dispose() }
        $hashes.Remove($relative)
    }
    if ($hashes.Count) { throw "Missing standalone files: $($hashes.Keys -join ', ')" }
} finally { $archive.Dispose() }

# Keep a recoverable copy of both old outputs, including any local additions.
# Move() refuses to merge directories or overwrite a concurrent build.
$hadFolder = [IO.Directory]::Exists($target)
$hadZip = [IO.File]::Exists($targetZip)
if ($hadFolder -or $hadZip) {
    New-Item -ItemType Directory -Path $backup | Out-Null
    Write-Host "Previous standalone backup: $backup"
}
$placedFolder = $false
try {
    if ($hadFolder) { [IO.Directory]::Move($target, $previous) }
    if ($hadZip) { [IO.File]::Move($targetZip, $previousZip) }
    [IO.Directory]::Move($next, $target)
    $placedFolder = $true
    [IO.File]::Move($nextZip, $targetZip)
} catch {
    if ($placedFolder) { [IO.Directory]::Move($target, $next) }
    if ([IO.File]::Exists($previousZip)) { [IO.File]::Move($previousZip, $targetZip) }
    if ([IO.Directory]::Exists($previous)) { [IO.Directory]::Move($previous, $target) }
    throw
}
[IO.Directory]::Delete($stage) # Empty after both successful moves.
Write-Host "Standalone v$($manifest.version) verified and updated: $target and $targetZip"
