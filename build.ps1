param([string]$Project = "gamerom", [switch]$Release)
function Get-NoSpacePath([string]$p) {
    if ($p -notmatch ' ') { return $p }
    $s = (New-Object -ComObject Scripting.FileSystemObject).GetFolder($p).ShortPath
    if ($s -match ' ') { throw "the path '$p' has a space and no short name without one: move the folder to a path without spaces (e.g. C:\ff6gen)" }
    return $s
}
$here = Get-NoSpacePath $PSScriptRoot
if (-not $env:GDK) { $env:GDK = (Resolve-Path "$PSScriptRoot\..\sgdk").Path }
$gdkLong = $env:GDK
$env:GDK = Get-NoSpacePath $env:GDK
$env:SHORT_FLAGS = '-DDEMO=1'
$env:LDSCRIPT = 'md_flat.ld'
New-Item -ItemType Directory -Force "$PSScriptRoot\out" | Out-Null
Push-Location "$PSScriptRoot\$Project"
try {
    if (-not (Select-String -Path src\game_area.h -Pattern '^#define CONTENT_DEMO 1' -Quiet)) { throw "src\game_area.h is not the demo's: run convert.ps1 first" }
    $lib = "out\libmd_ff6.a"
    $deps = @("$gdkLong\lib\libmd.a", "$PSScriptRoot\tools\sgdk_lib.py") + @(Get-ChildItem "$PSScriptRoot\tools\sgdk_patch\xgm2" -File | ForEach-Object { $_.FullName })
    $libTime = if (Test-Path $lib) { (Get-Item $lib).LastWriteTime } else { [datetime]::MinValue }
    if (@($deps | Where-Object { (Get-Item $_).LastWriteTime -gt $libTime }).Count -gt 0) {
        New-Item -ItemType Directory -Force out | Out-Null
        python "$PSScriptRoot\tools\sgdk_lib.py" ($env:GDK -replace '\\', '/') ("$here\$Project\out\libmd_ff6.a" -replace '\\', '/')
        if ($LASTEXITCODE -ne 0) { throw "sgdk_lib.py failed" }
    }
    foreach ($g in @('game_area.c', 'battle_data.c', 'menu_data.c')) {
        if ((Get-Item "src\$g").LastWriteTime -lt (Get-Item src\ff6_pairs.bin).LastWriteTime) { throw "src\$g is older than src\ff6_pairs.bin: run convert.ps1 again" }
    }
    Remove-Item out\src\*.o, out\src\*.d, out\*.o, out\*.d -ErrorAction SilentlyContinue
    $mk = "build.mk"
    $jobs = [Math]::Max(1, [Math]::Min([int]$env:NUMBER_OF_PROCESSORS, 32))
    cmd /c "cd /d `"$here\$Project`" && `"$env:GDK\bin\make.exe`" -j$jobs -f `"$mk`" release SIZEBND=echo `"EXTRA_FLAGS=-DRELEASE=1 -DDEMO=1`" `"LDSCRIPT=md_flat.ld`" 2>&1" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "make failed" }
    if (Test-Path out\short_objs.txt) {
        python "$PSScriptRoot\tools\short_ram.py" ($env:GDK -replace '\\', '/') | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "short_ram.py failed" }
    }
    python "$PSScriptRoot\tools\padrom.py" out\rom.bin -sizealign 131072 -checksum | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "padrom.py failed" }
    $sym = Get-Content out\symbol.txt
    $num = { param($name) $sym | Where-Object { $_ -match " $name$" } | ForEach-Object { [Convert]::ToInt64($_.Split(' ')[0], 16) } | Select-Object -First 1 }
    $bend = (& $num '_bend') -band 0xffff
    if ($bend -and $bend -gt 0xC800) { throw "bss too large: the ROM would not boot" }
    $cend = & $num '_code_end'
    if ($cend -and $cend -gt 0x200000) { throw "code reaches the SRAM bank at 200000" }
    $len = (Get-Item out\rom.bin).Length
    if ($len -gt 0x400000) { throw "the ROM is over 4 MB" }
    Copy-Item out\rom.bin "$PSScriptRoot\out\release.bin"
    Write-Host ("release build: out\release.bin ({0:N0} bytes)" -f $len)
} finally { Pop-Location }
