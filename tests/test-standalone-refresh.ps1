[CmdletBinding()]
param([string]$ReleasePayload = '')

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath (Join-Path $PSScriptRoot '..')).FullName
$sandbox = Join-Path $root ('tmp\standalone-test-' + [Guid]::NewGuid().ToString('N'))
$scriptDir = Join-Path $sandbox 'packaging'
$app = Join-Path $sandbox 'OCTview3R'
$local = Join-Path $app '_standalone'
$zip = "$local.zip"
$payload = Join-Path $sandbox 'payload'
$fixture = Join-Path $payload 'platforms\test.dll'
$update = Join-Path $scriptDir 'update-standalone.ps1'
New-Item -ItemType Directory -Path $scriptDir, $app, (Join-Path $payload 'platforms') | Out-Null
# The copy targets the sandbox only, never the developer's actual standalone.
Copy-Item -LiteralPath (Join-Path $root 'packaging\update-standalone.ps1') -Destination $update

function Write-Fixture([string]$Version, [switch]$Dirty, [switch]$TestPackage) {
    $files = foreach ($name in @('OCTview3R.exe', 'platforms/test.dll')) {
        $path = Join-Path $payload $name
        Set-Content -LiteralPath $path -Value "$Version $name" -Encoding ASCII
        @{ path = $name; sha256 = (Get-FileHash -LiteralPath $path).Hash }
    }
    @{
        application = 'OCTview3R'; version = $Version
        source_dirty = [bool]$Dirty; test_package = [bool]$TestPackage; files = $files
    } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $payload 'BUILD-MANIFEST.json') -Encoding UTF8
}

function Assert-Previous {
    if ((Get-FileHash -LiteralPath $zip).Hash -ne $oldHash -or
        (Get-Content -LiteralPath (Join-Path $local 'platforms\test.dll')) -ne '1.0.0 platforms/test.dll' -or
        -not (Test-Path -LiteralPath (Join-Path $local 'obsolete.dll'))) {
        throw 'Previous standalone was not preserved.'
    }
}

function Assert-Rejected([string]$Reason) {
    try { & $update -PayloadDirectory $payload }
    catch {
        if ($_.Exception.Message -notmatch $Reason) { throw }
        Assert-Previous
        return
    }
    throw "Expected an error matching $Reason."
}

Write-Fixture '1.0.0'
& $update -PayloadDirectory $payload
$oldHash = (Get-FileHash -LiteralPath $zip).Hash
Set-Content -LiteralPath (Join-Path $local 'obsolete.dll') -Value 'must not carry over'
Write-Fixture '2.0.0' -Dirty
Assert-Rejected 'clean OCTview3R release'
Write-Fixture '2.0.0' -TestPackage
Assert-Rejected 'clean OCTview3R release'
Write-Fixture '2.0.0'
Set-Content -LiteralPath $fixture -Value 'damaged'
Assert-Rejected 'does not match the release'

Write-Fixture '2.0.0'
# Lock the previous ZIP so the second rename fails after moving the folder.
$lock = [IO.File]::Open($zip, 'Open', 'Read', 'Read')
try { Assert-Rejected 'Move' } finally { $lock.Dispose() }
& $update -PayloadDirectory $payload
if ((Get-Content -LiteralPath (Join-Path $local 'platforms\test.dll')) -ne '2.0.0 platforms/test.dll' -or
    (Test-Path -LiteralPath (Join-Path $local 'obsolete.dll'))) {
    throw 'The updated folder does not match the new release.'
}
$backup = @(Get-ChildItem -LiteralPath (Join-Path $sandbox 'dist') -Recurse -Filter 'obsolete.dll')
if ($backup.Count -ne 1 -or (Get-FileHash -LiteralPath ($backup[0].Directory.FullName + '.zip')).Hash -ne $oldHash) {
    throw 'Backup missing or incomplete.'
}
if ($ReleasePayload) {
    & $update -PayloadDirectory $ReleasePayload
}
Write-Host "PASS: standalone deployment, rollback, backup and ZIP checks in $sandbox"
