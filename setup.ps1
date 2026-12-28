param([string]$Rom, [string]$Game, [switch]$NoMdPlus, [switch]$Yes, [switch]$Verbose)
$root = $PSScriptRoot
Set-Location $root
$OutName = "ff6gen"
if (Select-String -Path "$root\tools\content.json" -Pattern '"profile":\s*"demo"' -Quiet) {
    $m = Select-String -Path "$root\gamerom\src\version.c" -Pattern '#define DEMO_VERSION "v(\d+)\.(\d+)' | Select-Object -First 1
    $OutName = "ff6gen_demo_v{0}{1:D2}" -f $m.Matches[0].Groups[1].Value, [int]$m.Matches[0].Groups[2].Value
}
$DisasmSha = "813013276c952fdd27edcf7b8b86f17291542cbf"
$ToolsSha = "f023d6b2ebdafd5a23a79264a9a3775ff5ea537e"
$SgdkUrl = "https://github.com/Stephane-D/SGDK/releases/download/v2.11/sgdk211.7z"
$VgmUrl = "https://github.com/vgmstream/vgmstream/releases/download/r2168/vgmstream-win64.zip"
$RomSize = 3145728

New-Item -ItemType Directory -Force "$root\out" | Out-Null
$Log = "$root\out\setup.log"
$script:LogUsed = $false
$Oem = [System.Text.Encoding]::GetEncoding([System.Globalization.CultureInfo]::CurrentCulture.TextInfo.OEMCodePage)
function Log-Text($text) { try { [System.IO.File]::AppendAllText($Log, "$text`r`n", $Oem) } catch {} }
Log-Text "`r`n######## setup run $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') ########"
function Show-LogTail {
    if ($Verbose -or -not $script:LogUsed -or -not (Test-Path -LiteralPath $Log)) { return }
    Write-Host "  last lines of $Log :" -ForegroundColor Yellow
    foreach ($l in (Get-Content -LiteralPath $Log -Tail 30)) { Write-Host "    $l" }
}
function Show-FileHint {
    if (-not (Test-Path -LiteralPath $Log)) { return }
    $tail = (Get-Content -LiteralPath $Log -Tail 200) -join "`n"
    if ($tail -match 'PermissionError|Access is denied|being used by another process|WinError 32|WinError 5\b|Permission denied|cannot access the file') {
        Write-Host ""
        Write-Host "  A file could not be written or read. If this folder is synced (OneDrive, Dropbox, Google Drive) or an" -ForegroundColor Yellow
        Write-Host "  antivirus is scanning it, move the folder somewhere plain, such as C:\ff6gen, and run setup again." -ForegroundColor Yellow
    }
}
function Fail($msg) { Show-LogTail; Show-FileHint; Write-Host ""; Write-Host "FAILED: $msg" -ForegroundColor Red; if (-not $Verbose) { Write-Host "Log: $Log" }; Write-Host "Fix that and run setup again: what is done already is kept."; exit 1 }
$script:StepStart = Get-Date
function Step($n, $msg) {
    Write-Host ""; Write-Host "[$n/9] $msg" -ForegroundColor Cyan; $script:LogUsed = $false; Log-Text "`r`n==== [$n/9] $msg ===="
}
function Running($msg) { if ($Verbose) { Write-Host "  running: $msg" } else { Log-Text "running: $msg" } }
function Invoke-Tool($exe, [string[]]$tool_args, $dir) {
    if ($Verbose) {
        if ($dir) { Push-Location $dir }
        & $exe @tool_args | Out-Host
        $rc = $LASTEXITCODE
        if ($dir) { Pop-Location }
        return $rc
    }
    $line = '"' + $exe + '" ' + (($tool_args | ForEach-Object { '"' + $_ + '"' }) -join ' ')
    $bat = Join-Path $env:TEMP "ff6gen_setup_step.cmd"
    $text = "@echo off`r`n"
    if ($dir) { $text += 'cd /d "' + $dir + '"' + "`r`n" }
    $text += ($line -replace '%', '%%') + ' >> "' + $Log + '" 2>&1' + "`r`nexit /b %errorlevel%`r`n"
    [System.IO.File]::WriteAllText($bat, $text, $Oem)
    $script:LogUsed = $true
    $p = Start-Process -FilePath $bat -NoNewWindow -Wait -PassThru
    return $p.ExitCode
}
$PsExe = Join-Path $env:SystemRoot "System32\WindowsPowerShell\v1.0\powershell.exe"
function New-Owner { Add-Type -AssemblyName System.Windows.Forms; $o = New-Object System.Windows.Forms.Form; $o.TopMost = $true; return $o }
function Select-File($title, $filter, $dir) {
    $o = New-Owner; $d = New-Object System.Windows.Forms.OpenFileDialog
    $d.Title = $title; $d.Filter = $filter; $d.InitialDirectory = $dir
    $r = $d.ShowDialog($o); $o.Dispose()
    if ($r -eq [System.Windows.Forms.DialogResult]::OK) { return $d.FileName } else { return $null }
}
function Select-Folder($desc, $dir) {
    $o = New-Owner; $d = New-Object System.Windows.Forms.FolderBrowserDialog
    $d.Description = $desc; if ($dir -and (Test-Path $dir)) { $d.SelectedPath = $dir }
    $r = $d.ShowDialog($o); $o.Dispose()
    if ($r -eq [System.Windows.Forms.DialogResult]::OK) { return $d.SelectedPath } else { return $null }
}
function Ok($msg) { Write-Host "  OK: $msg" -ForegroundColor Green }
function Warn($msg) { Write-Host "  WARNING: $msg" -ForegroundColor Yellow }
function Get-File($url, $dest) {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $ProgressPreference = "SilentlyContinue"
    Invoke-WebRequest -Uri $url -OutFile $dest -UseBasicParsing
}

function Find-Python {
    $cands = @()
    $cmd = Get-Command python -ErrorAction SilentlyContinue
    if ($cmd) { $cands += $cmd.Source }
    if (Get-Command py -ErrorAction SilentlyContinue) {
        foreach ($l in (py -0p 2>$null)) { if ("$l" -match '([A-Za-z]:\\.*\.exe)\s*$') { $cands += $Matches[1] } }
    }
    $cands += @(Get-ChildItem "$env:LOCALAPPDATA\Programs\Python\Python3*\python.exe" -ErrorAction SilentlyContinue | Sort-Object FullName -Descending | ForEach-Object { $_.FullName })
    foreach ($c in $cands) {
        $info = & $c -c "import sys;print('%d.%d|%s' % (sys.version_info[0], sys.version_info[1], sys.executable))" 2>$null
        if ($LASTEXITCODE -ne 0 -or -not $info) { continue }
        $ver, $exe = "$info".Trim().Split('|')
        $p = $ver.Split('.')
        if ([int]$p[0] -gt 3 -or ([int]$p[0] -eq 3 -and [int]$p[1] -ge 10)) { return @($exe, $ver) }
    }
    return $null
}
$sgdkFiles = @("bin\make.exe", "bin\gcc.exe", "makefile.gen", "md.ld", "lib\libmd.a", "inc\genesis.h")
function Test-Sgdk($dir) {
    if (-not $dir -or -not (Test-Path $dir)) { return $false }
    foreach ($f in $sgdkFiles) { if (-not (Test-Path (Join-Path $dir $f))) { return $false } }
    return $true
}
function Find-GameDir($dir) {
    if (-not $dir -or -not (Test-Path -LiteralPath $dir)) { return $null }
    $b = Get-ChildItem -LiteralPath $dir -Recurse -Depth 6 -Filter "ff6_bgm_assets_all_*.bundle" -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $b) {
        $up = Split-Path $dir -Parent
        while ($up -and -not $b) {
            if (Test-Path -LiteralPath "$up\FINAL FANTASY VI_Data") { $b = Get-ChildItem -LiteralPath "$up\FINAL FANTASY VI_Data" -Recurse -Filter "ff6_bgm_assets_all_*.bundle" -ErrorAction SilentlyContinue | Select-Object -First 1 }
            $up = Split-Path $up -Parent
        }
    }
    if (-not $b) { return $null }
    if ($b.Directory.Parent.Parent.Parent.Name -ne "FINAL FANTASY VI_Data") { return $null }
    return $b.Directory.Parent.Parent.Parent.Parent.FullName
}

Step 1 "Checking what is needed"
if ($root -match '[^\x00-\x7F]') { Warn "this folder's path has non-English letters; if the build fails, move the folder to a plain one such as C:\ff6gen." }
if (-not $Rom) {
    $found = @(Get-ChildItem -LiteralPath $root -File | Where-Object { $_.Extension -match '^\.(sfc|smc)$' -and ($_.Length -eq $RomSize -or $_.Length -eq $RomSize + 512) })
    if ($found.Count -ge 1) { $Rom = $found[0].FullName; if ($found.Count -gt 1) { Write-Host "  several ROMs here: using $($found[0].Name) (or pass -Rom `"file`")" } }
}
if (-not $Rom -and -not $Yes) {
    Write-Host "  no ROM in this folder: pick your Final Fantasy III (USA) ROM in the window that opens"
    $Rom = Select-File "Your Final Fantasy III (USA) ROM (v1.0 or v1.1)" "SNES ROM (*.sfc;*.smc)|*.sfc;*.smc|All files (*.*)|*.*" $root
}
if (-not $Rom) { Fail "no ROM chosen. Put your Final Fantasy III (USA) .sfc or .smc in this folder (or pass -Rom `"C:\path\file.sfc`")." }
$Rom = "$Rom".Trim().Trim('"').Trim("'")
if (-not (Test-Path -LiteralPath $Rom -PathType Leaf)) { Fail "ROM not found: '$Rom'." }
$Rom = (Resolve-Path -LiteralPath $Rom).Path
$size = (Get-Item -LiteralPath $Rom).Length
if ($size -ne $RomSize -and $size -ne $RomSize + 512) {
    Fail ("'$(Split-Path $Rom -Leaf)' is $size bytes; Final Fantasy III (US) is $RomSize bytes ($($RomSize + 512) with a copier header). " +
          "It needs the SNES Final Fantasy III (US), not Final Fantasy VI Advance, a translation or a hack.")
}
Ok "ROM: $(Split-Path $Rom -Leaf)"
$py = Find-Python
$needPy = -not $py
$needLibs = $true
if ($py) { & $py[0] -c "import numpy, PIL" 2>$null; $needLibs = ($LASTEXITCODE -ne 0) }
if ($env:GDK) { $sgdk = $env:GDK } else { $sgdk = Join-Path (Split-Path $root -Parent) "sgdk" }
if ($env:GDK -and -not (Test-Sgdk $sgdk)) { Fail "GDK is set to '$env:GDK' but that is not an SGDK folder (expected $($sgdkFiles -join ', ')). Fix or clear GDK." }
$needSgdk = -not (Test-Sgdk $sgdk)
$needDisasm = -not (Test-Path "$root\disasm\tools\extract_assets.py")
if (Test-Path "$root\disasm" -PathType Container) {
    if ($needDisasm) { Fail "disasm\ is there but incomplete (a stopped download?). Delete the disasm folder and run setup again." }
}
$gameDir = $null
if (-not $NoMdPlus) {
    if ($Game) {
        $gameDir = Find-GameDir $Game
        if (-not $gameDir) { Fail "no FF6 Pixel Remaster music (ff6_bgm_assets_all_*.bundle) under '$Game'" }
    } else {
        $libs = @()
        $sp = (Get-ItemProperty "HKCU:\Software\Valve\Steam" -ErrorAction SilentlyContinue).SteamPath
        if ($sp) {
            $libs += $sp
            $vdf = Join-Path $sp "steamapps\libraryfolders.vdf"
            if (Test-Path $vdf) { foreach ($mm in [regex]::Matches((Get-Content $vdf -Raw), '"path"\s+"([^"]+)"')) { $libs += $mm.Groups[1].Value -replace '\\\\', '\' } }
        }
        $libs += "${env:ProgramFiles(x86)}\Steam"
        foreach ($l in ($libs | Select-Object -Unique)) {
            $gameDir = Find-GameDir (Join-Path $l "steamapps\common\FINAL FANTASY VI PR")
            if ($gameDir) { break }
        }
    }
}
$vgmDir = "$root\refdocs\_dl\vgmstream\r2168"
$needMd = $false
if ($gameDir) {
    $needUnity = $true
    if ($py) { & $py[0] -c "import UnityPy" 2>$null; $needUnity = ($LASTEXITCODE -ne 0) }
    $needVgm = -not (Test-Path "$vgmDir\vgmstream-cli.exe")
    $needMd = $needUnity -or $needVgm
    Ok "FF6 Pixel Remaster found (MD+ music): $gameDir"
}
$free = (Get-PSDrive ((Get-Item $root).PSDrive.Name)).Free
$needGB = 0.6 + $(if ($needSgdk) { 0.6 } else { 0 }) + $(if ($needDisasm) { 0.2 } else { 0 }) + $(if ($gameDir) { 0.8 } else { 0 })
if ($free -lt $needGB * 1GB) { Fail ("only {0:N1} GB free on drive {1}:, setup needs about {2:N1} GB. Free some space, or move this folder to another drive." -f ($free / 1GB), (Get-Item $root).PSDrive.Name, $needGB) }
$plan = @()
if ($needPy) { $plan += "Python 3.12 (winget, about 25 MB)" }
if ($needLibs) { $plan += "numpy and Pillow (pip, about 20 MB)" }
if ($needSgdk) { $plan += "SGDK 2.11, the Genesis compiler (github.com, about 54 MB) into $sgdk" }
if ($needDisasm) { $plan += "the FF6 disassembly, everything8215/ff6 (github.com, about 5 MB) into disasm\" }
$mdPlan = @()
if ($needMd -and $needUnity) { $mdPlan += "UnityPy (pip, about 5 MB)" }
if ($needMd -and $needVgm) { $mdPlan += "vgmstream r2168 (github.com, about 4.4 MB)" }
if ($plan.Count + $mdPlan.Count -eq 0) {
    Ok "nothing to download"
} else {
    Write-Host "  To build the ROM, setup will download and install:"
    foreach ($p in $plan) { Write-Host "    - $p" }
    if ($mdPlan.Count) { Write-Host "  For MD+ music (optional):"; foreach ($p in $mdPlan) { Write-Host "    - $p" } }
    if (-not $Yes) {
        if ($mdPlan.Count) { $a = Read-Host "  Go ahead? [Y]es / [N]o / [S]kip MD+" } else { $a = Read-Host "  Go ahead? [Y/n]" }
        if ($a -match '^(n|no)$') { Fail "nothing downloaded. Run setup again when you are ready." }
        if ($a -match '^(s|skip)$') { $gameDir = $null; $mdPlan = @() }
    }
}

Step 2 "Python 3.10 or newer"
if ($needPy) {
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        Fail ("Python 3.10+ is not installed and winget is not available to install it. Install Python from https://www.python.org/downloads/ " +
              "(tick 'Add python.exe to PATH'), then run setup again.")
    }
    Write-Host "  installing Python 3.12 (a minute or two)"
    Running "winget install -e --id Python.Python.3.12 --scope user"
    Invoke-Tool winget @("install", "-e", "--id", "Python.Python.3.12", "--scope", "user", "--silent", "--accept-package-agreements", "--accept-source-agreements") | Out-Null
    $py = Find-Python
    if (-not $py) { Fail "the Python install did not finish. Install Python 3.12 from https://www.python.org/downloads/ (tick 'Add python.exe to PATH'), then run setup again." }
}
$pyExe, $pyVer = $py
$env:Path = (Split-Path $pyExe) + ";" + (Join-Path (Split-Path $pyExe) "Scripts") + ";" + $env:Path
Ok "Python $pyVer ($pyExe)"

Step 3 "numpy and Pillow"
python -c "import numpy, PIL" 2>$null
if ($LASTEXITCODE -ne 0) {
    Running "python -m pip install --user numpy pillow"
    $rc = Invoke-Tool python @("-m", "pip", "install", "--user", "numpy", "pillow")
    if ($rc -ne 0) { Fail "pip could not install numpy and Pillow (no internet?). Or run: python -m pip install --user numpy pillow" }
    python -c "import numpy, PIL" 2>$null
    if ($LASTEXITCODE -ne 0) { Fail "numpy / Pillow still cannot be imported after the install" }
}
Ok "numpy and Pillow"

Step 4 "SGDK 2.11, the Genesis compiler"
if ($needSgdk) {
    $tmp = Join-Path $env:TEMP "ff6gen_sgdk"
    if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
    New-Item -ItemType Directory $tmp | Out-Null
    $arc = Join-Path $tmp "sgdk.7z"
    Write-Host "  downloading SGDK (54 MB)"
    try { Get-File $SgdkUrl $arc } catch { Fail "the SGDK download failed ($($_.Exception.Message)). Check the internet connection, or download $SgdkUrl yourself and unpack it to $sgdk" }
    $ex = Join-Path $tmp "x"
    New-Item -ItemType Directory $ex | Out-Null
    Write-Host "  unpacking (a minute)"
    $done = $false
    $tar = Join-Path $env:SystemRoot "System32\tar.exe"
    if (Test-Path $tar) { & $tar -xf $arc -C $ex 2>$null; $done = ($LASTEXITCODE -eq 0) }
    if (-not $done) {
        $z = $null
        $cmd = Get-Command 7z -ErrorAction SilentlyContinue
        if ($cmd) { $z = $cmd.Source } elseif (Test-Path "$env:ProgramFiles\7-Zip\7z.exe") { $z = "$env:ProgramFiles\7-Zip\7z.exe" }
        if ($z) { & $z x -y "-o$ex" $arc | Out-Null; $done = ($LASTEXITCODE -eq 0) }
    }
    if (-not $done) { Fail "could not unpack $arc. Install 7-Zip (winget install 7zip.7zip) and run setup again." }
    $mk = Get-ChildItem $ex -Recurse -Filter makefile.gen -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $mk) { Fail "makefile.gen not found in the unpacked SGDK ($ex)" }
    Move-Item $mk.DirectoryName $sgdk
    Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
    if (-not (Test-Sgdk $sgdk)) { Fail "SGDK unpacked to $sgdk but some files are missing ($($sgdkFiles -join ', '))" }
}
$env:GDK = (Resolve-Path $sgdk).Path
Ok "SGDK at $env:GDK"

Step 5 "Final Fantasy III (US) ROM, v1.0 or v1.1"
if ($size -eq $RomSize + 512) {
    $noHdr = "$root\out\rom_no_header.sfc"
    $bytes = [System.IO.File]::ReadAllBytes($Rom)
    $body = New-Object byte[] ($bytes.Length - 512)
    [Array]::Copy($bytes, 512, $body, 0, $body.Length)
    [System.IO.File]::WriteAllBytes($noHdr, $body)
    Write-Host "  removed the 512-byte copier header (a copy: out\rom_no_header.sfc)"
    $Rom = $noHdr
}
$ver, $crc = "$(python tools\rom_check.py $Rom)".Split(' ')
if ($LASTEXITCODE -ne 0) {
    Fail "this is not the unheadered Final Fantasy III (US) v1.0 or v1.1 (its CRC32 is $crc; expected A27F1C7A or C0FA0464). A translation, hack or Final Fantasy VI Advance will not work."
}
Ok "v$ver, CRC32 $crc"

Step 6 "The FF6 disassembly (disasm\)"
if ($needDisasm) {
    $tmp = Join-Path $env:TEMP "ff6gen_disasm"
    if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
    New-Item -ItemType Directory $tmp | Out-Null
    Write-Host "  downloading everything8215/ff6 and its romtools"
    try {
        Get-File "https://codeload.github.com/everything8215/ff6/zip/$DisasmSha" "$tmp\ff6.zip"
        Get-File "https://codeload.github.com/everything8215/romtools/zip/$ToolsSha" "$tmp\romtools.zip"
    } catch { Fail "the disassembly download failed ($($_.Exception.Message)). Check the internet connection and run setup again." }
    Write-Host "  unpacking"
    Expand-Archive "$tmp\ff6.zip" "$tmp\x" -Force
    Expand-Archive "$tmp\romtools.zip" "$tmp\t" -Force
    $d = Get-ChildItem "$tmp\x" -Directory | Select-Object -First 1
    $t = Get-ChildItem "$tmp\t" -Directory | Select-Object -First 1
    if (-not $d -or -not $t) { Fail "the disassembly zips did not unpack as expected ($tmp)" }
    $rt = Join-Path $d.FullName "tools\romtools"
    if (Test-Path $rt) { Remove-Item $rt -Recurse -Force }
    Move-Item $t.FullName $rt
    Move-Item $d.FullName "$root\disasm"
    Set-Content -Path "$root\disasm\ff6gen_rev.txt" -Value "$DisasmSha $ToolsSha"
    Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
$marker = "$root\disasm\assets\gfx\airship1.4bpp"
if (Test-Path $marker) {
    Ok "disassembly present and already ripped"
} else {
    New-Item -ItemType Directory -Force "$root\disasm\vanilla" | Out-Null
    Copy-Item -LiteralPath $Rom "$root\disasm\vanilla\" -Force
    Write-Host "  ripping the game's assets from your ROM (a minute)"
    Running "python tools\extract_assets.py (in disasm\, PYTHONPATH=tools\romtools)"
    $oldPP = $env:PYTHONPATH
    $env:PYTHONPATH = "tools\romtools"
    $rc = Invoke-Tool python @("tools\extract_assets.py") "$root\disasm"
    $env:PYTHONPATH = $oldPP
    if ($rc -ne 0) { Fail "extract_assets.py failed (exit $rc)" }
    if (-not (Test-Path $marker)) { Fail "extract_assets.py finished but disasm\assets\gfx\airship1.4bpp is missing" }
    Ok "assets ripped from your ROM"
}

Step 7 "Converting the game data (about 2 minutes)"
$t0 = Get-Date
Running ".\convert.ps1 <rom> -NoBuild"
if ($Verbose) {
    & "$root\convert.ps1" $Rom -NoBuild -Verbose
    if (-not $?) { Fail "the conversion failed; see the output above" }
} else {
    $rc = Invoke-Tool $PsExe @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "$root\convert.ps1", $Rom, "-NoBuild") $root
    if ($rc -ne 0) { Fail "the conversion failed" }
}
Ok ("converted in {0:N0} s" -f ((Get-Date) - $t0).TotalSeconds)

Step 8 "MD+ music from the FF6 Pixel Remaster (optional)"
$tab = "$root\gamerom\src\mdplus_tab.inc"
Remove-Item $tab, "$root\out\mdplus\disc.json" -ErrorAction SilentlyContinue
if (-not $gameDir) {
    Ok "skipped: the FM music plays everywhere (MD+ needs the Pixel Remaster on Steam, or -Game `"its folder`")"
} else {
    $mdOk = $true
    python -c "import UnityPy" 2>$null
    if ($LASTEXITCODE -ne 0) {
        Running "python -m pip install --user UnityPy"
        Invoke-Tool python @("-m", "pip", "install", "--user", "UnityPy") | Out-Null
        python -c "import UnityPy" 2>$null
        if ($LASTEXITCODE -ne 0) { Warn "UnityPy could not be installed"; $mdOk = $false }
    }
    if ($mdOk -and -not (Test-Path "$vgmDir\vgmstream-cli.exe")) {
        try {
            New-Item -ItemType Directory -Force $vgmDir | Out-Null
            Get-File $VgmUrl "$vgmDir\vgmstream-win64.zip"
            Expand-Archive "$vgmDir\vgmstream-win64.zip" $vgmDir -Force
            Remove-Item "$vgmDir\vgmstream-win64.zip"
        } catch { Warn "the vgmstream download failed ($($_.Exception.Message))" }
        if (-not (Test-Path "$vgmDir\vgmstream-cli.exe")) { $mdOk = $false }
    }
    if ($mdOk) {
        Write-Host "  decoding the Remaster's music (several minutes)"
        Running "tools\music\mdplus_build.py decode, disc"
        $rc = Invoke-Tool python @("$root\tools\music\mdplus_build.py", "decode", "--game", $gameDir)
        if ($rc -eq 0) { $rc = Invoke-Tool python @("$root\tools\music\mdplus_build.py", "disc", "--rom", $OutName) }
        if ($rc -ne 0) { $mdOk = $false }
    }
    if ($mdOk) { Ok "MD+ tracks made" } else {
        Remove-Item $tab, "$root\out\mdplus\disc.json" -ErrorAction SilentlyContinue
        Show-LogTail
        Warn "MD+ not built$(if ($Verbose) { ' (see above)' } else { " (log: $Log)" }); the ROM plays the FM music."
    }
}

Step 9 "Building the ROM (about 1 minute)"
Running ".\build.ps1 gamerom -Release"
if ($Verbose) {
    & "$root\build.ps1" gamerom -Release
    if (-not $?) { Fail "the build failed; see the output above" }
} else {
    $rc = Invoke-Tool $PsExe @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "$root\build.ps1", "gamerom", "-Release") $root
    if ($rc -ne 0) { Fail "the build failed" }
}
if (-not (Test-Path "$root\out\release.bin")) { Fail "the build finished but out\release.bin was not written" }
$out = "$root\$OutName.bin"
Move-Item "$root\out\release.bin" $out -Force
$len = (Get-Item $out).Length
function Get-Tracks($dir) {
    if (-not (Test-Path -LiteralPath $dir)) { return @() }
    return @(Get-ChildItem -LiteralPath $dir -File | Where-Object { $_.Name -eq "$OutName.cue" -or $_.Name -like "$OutName ??.wav" })
}
Get-Tracks $root | Remove-Item -Force
$oldMd = "$root\MD+"
if (Test-Path -LiteralPath $oldMd -PathType Container) {
    Get-Tracks $oldMd | Remove-Item -Force
    Remove-Item -LiteralPath "$oldMd\$OutName.bin" -Force -ErrorAction SilentlyContinue
    if (@(Get-ChildItem -LiteralPath $oldMd -Force).Count) { Warn "the old MD+ folder is not used any more; it was kept because it holds other files (a save?)" }
    else { Remove-Item -LiteralPath $oldMd -Force }
}
$hasMd = $gameDir -and $mdOk -and (Test-Path "$root\out\mdplus\disc\$OutName.cue")
if ($hasMd) { Get-Tracks "$root\out\mdplus\disc" | Move-Item -Destination $root }
Write-Host ""
Write-Host "Done. Your ROM: $out ($([math]::Round($len / 1MB, 2)) MB)" -ForegroundColor Green
Write-Host "Open it in Genesis Plus GX or BlastEm, or copy it to a flash cart for a real console. Do not share it."
if ($hasMd) {
    Write-Host "MD+ (CD music): $OutName.cue and its WAV tracks are beside the ROM. Keep them together (for a MegaSD, copy them all)." -ForegroundColor Green
    Write-Host "  The same ROM plays the CD music with them and the Genesis FM music without them." -ForegroundColor Green
    Write-Host "  Genesis Plus GX (RetroArch): load $OutName.bin, Core Options > System > System Add-on > MegaSD, Save Game Options, reload." -ForegroundColor Green
}
exit 0
