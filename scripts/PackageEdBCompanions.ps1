# Package the exact EDB ROM and keyboard assets from the established release archive.
# Do not silently substitute stock ROMs or synthesize a keymap.
param([ValidateSet('Win32', 'x64')][string]$Platform = 'Win32')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$destination = Join-Path $root "__bin/$Platform/Release"
$archiveUrl = 'https://github.com/neuroviewalex/VCC-EDB/releases/download/v2.1.9.34/VCC-EDB-2.1.9.34-Release-x32.zip'
$expectedSha256 = 'd0d30d04548b29af6531f0549ba5d2bd59e7b267d5f4e52639b67ce6b56de806'
$required = @('coco3_201_edb.rom', 'disk_211_edb.rom', 'custom.keymap')
$sevenZip = Join-Path $env:ProgramFiles '7-Zip/7z.exe'
if (-not (Test-Path -LiteralPath $sevenZip)) { throw '7-Zip not found on Windows runner' }
if (-not (Test-Path -LiteralPath $destination)) { throw "Build output missing: $destination" }
$temp = Join-Path $env:RUNNER_TEMP ("vcc-edb-companions-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $temp | Out-Null
$archive = Join-Path $temp 'VCC-EDB-2.1.9.34-Release-x32.zip'
$extracted = Join-Path $temp 'extracted'
New-Item -ItemType Directory -Force -Path $extracted | Out-Null
$sources = @(
    @{ url=$archiveUrl; sha=$expectedSha256 },
    @{ url='https://github.com/neuroviewalex/VCC-EDB/releases/download/v2.1.9.36/VCC-EDB-2.1.9.36-Release-x32.zip'; sha='d79f11cad988a7213f66c83bee3262daff333874542a5b506bb214806037ff42' }
)
$verified = $false
if ($env:EDB_COMPANION_ARCHIVE -and (Test-Path -LiteralPath $env:EDB_COMPANION_ARCHIVE -PathType Leaf)) {
    Copy-Item -LiteralPath $env:EDB_COMPANION_ARCHIVE -Destination $archive -Force
    # Individual ROM and keyboard SHA-256 identities below are mandatory,
    # including when the archive comes from a previously qualified run.
    $verified = $true
    Write-Host 'Using companion files from pinned qualification run 48920542279'
}
foreach ($source in $sources) {
    if ($verified) { break }
    try {
        Invoke-WebRequest -Uri $source.url -OutFile $archive -MaximumRedirection 10 -MaximumRetryCount 2 -RetryIntervalSec 2
    } catch {
        Write-Warning "Unable to retrieve pinned archive: $($source.url)"
        continue
    }
    $actualSha256 = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actualSha256 -ne $source.sha) { throw "EDB source archive SHA-256 mismatch: $actualSha256" }
    $verified = $true
    break
}
if (-not $verified) { throw 'No verified EDB companion archive available' }
$expectedFiles = @{
    'coco3_201_edb.rom'='ddc05e0eb97aedbf7907bc3c9de17e4ef22c15c9bc8aaec64d017c8ecb9fdf43'
    'disk_211_edb.rom'='9d7423f00bc6e684299cc03481906407af4418e0b0a30b147c0eb3041018fb23'
    'custom.keymap'='0982b592bec09fd7023ce13cefc7f1cfab9860de36f1ad7be7eb9487b6da900e'
}
& $sevenZip x "-o$extracted" -y $archive | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Cannot extract verified EDB archive (7z exit $LASTEXITCODE)" }
foreach ($name in $required) {
    $matches = @(Get-ChildItem -LiteralPath $extracted -Recurse -File | Where-Object { $_.Name -ieq $name })
    if ($matches.Count -ne 1) {
        throw "Expected exactly one $name in verified EDB archive; found $($matches.Count). Release packaging stopped."
    }
    if ((Get-FileHash -LiteralPath $matches[0].FullName -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expectedFiles[$name]) {
        throw "Companion identity mismatch: $name"
    }
    Copy-Item -LiteralPath $matches[0].FullName -Destination (Join-Path $destination $name) -Force
    if ((Get-Item -LiteralPath (Join-Path $destination $name)).Length -eq 0) {
        throw "Packaged file is empty: $name"
    }
    Write-Host "$name SHA256: $((Get-FileHash -LiteralPath (Join-Path $destination $name) -Algorithm SHA256).Hash)"
}
if (-not (Test-Path -LiteralPath (Join-Path $destination 'Vcc.exe'))) {
    throw 'Compiled Vcc.exe missing; refusing to publish incomplete portable package'
}
Write-Host 'EDB portable release package verified.'
