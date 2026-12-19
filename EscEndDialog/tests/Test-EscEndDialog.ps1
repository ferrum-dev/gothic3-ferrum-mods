<#
.SYNOPSIS
  Static (offline) tests for Script_EscEndDialog.dll. Reads files only, changes nothing.

.DESCRIPTION
  1. Game.dll compatibility: the same address search the mod runs (EscEndDialog_LocateTest.exe --print),
     cross-checked here: RTTI class names, vtable slots, code bytes, ExecuteDialogInfo export.
  2. GFC.dll exports the mod calls.
  3. Mod installation: file present, 32-bit, exports ScriptInit, version (VERSIONINFO), no leftover diagnostic DLL,
     Ini\EscEndDialog.ini values, Union+ state (US.ini / Mods folder).
  4. Possible conflicts: other Script_*.dll / *.asi / proxy DLLs that
     - contain the same Game.dll RVAs as immediate constants,
     - import or name the same functions (ExecuteDialogInfo, CFFGFCListCtrl selection, dialog HUD classes).
  5. Optional (-ReleaseDir): structure of a built release (Union+ package, Manual, Source, documents, checksums).
  Exit code = number of FAILs.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Test-EscEndDialog.ps1 -GameDir "C:\Games\Gothic 3"
  powershell -ExecutionPolicy Bypass -File Test-EscEndDialog.ps1 -ReleaseDir ..\release\EscEndDialog-1.0.0
#>
param(
    [string]$GameDir = (Resolve-Path "$PSScriptRoot\..\..\..").Path,
    [string]$ReleaseDir = '',
    [string]$LocateExe = ''
)

$ErrorActionPreference = 'Stop'
$script:Fails = 0
$script:Warns = 0

function Pass($m) { Write-Host "[PASS] $m" -ForegroundColor Green }
function Fail($m) { Write-Host "[FAIL] $m" -ForegroundColor Red; $script:Fails++ }
function Warn($m) { Write-Host "[WARN] $m" -ForegroundColor Yellow; $script:Warns++ }
function Info($m) { Write-Host "       $m" }

# ---------- minimal PE reader ----------
function Read-PE([string]$Path) {
    $b = [IO.File]::ReadAllBytes($Path)
    $pe = [BitConverter]::ToInt32($b, 0x3C)
    $machine = [BitConverter]::ToUInt16($b, $pe + 4)
    $nSec = [BitConverter]::ToUInt16($b, $pe + 6)
    $optSize = [BitConverter]::ToUInt16($b, $pe + 20)
    $opt = $pe + 24
    $imageBase = [BitConverter]::ToUInt32($b, $opt + 28)
    $exportRva = [BitConverter]::ToUInt32($b, $opt + 96)
    $importRva = [BitConverter]::ToUInt32($b, $opt + 104)
    $secs = @()
    for ($i = 0; $i -lt $nSec; $i++) {
        $s = $opt + $optSize + 40 * $i
        $secs += [pscustomobject]@{
            Name  = [Text.Encoding]::ASCII.GetString($b, $s, 8).TrimEnd([char]0)
            VA    = [BitConverter]::ToUInt32($b, $s + 12)
            VSize = [BitConverter]::ToUInt32($b, $s + 8)
            Raw   = [BitConverter]::ToUInt32($b, $s + 20)
            RSize = [BitConverter]::ToUInt32($b, $s + 16)
        }
    }
    [pscustomobject]@{ Bytes = $b; Machine = $machine; ImageBase = $imageBase; Sections = $secs
                       ExportRva = $exportRva; ImportRva = $importRva }
}
function RvaToOff($pe, [uint32]$rva) {
    foreach ($s in $pe.Sections) {
        if ($rva -ge $s.VA -and $rva -lt $s.VA + [Math]::Max($s.VSize, $s.RSize)) { return [int]($rva - $s.VA + $s.Raw) }
    }
    return -1
}
function U32($pe, [uint32]$rva) { [BitConverter]::ToUInt32($pe.Bytes, (RvaToOff $pe $rva)) }
function CStr($pe, [uint32]$rva) {
    $o = RvaToOff $pe $rva; $sb = New-Object Text.StringBuilder
    while ($pe.Bytes[$o] -ne 0 -and $sb.Length -lt 256) { [void]$sb.Append([char]$pe.Bytes[$o]); $o++ }
    $sb.ToString()
}
function Get-Exports($pe) {
    if (-not $pe.ExportRva) { return @() }
    $n = U32 $pe ($pe.ExportRva + 24); $names = U32 $pe ($pe.ExportRva + 32)
    $out = New-Object System.Collections.Generic.List[string]
    for ($i = 0; $i -lt $n; $i++) { $out.Add((CStr $pe (U32 $pe ($names + 4 * $i)))) }
    $out
}
function Get-Imports($pe) {
    $out = New-Object System.Collections.Generic.List[string]
    if (-not $pe.ImportRva) { return $out }
    $d = $pe.ImportRva
    while ($true) {
        $oft = U32 $pe $d; $nameRva = U32 $pe ($d + 12); $ft = U32 $pe ($d + 16)
        if ($nameRva -eq 0) { break }
        $dll = CStr $pe $nameRva
        $t = if ($oft) { $oft } else { $ft }
        while ($true) {
            $e = U32 $pe $t
            if ($e -eq 0) { break }
            if (($e -band 0x80000000) -eq 0) { $out.Add("$dll!" + (CStr $pe ($e + 2))) }
            $t += 4
        }
        $d += 20
    }
    $out
}
function Get-RttiName($pe, [uint32]$vtblRva) {
    $col = U32 $pe ($vtblRva - 4)
    $td = U32 $pe ($col - $pe.ImageBase + 12)
    CStr $pe ($td - $pe.ImageBase + 8)
}
function Test-Bytes($pe, [uint32]$rva, [byte[]]$expected) {
    $o = RvaToOff $pe $rva
    for ($i = 0; $i -lt $expected.Length; $i++) { if ($pe.Bytes[$o + $i] -ne $expected[$i]) { return $false } }
    $true
}
$Latin1 = [Text.Encoding]::GetEncoding(28591)
function Find-Dword([string]$text, [uint32]$v) {
    # $text = file bytes as Latin-1 string (1 char per byte), fast IndexOf instead of a byte loop
    $needle = $Latin1.GetString([BitConverter]::GetBytes($v)); $hits = 0; $i = 0
    while (($i = $text.IndexOf($needle, $i, [StringComparison]::Ordinal)) -ge 0) { $hits++; $i++ }
    $hits
}

# ---------- addresses: found by the same search the mod uses (EscEndDialogLocate.h) ----------
# Since 1.1.0 the mod has no fixed addresses. EscEndDialog_LocateTest.exe --print runs that search on the
# Game.dll file; without the built exe the CP 1.75.14 addresses (version 1.0.0) are used.
$KnownCp17514 = @{ VtblView = 0x2D0474; VtblList = 0x2D5E14; SlotSelectExit = 0x10C; SelectExit = 0x808B0
                   FindExit = 0x9EE40; ListOffset = 0x10; SlotActivate = 0x108; Activate = 0x9EE20
                   ExecuteDialogInfo = 0x1CCE40 }
# Exit hotkey (1.2.0): engine key names (eCKeyboard::GetKeyByName, the list other mods document in their ini)
# plus the mod's own ESC / mouse names. Must match package\EscEndDialog.ini and the Union+ tab.
$ExitHotkeyNames = @('ESC', 'ESCAPE', 'MOUSE MIDDLE', 'MOUSE WHEEL', 'MOUSE 3', 'MOUSE 4', 'MOUSE X1') +
    @('0'..'9' | ForEach-Object { "$_" }) + @([char[]]([char]'A'..[char]'Z') | ForEach-Object { "$_" }) +
    @('APOSTROPHE', 'BACKSLASH', 'BACKSPACE', 'CAPS LOCK', 'COMMA', 'CURSOR DOWN', 'CURSOR LEFT', 'CURSOR RIGHT',
      'CURSOR UP', 'DELETE', 'END', 'EQUALS', 'GRAVE', 'HOME', 'INSERT', 'LEFT ALT', 'LEFT BRACKET', 'LEFT CTRL',
      'LEFT OS KEY', 'LEFT SHIFT', 'MINUS', 'MINUS2', 'NUM 0', 'NUM 1', 'NUM 2', 'NUM 3', 'NUM 4', 'NUM 5', 'NUM 6',
      'NUM 7', 'NUM 8', 'NUM 9', 'NUM DEL', 'NUM DIV', 'NUM ENTER', 'NUM MUL', 'NUM SUB', 'NUMLOCK', 'PAGE DOWN',
      'PAGE UP', 'PAUSE', 'PERIOD', 'PIPE', 'RETURN', 'RIGHT ALT', 'RIGHT BRACKET', 'RIGHT CTRL', 'RIGHT OS KEY',
      'RIGHT SHIFT', 'SCROLL', 'SEMICOLON', 'SPACE', 'TAB') + @(1..15 | ForEach-Object { "F$_" })
# hotkeys of other script mods (Ini\*.ini lines like ItemMapHotkey=U / HotKey=F), to warn about a shared key
$OtherModHotkeys = @()
foreach ($f in Get-ChildItem (Join-Path $GameDir 'Ini') -Filter '*.ini' -ErrorAction SilentlyContinue) {
    if ($f.Name -like 'EscEndDialog*' -or $f.Name -like 'ge3*' -or $f.Name -eq 'controls.ini') { continue }
    foreach ($line in (Get-Content $f.FullName -ErrorAction SilentlyContinue)) {
        if ($line -match '^\s*([A-Za-z]*Hot[Kk]ey[A-Za-z]*)\s*=\s*([^;]+)') {
            $OtherModHotkeys += [pscustomobject]@{ Key = ($Matches[2] -replace '\s+', ' ').Trim().ToUpper(); Mod = "$($f.Name) $($Matches[1])" }
        }
    }
}
if (-not $LocateExe) { $LocateExe = Join-Path $PSScriptRoot '..\mod\build\tests\Release\EscEndDialog_LocateTest.exe' }

Write-Host "== Script_EscEndDialog static tests ==  GameDir: $GameDir"

# ---------- 1. Game.dll compatibility ----------
Write-Host "`n-- 1. Game.dll compatibility"
$gamePath = Join-Path $GameDir 'Game.dll'
$game = Read-PE $gamePath
Info ("Game.dll: {0} bytes, {1:yyyy-MM-dd}, version {2}, SHA-256 {3}" -f $game.Bytes.Length,
      (Get-Item $gamePath).LastWriteTime, (Get-Item $gamePath).VersionInfo.FileVersion, (Get-FileHash $gamePath).Hash)
$loc = $null; $knownLayout = $false
if (Test-Path $LocateExe) {
    $out = & $LocateExe $gamePath --print
    if ($LASTEXITCODE -eq 0) {
        $loc = @{}
        foreach ($line in $out) { if ($line -match '^(\w+)=0x([0-9A-F]+)$') { $loc[$matches[1]] = [Convert]::ToUInt32($matches[2], 16) }
                                  elseif ($line -match '^Known=(\d)$') { $knownLayout = $matches[1] -eq '1' } }
        Pass "search found everything the mod needs (same search as in the game)"
        if ($knownLayout) { Info "layout = Game.dll CP 1.75.14 (15.01.2022), the version the mod was tested with" }
        else { Warn "layout differs from CP 1.75.14: the mod will use the found addresses; check ESC in the game and EscEndDialog.log" }
    } else {
        Fail ("search failed, the mod will disable itself: {0}" -f (($out | Where-Object { $_ -like 'Error=*' }) -replace '^Error=', ''))
    }
} else {
    Warn "EscEndDialog_LocateTest.exe not built ($LocateExe): checking the CP 1.75.14 addresses only"
    $loc = $KnownCp17514
}
if ($loc) {
    # independent cross-check with this script's own PE reader
    $n1 = Get-RttiName $game $loc.VtblView
    if ($n1 -eq '.?AVgCHUDViewDialog2@@') { Pass ("RTTI at vtable 0x{0:X} = gCHUDViewDialog2" -f $loc.VtblView) } else { Fail ("RTTI at 0x{0:X} is '{1}'" -f $loc.VtblView, $n1) }
    $n2 = Get-RttiName $game $loc.VtblList
    if ($n2 -eq '.?AVgCHUDListCtrlDialog@@') { Pass ("RTTI at vtable 0x{0:X} = gCHUDListCtrlDialog" -f $loc.VtblList) } else { Fail ("RTTI at 0x{0:X} is '{1}'" -f $loc.VtblList, $n2) }
    $slot = U32 $game ($loc.VtblView + $loc.SlotSelectExit)
    if ($slot -eq $game.ImageBase + $loc.SelectExit) { Pass ("vtable slot +0x{0:X} -> Game+0x{1:X} (ESC handler)" -f $loc.SlotSelectExit, $loc.SelectExit) } else { Fail ("vtable slot +0x{0:X} -> {1:X8}" -f $loc.SlotSelectExit, $slot) }
    $slot2 = U32 $game ($loc.VtblList + $loc.SlotActivate)
    if ($slot2 -eq $game.ImageBase + $loc.Activate) { Pass ("list vtable slot +0x{0:X} -> Game+0x{1:X} (click path)" -f $loc.SlotActivate, $loc.Activate) } else { Fail ("list vtable slot +0x{0:X} -> {1:X8}" -f $loc.SlotActivate, $slot2) }
    if (Test-Bytes $game $loc.SelectExit @(0x57, 0x8D, 0x79, $loc.ListOffset, 0xE8)) { Pass ("code bytes Game+0x{0:X} (ESC handler)" -f $loc.SelectExit) } else { Fail ("code bytes Game+0x{0:X} differ" -f $loc.SelectExit) }
    if (Test-Bytes $game $loc.Activate @(0x8B, 0x44, 0x24, 0x04, 0x85, 0xC0, 0x74)) { Pass ("code bytes Game+0x{0:X} (click path)" -f $loc.Activate) } else { Fail ("code bytes Game+0x{0:X} differ" -f $loc.Activate) }
    $gameExports = Get-Exports $game
    if ($gameExports -contains '?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z') { Pass "Game.dll exports gCInfoManager_PS::ExecuteDialogInfo" } else { Fail "Game.dll does not export ExecuteDialogInfo" }
}
if (-not $loc) { $loc = $KnownCp17514 }   # section 4 still looks for the CP 1.75.14 constants
$RVA_VTBL_ViewDialog2 = $loc.VtblView
$SLOT_SelectExit = $loc.SlotSelectExit
$RVA_SelectExit = $loc.SelectExit
$RVA_FindExit = $loc.FindExit
$RVA_Activate = $loc.Activate

# ---------- 2. GFC.dll ----------
Write-Host "`n-- 2. GFC.dll exports"
$gfcExports = Get-Exports (Read-PE (Join-Path $GameDir 'GFC.dll'))
foreach ($e in '?GetSelectionMark@CFFGFCListCtrl@@QBEHXZ', '?GetItemData@CFFGFCListCtrl@@QBEPAXH@Z') {
    if ($gfcExports -contains $e) { Pass "GFC.dll exports $e" } else { Fail "GFC.dll is missing $e" }
}

# ---------- 3. Mod installation ----------
Write-Host "`n-- 3. Mod installation"
$scripts = Join-Path $GameDir 'scripts'
$modPath = Join-Path $scripts 'Script_EscEndDialog.dll'
if (Test-Path $modPath) {
    $mod = Read-PE $modPath
    if ($mod.Machine -eq 0x14C) { Pass "Script_EscEndDialog.dll is x86" } else { Fail "Script_EscEndDialog.dll is not x86" }
    if ((Get-Exports $mod) -contains '_ScriptInit@0') { Pass "exports _ScriptInit@0" } else { Fail "ScriptInit export missing" }
    Info ("SHA-256 {0}" -f (Get-FileHash $modPath).Hash)
    $fileVer = (Get-Item $modPath).VersionInfo.FileVersion
    $verH = Join-Path $PSScriptRoot '..\mod\Version.h'
    if (-not $fileVer) { Warn "Script_EscEndDialog.dll has no VERSIONINFO (internal v1-v3 build?)" }
    elseif ((Test-Path $verH) -and ((Get-Content $verH -Raw) -match 'EED_VERSION_STRING "([0-9.]+)"')) {
        if ($fileVer -eq $Matches[1]) { Pass "installed DLL version $fileVer = Version.h" }
        else { Warn "installed DLL version $fileVer, sources are $($Matches[1]) (old build installed?)" }
    } else { Pass "installed DLL version $fileVer" }
} else { Fail "scripts\Script_EscEndDialog.dll not found" }
$dupes = Get-ChildItem $scripts -Filter '*EscEnd*' | Where-Object { $_.Name -ne 'Script_EscEndDialog.dll' }
if ($dupes) { Fail ("leftover files in scripts: " + ($dupes.Name -join ', ')) } else { Pass "no leftover diagnostic/duplicate EscEnd DLLs in scripts" }
$stray = Get-ChildItem $GameDir -Filter 'EscEndDialog*.ini' -ErrorAction SilentlyContinue
if ($stray) { Warn ("ini in the game root is not read (expected Ini\EscEndDialog.ini): " + ($stray.Name -join ', ')) }

# settings file (optional): every known key must be a boolean the mod understands
$iniPath = Join-Path $GameDir 'Ini\EscEndDialog.ini'
if (Test-Path $iniPath) {
    $section = ''; $seen = @{}; $bad = @()
    foreach ($line in Get-Content $iniPath) {
        $l = $line.Trim()
        if ($l -match '^\[(.+)\]$') { $section = $Matches[1]; continue }
        if ($l -eq '' -or $l.StartsWith(';')) { continue }
        if ($section -eq 'Main' -and $l -match '^([^=]+)=(.*)$') {
            $k = $Matches[1].Trim(); $v = $Matches[2].Trim(); $seen[$k] = $v
            if ($k -eq 'ExitHotkey') {
                $name = (($v -split ';')[0] -replace '\s+', ' ').Trim().ToUpper()
                if ($name -in 'MOUSE LEFT', 'MOUSE RIGHT') { $bad += "ExitHotkey=$name is refused by the mod (select / skip lines)" }
                elseif ($name -and $name -notin $ExitHotkeyNames) { $bad += "ExitHotkey='$v' is not an engine key name (the mod falls back to ESC)" }
                elseif ($name -and $name -notin 'ESC', 'ESCAPE') {
                    $clash = $OtherModHotkeys | Where-Object { $_.Key -eq $name }
                    if ($clash) { $bad += ("ExitHotkey=$name is also used by " + (($clash | ForEach-Object { $_.Mod }) -join ', ')) }
                }
            }
            elseif ('Enabled', 'EscInSubmenu', 'SelfCheck' -notcontains $k) { $bad += "unknown key $k" }
            elseif ('true', 'false', '1', '0', 'yes', 'no', 'on', 'off' -notcontains $v.ToLower()) { $bad += "$k='$v' is not true/false (default used)" }
        }
    }
    if ($bad) { Warn ("Ini\EscEndDialog.ini: " + ($bad -join '; ')) }
    else { Pass ("Ini\EscEndDialog.ini [Main]: " + (($seen.Keys | Sort-Object | ForEach-Object { "$_=$($seen[$_])" }) -join ' ')) }
    if ($seen['Enabled'] -and 'false', '0', 'no', 'off' -contains $seen['Enabled'].ToLower()) { Info "Enabled=false: the mod is installed but patches nothing" }
} else { Info "Ini\EscEndDialog.ini not found: the mod uses the defaults (Enabled, EscInSubmenu, SelfCheck = true)" }

# Union+ (UnionStarter): installed through it, or by hand?
$usIni = Join-Path $GameDir 'US.ini'
# US.ini lists the mod by its Mod.ini Name ([InstalledModsNames] EscEndDialog=1) and every installed file.
$inUs = (Test-Path $usIni) -and ((Get-Content $usIni -Raw) -match '(?im)^\s*(EscEndDialog|scripts\\Script_EscEndDialog\.dll)\s*=\s*1')
$upMods = Get-ChildItem $GameDir -Directory -Filter 'Union+*' -ErrorAction SilentlyContinue |
          ForEach-Object { Join-Path $_.FullName 'Mods\Script_EscEndDialog' } | Where-Object { Test-Path $_ }
if ($inUs) { Info "US.ini: EscEndDialog registered (installed by UnionStarter)" } else { Info "not registered in US.ini (manual install)" }
foreach ($m in $upMods) {
    $pkgDll = Join-Path $m 'ScriptFiles\scripts\Script_EscEndDialog.dll'
    if ((Test-Path $pkgDll) -and (Test-Path $modPath)) {
        if ((Get-FileHash $pkgDll).Hash -eq (Get-FileHash $modPath).Hash) { Pass "Union+ package $m has the same DLL as scripts\" }
        else { Warn "Union+ package $m has a different DLL than scripts\ (reinstall the mods in UnionStarter)" }
    }
}

# ---------- 4. Conflicts with other mods ----------
Write-Host "`n-- 4. Other mods touching the same code"
$candidates = @()
$candidates += Get-ChildItem $scripts -Filter '*.dll' | Where-Object { $_.Name -notlike '*EscEndDialog*' }
$candidates += Get-ChildItem $GameDir -Filter '*.asi' -ErrorAction SilentlyContinue
# proxy/loader DLLs in the game root that are not part of the engine
$engine = 'Engine.dll', 'Game.dll', 'GFC.dll', 'GUI.dll', 'Script.dll', 'SharedBase.dll', 'Importer.dll', 'FileSystem.dll', 'd3d9.dll'
$candidates += Get-ChildItem $GameDir -Filter '*.dll' | Where-Object { $engine -notcontains $_.Name }

$rvaNeedles = @{ ('Game+0x{0:X} (ESC handler)' -f $RVA_SelectExit) = $RVA_SelectExit
                 ('Game+0x{0:X} (find exit entry)' -f $RVA_FindExit) = $RVA_FindExit
                 ('Game+0x{0:X} (click path)' -f $RVA_Activate) = $RVA_Activate
                 ('Game+0x{0:X} (patched vtable slot)' -f ($RVA_VTBL_ViewDialog2 + $SLOT_SelectExit)) = ($RVA_VTBL_ViewDialog2 + $SLOT_SelectExit) }
$nameNeedles = 'ExecuteDialogInfo', 'SetSelectionMark@CFFGFCListCtrl', 'GetSelectionMark@CFFGFCListCtrl',
               'gCHUDListCtrlDialog', 'gCHUDViewDialog2', 'gCHUDPageDialog2', 'gCDialogManagerCtrl'
# Mods checked by hand: they reference the same functions, but do not touch the ESC handler or the vtable slot.
$known = @{
    'Script_QuickSleep.dll' = 'same author: calls ExecuteDialogInfo for bed menus only (hooks gCInfoManager_PS, not the dialog HUD)'
    'Script_DialogHotkeys.dll' = 'same author: keys 1-9 call ExecuteDialogInfo like a mouse click (hooks gCInfoManager_PS, not the dialog HUD or its ESC handler)'
}
$conflicts = 0
foreach ($f in $candidates) {
    if ($f.VersionInfo.CompanyName -like 'Microsoft*') { Info "$($f.Name): Microsoft runtime library, skipped"; continue }
    try { $pe = Read-PE $f.FullName } catch { Warn "$($f.Name): cannot parse"; continue }
    $hits = @()
    $txt = $Latin1.GetString($pe.Bytes)
    foreach ($k in $rvaNeedles.Keys) {
        $c = Find-Dword $txt ([uint32]$rvaNeedles[$k])
        if ($c -gt 0) { $hits += "constant $k x$c" }
    }
    $imports = Get-Imports $pe
    foreach ($n in $nameNeedles) {
        $imp = $imports | Where-Object { $_ -like "*$n*" }
        if ($imp) { $hits += "imports $($imp -join ', ')" ; continue }
        if ($txt.Contains($n)) { $hits += "string '$n'" }
    }
    $rvaHit = $hits | Where-Object { $_ -like 'constant*' }
    if ($hits -and $known.ContainsKey($f.Name) -and -not $rvaHit) { Info "$($f.Name): $($hits -join '; ') - known: $($known[$f.Name])"; continue }
    if ($hits) { Warn "$($f.Name): $($hits -join '; ')"; $conflicts++ }
}
if ($conflicts -eq 0) { Pass "no other mod references the code this mod uses ($($candidates.Count) files checked)" }
else { Info "WARN = the file references the same code; verify in game (runtime self-check in EscEndDialog.log)." }

# ---------- 5. Release package (optional) ----------
if ($ReleaseDir) {
    Write-Host "`n-- 5. Release package: $ReleaseDir"
    $r = (Resolve-Path $ReleaseDir).Path
    $up = Join-Path $r 'Union+\Mods\Script_EscEndDialog'
    $need = 'README.md', 'README_RU.md', 'DEVELOPMENT.md', 'DEVELOPMENT_RU.md', 'CHANGELOG.md', 'LICENSE',
            'THIRD-PARTY-NOTICES.txt', 'SHA256SUMS.txt', 'Manual\scripts\Script_EscEndDialog.dll', 'Manual\Ini\EscEndDialog.ini',
            'Union+\Scripts\EscEndDialog.ini', 'Union+\Mods\Script_EscEndDialog\Mod.ini',
            'Union+\Mods\Script_EscEndDialog\ScriptFiles\scripts\Script_EscEndDialog.dll',
            'Union+\Mods\Script_EscEndDialog\ScriptFiles\Ini\EscEndDialog.ini',
            'Union+\Mods\Script_EscEndDialog\Readme\Readme.rtf', 'Union+\Mods\Script_EscEndDialog\ModInfo\ModInfoRU.rtf',
            'Union+\Mods\Script_EscEndDialog\ModInfo\ModInfoEN.rtf', 'Source\mod\Script_EscEndDialog.cpp', 'Source\mod\CMakeLists.txt'
    $need += 'RU', 'EN', 'DE', 'UK', 'PL' | ForEach-Object { "Union+\Mods\Script_EscEndDialog\Readme\Readme$_.rtf" }
    $missing = $need | Where-Object { -not (Test-Path (Join-Path $r $_)) }
    if ($missing) { Fail ("missing in release: " + ($missing -join ', ')) } else { Pass "release has all $($need.Count) required files" }

    $modIni = Get-Content (Join-Path $up 'Mod.ini') -Raw
    if ($modIni -match '(?m)^Name=EscEndDialog\s*$' -and $modIni -match '(?m)^Category=\S' -and $modIni -match '(?m)^SafeInstallationRemoving=1\s*$') {
        Pass "Mod.ini: Name=EscEndDialog, Category, SafeInstallationRemoving=1" } else { Fail "Mod.ini fields wrong" }
    $tabBytes = [IO.File]::ReadAllBytes((Join-Path $r 'Union+\Scripts\EscEndDialog.ini'))
    if ($tabBytes[0] -eq 0xFF -and $tabBytes[1] -eq 0xFE) { Pass "settings tab is UTF-16 LE with BOM" } else { Fail "settings tab is not UTF-16 LE with BOM" }
    $tab = [Text.Encoding]::Unicode.GetString($tabBytes)
    $tabKeys = [regex]::Matches($tab, '(?m)^\[(\w+)\]') | ForEach-Object { $_.Groups[1].Value } | Where-Object { $_ -ne 'Main' }
    $iniKeys = [regex]::Matches((Get-Content (Join-Path $up 'ScriptFiles\Ini\EscEndDialog.ini') -Raw), '(?m)^(\w+)=') | ForEach-Object { $_.Groups[1].Value }
    if (-not (Compare-Object @($tabKeys) @($iniKeys))) { Pass "settings tab keys = ini keys ($($iniKeys -join ', '))" }
    else { Fail "settings tab keys ($($tabKeys -join ',')) differ from ini keys ($($iniKeys -join ','))" }
    if ($tab.Contains('{{')) { Fail "settings tab has unexpanded {{...}}" }

    $rtfBad = Get-ChildItem $up -Recurse -Filter '*.rtf' | Where-Object {
        $b = [IO.File]::ReadAllBytes($_.FullName); ($b | Where-Object { $_ -gt 127 }).Count -gt 0 -or
        -not [Text.Encoding]::ASCII.GetString($b).StartsWith('{\rtf1') }
    if ($rtfBad) { Fail ("RTF not pure ASCII / not RTF: " + ($rtfBad.Name -join ', ')) } else { Pass "all RTF files are pure ASCII RTF (non-ASCII as \uN?)" }

    $h1 = (Get-FileHash (Join-Path $up 'ScriptFiles\scripts\Script_EscEndDialog.dll')).Hash
    $h2 = (Get-FileHash (Join-Path $r 'Manual\scripts\Script_EscEndDialog.dll')).Hash
    if ($h1 -eq $h2) { Pass "Union+ and Manual DLLs are identical" } else { Fail "Union+ and Manual DLLs differ" }

    $sumFail = 0; $sumCount = 0
    foreach ($line in Get-Content (Join-Path $r 'SHA256SUMS.txt')) {
        if ($line -notmatch '^([0-9a-f]{64})  (.+)$') { continue }
        $sumCount++
        $p = Join-Path $r ($Matches[2].Replace('/', '\'))
        if (-not (Test-Path $p) -or (Get-FileHash $p).Hash.ToLower() -ne $Matches[1]) { $sumFail++ }
    }
    if ($sumFail -eq 0 -and $sumCount -gt 0) { Pass "SHA256SUMS.txt: $sumCount files verified" } else { Fail "SHA256SUMS.txt: $sumFail of $sumCount files wrong" }
    $tpl = Get-ChildItem $r -Recurse -File -Include '*.md', '*.txt', '*.rtf' | Where-Object { $_.FullName -notlike '*\Source\*' } |
           Where-Object { (Get-Content $_.FullName -Raw).Contains('{{') }
    if ($tpl) { Fail ("unexpanded {{...}} in: " + ($tpl.Name -join ', ')) } else { Pass "no unexpanded {{...}} placeholders outside Source" }
    $authorless = Get-ChildItem $r -Recurse -File -Include '*.md', '*.rtf' | Where-Object { $_.FullName -notlike '*\Source\*' } |
                  Where-Object { (Get-Content $_.FullName -Raw).Contains('YOUR_NAME') }
    if ($authorless) { Warn "author not set (YOUR_NAME) - rebuild with -Author before publishing" }
}

Write-Host "`n== Result: $script:Fails FAIL, $script:Warns WARN =="
exit $script:Fails
