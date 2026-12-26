param([Parameter(Mandatory = $true)][string]$Rom, [switch]$NoBuild, [switch]$Demo)
if (-not (Test-Path $Rom)) { throw "ROM not found: $Rom" }
$Rom = (Resolve-Path $Rom).Path
Push-Location $PSScriptRoot
try {
    if (-not (Test-Path disasm\assets)) { throw "disasm\ is missing or not ripped (see README)" }
    New-Item -ItemType Directory -Force out | Out-Null
    $ver, $crc = "$(python tools\rom_check.py $Rom)".Split(' ')
    if ($LASTEXITCODE -ne 0) { throw "ROM CRC32 is $crc; this needs Final Fantasy III (US) v1.0 (A27F1C7A) or v1.1 (C0FA0464), unheadered" }
    Write-Host "Final Fantasy III (US) v$ver"
    $src = "gamerom\src"
    if ($VerbosePreference -eq "Continue") { $env:FF6GEN_VERBOSE = "1" }
    if ($Demo) { $env:FF6GEN_DEMO = "1" } else { Remove-Item Env:FF6GEN_DEMO -ErrorAction SilentlyContinue }
    python tools\convert_steps.py $Rom $src
    if ($LASTEXITCODE -ne 0) { throw "the conversion failed (above)" }
    if (-not $NoBuild) {
        Write-Host "== build"
        & .\build.ps1 gamerom
        Write-Host "Done: gamerom\out\rom.bin"
    }
} finally { Pop-Location }
