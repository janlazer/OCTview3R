# Package only the approved cropped scan, never the contents of ImageData.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Destination
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$name = '2022-09-08_Fruitfly_LSM02_0002_Mode3D_cropped.tif'
$sha256 = 'af0558aeb61f330fedf08e18d2a46b593e0e80775fb8fa72f86e94df6eec6185'
$source = Get-Item -LiteralPath (Join-Path $PSScriptRoot "..\OCTview3R\ImageData\$name")
if ($source.Length -ne 237174080 -or (Get-FileHash -LiteralPath $source.FullName -Algorithm SHA256).Hash -ne $sha256) {
    throw 'The fruit fly TIFF does not match the approved example. No ZIP created.'
}

# CreateNew prevents replacing an earlier artifact. Fix the entry timestamp
# so copies of the same TIFF do not depend on the local filesystem date.
$file = [IO.File]::Open($Destination, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
try {
    $zip = [IO.Compression.ZipArchive]::new($file, [IO.Compression.ZipArchiveMode]::Create, $true)
    try {
        $entry = $zip.CreateEntry($name, [IO.Compression.CompressionLevel]::Optimal)
        $entry.LastWriteTime = [DateTimeOffset]::new(1980, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
        $target = $entry.Open()
        try {
            $inputFile = $source.OpenRead()
            try { $inputFile.CopyTo($target) } finally { $inputFile.Dispose() }
        } finally { $target.Dispose() }
    } finally { $zip.Dispose() }
} finally { $file.Dispose() }

$check = [IO.Compression.ZipFile]::OpenRead($Destination)
try {
    if ($check.Entries.Count -ne 1 -or $check.Entries[0].FullName -cne $name) {
        throw 'Unexpected fruit fly archive contents.'
    }
    $stream = $check.Entries[0].Open()
    try {
        if ((Get-FileHash -InputStream $stream -Algorithm SHA256).Hash -ne $sha256) {
            throw 'The extracted fruit fly TIFF differs from the original.'
        }
    } finally { $stream.Dispose() }
} finally { $check.Dispose() }
Write-Host "Verified fruit fly example: $Destination"
