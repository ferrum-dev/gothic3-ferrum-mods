<#
.SYNOPSIS
  Static (offline) tests for Script_DialogHotkeys.dll. Reads files only, changes nothing.

.DESCRIPTION
  1. Game.dll: every export the mod hooks or calls exists; hooked functions are not patched on disk.
  2. Mod installation: file present, 32-bit, exports ScriptInit, no leftover diagnostic DLL; Ini\DialogHotkeys.ini.
  3. Key clashes: EscEndDialog's ExitHotkey is not a digit key the mod uses.
  4. Possible conflicts: other Script_*.dll / *.asi / proxy DLLs that import or name the functions the mod hooks.
  Exit code = number of FAILs.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Test-DialogHotkeys.ps1 -GameDir "C:\Games\Gothic 3"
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
# ---------- what the mod uses (must match Script_DialogHotkeys.cpp) ----------
$Hooked = [ordered]@{
    'StartInfoManager'  = '?StartInfoManager@gCInfoManager_PS@@QAE_NAAVeCEntity@@0@Z'
    'ShowDialogManager' = '?ShowDialogManager@gCInfoManager_PS@@IAEXXZ'
    'ExecuteDialogInfo' = '?ExecuteDialogInfo@gCInfoManager_PS@@QAE_NPAVgCInfo_PS@@@Z'
    'OnEndInfoManager'  = '?OnEndInfoManager@gCInfoManager_PS@@QAEXXZ'
    'OnProcess'         = '?OnProcess@gCInfoManager_PS@@UAEXXZ'
}
# RVAs in the Game.dll the mod was tested with (CP 1.75.14, 15.01.2022)
$TestedRva = @{ 'StartInfoManager' = 0x1CD830; 'ShowDialogManager' = 0x1CD960; 'ExecuteDialogInfo' = 0x1CCE40
                'OnEndInfoManager' = 0x1CD2D0; 'OnProcess' = 0x1CFEA0 }
$Called = @(
    '?GetAvailableInfo@gCInfoManager_PS@@QAEPAVgCInfo_PS@@H@Z',
    '?GetAvailableInfoCount@gCInfoManager_PS@@QAEHXZ',
    '?IsWaitingForScript@gCInfoManager_PS@@QAE_NXZ'
)

Write-Host "== Script_DialogHotkeys static tests ==  GameDir: $GameDir"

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

# ---------- 2. Mod installation ----------
Write-Host "`n-- 2. Mod installation"
$scripts = Join-Path $GameDir 'scripts'
$modPath = Join-Path $scripts 'Script_DialogHotkeys.dll'
if (Test-Path $modPath) {
    $mod = Read-PE $modPath
    if ($mod.Machine -eq 0x14C) { Pass "Script_DialogHotkeys.dll is x86" } else { Fail "Script_DialogHotkeys.dll is not x86" }
    if ((Get-Exports $mod) -contains '_ScriptInit@0') { Pass "exports _ScriptInit@0" } else { Fail "ScriptInit export missing" }
    Info ("version {0}, SHA-256 {1}" -f (Get-Item $modPath).VersionInfo.FileVersion, (Get-FileHash $modPath).Hash)
} else { Fail "scripts\Script_DialogHotkeys.dll not found" }
$dupes = Get-ChildItem $scripts -Filter '*DialogHotkeys*' | Where-Object { $_.Name -ne 'Script_DialogHotkeys.dll' }
if ($dupes) { Fail ("leftover files in scripts (the game loads every Script_*.dll*): " + ($dupes.Name -join ', ')) }
else { Pass "no leftover diagnostic/duplicate DialogHotkeys DLLs in scripts" }
$iniPath = Join-Path $GameDir 'Ini\DialogHotkeys.ini'
if (Test-Path $iniPath) {
    $ini = Get-Content $iniPath -Raw
    foreach ($key in 'Enabled', 'DigitKeys', 'NumpadKeys') {
        if ($ini -match "(?im)^\s*$key\s*=\s*(\S+)") {
            $v = $Matches[1]
            if ($v -match '^(true|false|1|0|yes|no|on|off)$') { Pass "Ini\DialogHotkeys.ini: $key=$v" }
            else { Warn "Ini\DialogHotkeys.ini: $key=$v is not a boolean, the mod uses true" }
        } else { Info "Ini\DialogHotkeys.ini: $key missing, default true" }
    }
} else { Info "Ini\DialogHotkeys.ini not found: all settings true" }
if (Test-Path (Join-Path $scripts 'Script_ScriptsMenu.dll')) { Pass "Script_ScriptsMenu.dll installed: F10 page available" }
else { Info "Script_ScriptsMenu.dll not installed: no F10 page (the mod works with the ini only)" }

# ---------- 3. Key clashes ----------
Write-Host "`n-- 3. Keys used by other mods"
$digits = @('1', '2', '3', '4', '5', '6', '7', '8', '9') + (1..9 | ForEach-Object { "NUM $_" })
$escIni = Join-Path $GameDir 'Ini\EscEndDialog.ini'
if (Test-Path $escIni) {
    if ((Get-Content $escIni -Raw) -match '(?im)^\s*ExitHotkey\s*=\s*([^;\r\n]*)') {
        $hk = $Matches[1].Trim()
        if ($digits -contains $hk.ToUpper()) { Warn "EscEndDialog ExitHotkey=$hk is also a DialogHotkeys key: one press would do both" }
        else { Pass "EscEndDialog ExitHotkey=$hk does not clash" }
    }
} else { Info "EscEndDialog not configured" }

# ---------- 4. Conflicts with other mods ----------
Write-Host "`n-- 4. Other mods touching the same functions"
$candidates = @()
$candidates += Get-ChildItem $scripts -Filter '*.dll' | Where-Object { $_.Name -notlike '*DialogHotkeys*' }
$candidates += Get-ChildItem $GameDir -Filter '*.asi' -ErrorAction SilentlyContinue
$engine = 'Engine.dll', 'Game.dll', 'GFC.dll', 'GUI.dll', 'Script.dll', 'SharedBase.dll', 'Importer.dll', 'FileSystem.dll', 'd3d9.dll'
$candidates += Get-ChildItem $GameDir -Filter '*.dll' | Where-Object { $engine -notcontains $_.Name }
$high = $Hooked.Keys | ForEach-Object { "$_@gCInfoManager_PS" }
$known = @{
    'Script_QuickSleep.dll'    = 'own mod: hooks StartInfoManager/ShowDialogManager/OnProcess too (hooks chain; tested together)'
    'Script_EscEndDialog.dll'  = 'own mod: calls the click path (ExecuteDialogInfo), tested together'
    'Script_ScriptsMenu.dll'   = 'scripts menu: no dialogue hooks'
}
$conflicts = 0
foreach ($f in $candidates) {
    if ($f.VersionInfo.CompanyName -like 'Microsoft*') { continue }
    try { $pe = Read-PE $f.FullName } catch { Warn "$($f.Name): cannot parse"; continue }
    $txt = $Latin1.GetString($pe.Bytes)
    $imports = Get-Imports $pe
    $hits = @()
    foreach ($n in $high) { if (($imports | Where-Object { $_ -like "*$n*" }) -or $txt.Contains($n)) { $hits += $n.Split('@')[0] } }
    foreach ($k in $TestedRva.Keys) {
        foreach ($v in @([uint32]$TestedRva[$k], [uint32]($game.ImageBase + $TestedRva[$k]))) {
            $needle = $Latin1.GetString([BitConverter]::GetBytes($v))
            if ($txt.Contains($needle)) { $hits += ("{0} (constant 0x{1:X})" -f $k, $v) }
        }
    }
    if (-not $hits) { continue }
    $msg = "$($f.Name): " + (($hits | Select-Object -Unique) -join ', ')
    if ($known.ContainsKey($f.Name)) { Info "$msg -> $($known[$f.Name])"; continue }
    if ($hits | Where-Object { $_ -notlike 'ExecuteDialogInfo*' }) { Warn "$msg"; $conflicts++ }
    else { Info "$msg (only calls ExecuteDialogInfo: no conflict expected)" }
}
if ($conflicts -eq 0) { Pass "no unknown mod references the functions DialogHotkeys hooks ($($candidates.Count) files checked)" }
else { Info "WARN = another DLL names a hooked function. Hooks chain; check the number keys in game." }

Write-Host "`n== Result: $script:Fails FAIL, $script:Warns WARN =="
exit $script:Fails
