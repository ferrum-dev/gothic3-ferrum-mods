<#
.SYNOPSIS
  Static (offline) tests for Script_QuickSleep.dll. Reads files only, changes nothing.

.DESCRIPTION
  1. Game.dll: every export the mod hooks or calls exists; hooked functions are not patched on disk.
  2. Game data: the bed entries (G3_Object_Interact_Bed_01..06) come only from Data\Infos.pak, no mod archive
     overrides them; a sleep-limit mod (TRLimitedSleep) is not installed.
  3. Mod installation: file present, 32-bit, exports ScriptInit, no leftover diagnostic DLL.
  4. Possible conflicts: other Script_*.dll / *.asi / proxy DLLs that import or name the same functions
     (StartInfoManager, ShowDialogManager, OnProcess of gCInfoManager_PS, ExecuteDialogInfo) or the bed objects.
  Exit code = number of FAILs.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Test-QuickSleep.ps1 -GameDir "C:\Games\Gothic 3"
#>
param(
    [string]$GameDir = (Resolve-Path "$PSScriptRoot\..\..\..").Path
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
$Latin1 = [Text.Encoding]::GetEncoding(28591)
function Export-Rva($pe, [string]$name) {
    # RVA of a named export (0 if missing)
    $e = $pe.ExportRva
    $n = U32 $pe ($e + 24); $funcs = U32 $pe ($e + 28); $names = U32 $pe ($e + 32); $ords = U32 $pe ($e + 36)
    for ($i = 0; $i -lt $n; $i++) {
        if ((CStr $pe (U32 $pe ($names + 4 * $i))) -eq $name) {
            $ord = [BitConverter]::ToUInt16($pe.Bytes, (RvaToOff $pe ($ords + 2 * $i)))
            return (U32 $pe ($funcs + 4 * $ord))
        }
    }
    0
}

# ---------- what the mod uses (must match Script_QuickSleep.cpp) ----------
$Hooked = [ordered]@{
    'StartInfoManager'  = '?StartInfoManager@gCInfoManager_PS@@QAE_NAAVeCEntity@@0@Z'
    'ShowDialogManager' = '?ShowDialogManager@gCInfoManager_PS@@IAEXXZ'
    'OnProcess'         = '?OnProcess@gCInfoManager_PS@@UAEXXZ'
}
# RVAs in the Game.dll the mod was tested with (CP 1.75.14, 15.01.2022)
$TestedRva = @{ 'StartInfoManager' = 0x1CD830; 'ShowDialogManager' = 0x1CD960; 'OnProcess' = 0x1CFEA0 }
$Called = @(
    '?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z',
    '?GetAvailableInfo@gCInfoManager_PS@@QAEPAVgCInfo_PS@@H@Z',
    '?GetAvailableInfoCount@gCInfoManager_PS@@QAEHXZ',
    '?GetDialogPartner2@gCInfoManager_PS@@QBEPAVgCEntity@@XZ',
    '?IsWaitingForScript@gCInfoManager_PS@@QAE_NXZ',
    '?GetCommand@gCInfoScript_PS@@QAEPAVgCInfoScriptLine_PS@@H@Z',
    '?GetCommandCount@gCInfoScript_PS@@QBEHXZ'
)

Write-Host "== Script_QuickSleep static tests ==  GameDir: $GameDir"

# ---------- 1. Game.dll ----------
Write-Host "`n-- 1. Game.dll exports"
$gamePath = Join-Path $GameDir 'Game.dll'
$game = Read-PE $gamePath
Info ("Game.dll: {0} bytes, {1:yyyy-MM-dd}, SHA-256 {2}" -f $game.Bytes.Length, (Get-Item $gamePath).LastWriteTime,
      (Get-FileHash $gamePath).Hash)
$gameExports = Get-Exports $game
foreach ($k in $Hooked.Keys) {
    $rva = Export-Rva $game $Hooked[$k]
    if (-not $rva) { Fail "Game.dll is missing $k"; continue }
    $b = $game.Bytes[(RvaToOff $game $rva)]
    if ($b -eq 0xE9 -or $b -eq 0xE8 -or $b -eq 0xCC) {
        Fail ("{0} (Game+0x{1:X}) starts with 0x{2:X2}: Game.dll is patched on disk" -f $k, $rva, $b)
    } else { Pass ("hook target {0} = Game+0x{1:X}, unpatched on disk (first byte 0x{2:X2})" -f $k, $rva, $b) }
    if ($rva -ne $TestedRva[$k]) { Warn ("{0}: RVA differs from the tested Game.dll (0x{1:X}) - different build, re-test in game" -f $k, $TestedRva[$k]) }
}
foreach ($e in $Called) {
    if ($gameExports -contains $e) { Pass "Game.dll exports $e" } else { Fail "Game.dll is missing $e" }
}

# ---------- 2. Game data ----------
Write-Host "`n-- 2. Game data (bed dialog entries)"
$data = Join-Path $GameDir 'Data'
$beds = 1..6 | ForEach-Object { 'G3_Object_Interact_Bed_0' + $_ }
$pak = $Latin1.GetString([IO.File]::ReadAllBytes((Join-Path $data 'Infos.pak')))
$missing = $beds | Where-Object { -not $pak.Contains($_) }
if ($missing) { Warn ("Infos.pak has no entries for: " + ($missing -join ', ')) }
else { Pass "Infos.pak defines entries for G3_Object_Interact_Bed_01..06" }
$overrides = @()
foreach ($f in Get-ChildItem $data -Filter 'Infos.*' | Where-Object { $_.Name -ne 'Infos.pak' }) {
    $txt = $Latin1.GetString([IO.File]::ReadAllBytes($f.FullName))
    $hit = $beds | Where-Object { $txt.Contains($_) }
    if ($hit) { $overrides += "$($f.Name): $($hit -join ', ')" }
}
if ($overrides) { Warn ("mod archives change bed entries (check that bed in game): " + ($overrides -join '; ')) }
else { Pass "no mod archive (Infos.m*/cpt/mod/nod/...) overrides the bed entries" }
$usIni = Join-Path $GameDir 'US.ini'
if (Test-Path $usIni) {
    $us = Get-Content $usIni -Raw
    if ($us -match '(?im)^\s*TRLimitedSleep\s*=\s*1') {
        Warn "TRLimitedSleep (S_LimitedSleep) installed: the game may refuse sleep; QuickSleep then only chooses the entry"
    } else { Pass "TRLimitedSleep (sleep limit mod) is not installed" }
} else { Info "US.ini not found, sleep-limit mod not checked" }

# ---------- 3. Mod installation ----------
Write-Host "`n-- 3. Mod installation"
$scripts = Join-Path $GameDir 'scripts'
$modPath = Join-Path $scripts 'Script_QuickSleep.dll'
if (Test-Path $modPath) {
    $mod = Read-PE $modPath
    if ($mod.Machine -eq 0x14C) { Pass "Script_QuickSleep.dll is x86" } else { Fail "Script_QuickSleep.dll is not x86" }
    if ((Get-Exports $mod) -contains '_ScriptInit@0') { Pass "exports _ScriptInit@0" } else { Fail "ScriptInit export missing" }
    Info ("SHA-256 {0}" -f (Get-FileHash $modPath).Hash)
} else { Fail "scripts\Script_QuickSleep.dll not found" }
$dupes = Get-ChildItem $scripts -Filter '*QuickSleep*' | Where-Object { $_.Name -ne 'Script_QuickSleep.dll' }
if ($dupes) { Fail ("leftover files in scripts: " + ($dupes.Name -join ', ')) }
else { Pass "no leftover diagnostic/duplicate QuickSleep DLLs in scripts" }

# ---------- 3b. In-game scripts menu (F10, optional) ----------
Write-Host "`n-- 3b. Scripts menu (Script_ScriptsMenu.dll, F10)"
$menuPath = Join-Path $scripts 'Script_ScriptsMenu.dll'
if (Test-Path $modPath) {
    $modTxt = $Latin1.GetString($mod.Bytes)
    if ($modTxt.Contains('RegisterScriptMenu') -and $modTxt.Contains('Script_ScriptsMenu.dll')) {
        Pass "Script_QuickSleep.dll registers a page in the scripts menu (1.2.0 or newer)"
    } else { Info "Script_QuickSleep.dll has no scripts menu page (older than 1.2.0)" }
}
if (Test-Path $menuPath) {
    $menu = Read-PE $menuPath
    $menuExports = Get-Exports $menu
    foreach ($e in 'RegisterScriptMenu', 'UnregisterScriptMenu') {
        if ($menuExports | Where-Object { $_ -eq $e -or $_ -like "_$e@*" }) { Pass "Script_ScriptsMenu.dll exports $e" }
        else { Warn "Script_ScriptsMenu.dll has no export $e - the QuickSleep page will be missing (mod still works)" }
    }
} else { Info "Script_ScriptsMenu.dll not installed: no F10 page, QuickSleep works with Ini\QuickSleep.ini only" }

# ---------- 4. Conflicts with other mods ----------
Write-Host "`n-- 4. Other mods touching the same functions"
$candidates = @()
$candidates += Get-ChildItem $scripts -Filter '*.dll' | Where-Object { $_.Name -notlike '*QuickSleep*' }
$candidates += Get-ChildItem $GameDir -Filter '*.asi' -ErrorAction SilentlyContinue
$engine = 'Engine.dll', 'Game.dll', 'GFC.dll', 'GUI.dll', 'Script.dll', 'SharedBase.dll', 'Importer.dll', 'FileSystem.dll', 'd3d9.dll'
$candidates += Get-ChildItem $GameDir -Filter '*.dll' | Where-Object { $engine -notcontains $_.Name }

# High = functions QuickSleep hooks; Low = functions it only calls / data it reads.
$high = 'StartInfoManager@gCInfoManager_PS', 'ShowDialogManager@gCInfoManager_PS', 'OnProcess@gCInfoManager_PS',
        'HideDialogManager@gCInfoManager_PS'
$low = 'ExecuteDialogInfo@gCInfoManager_PS', 'GetAvailableInfo@gCInfoManager_PS', 'G3_Object_Interact_Bed'
$known = @{
    'Script_EscEndDialog.dll' = 'own mod: patches the gCHUDViewDialog2 ESC handler and calls the click path, does not hook these functions'
    'Script_DialogHotkeys.dll' = 'own mod: hooks the same gCInfoManager_PS functions through chained mCFunctionHook trampolines, only sets its own flags and always calls the original; checked in game together with QuickSleep'
}
$conflicts = 0
foreach ($f in $candidates) {
    if ($f.VersionInfo.CompanyName -like 'Microsoft*') { Info "$($f.Name): Microsoft runtime library, skipped"; continue }
    try { $pe = Read-PE $f.FullName } catch { Warn "$($f.Name): cannot parse"; continue }
    $txt = $Latin1.GetString($pe.Bytes)
    $imports = Get-Imports $pe
    $hHigh = @(); $hLow = @()
    foreach ($n in $high) { if (($imports | Where-Object { $_ -like "*$n*" }) -or $txt.Contains($n)) { $hHigh += $n.Split('@')[0] } }
    foreach ($n in $low) { if (($imports | Where-Object { $_ -like "*$n*" }) -or $txt.Contains($n)) { $hLow += $n.Split('@')[0] } }
    # mods that hook by raw address instead of by name (RVA or absolute address as a 4-byte constant)
    foreach ($k in $TestedRva.Keys) {
        foreach ($v in @([uint32]$TestedRva[$k], [uint32]($game.ImageBase + $TestedRva[$k]))) {
            if ($v -le 0xFFFF) { continue }
            $needle = $Latin1.GetString([BitConverter]::GetBytes($v))
            if ($txt.Contains($needle)) { $hHigh += ("{0} (constant 0x{1:X})" -f $k, $v) }
        }
    }
    if (-not $hHigh -and -not $hLow) { continue }
    $parts = @($hHigh | ForEach-Object { "SAME FUNCTION $_" }) + @($hLow | ForEach-Object { "uses $_" })
    $msg = "$($f.Name): " + ($parts -join '; ')
    if ($known.ContainsKey($f.Name)) { Info "$msg -> $($known[$f.Name])"; continue }
    if ($hHigh) { Warn $msg; $conflicts++ } else { Info "$msg (only calls/reads it: no conflict expected)" }
}
if ($conflicts -eq 0) { Pass "no other mod references the functions QuickSleep hooks ($($candidates.Count) files checked)" }
else { Info "WARN = another DLL names a function QuickSleep hooks. Hooks chain; check in game and the selfcheck lines in QuickSleep.log." }

Write-Host "`n== Result: $script:Fails FAIL, $script:Warns WARN =="
exit $script:Fails

