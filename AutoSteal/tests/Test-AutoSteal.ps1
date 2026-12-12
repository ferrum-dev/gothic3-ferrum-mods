<#
.SYNOPSIS
  Static (offline) tests for Script_AutoSteal.dll. Reads files only, changes nothing.

.DESCRIPTION
  1. Script_QuickLoot.dll: the three byte patterns the mod searches match exactly once.
  2. Script_TimeMultiplier.dll (optional): the switch-off pattern matches once and an update prologue precedes it.
  3. Mod installation: x86, ScriptInit export, every import exists in Script.dll / Game.dll / SharedBase.dll,
     no leftover copies in scripts\, Ini\AutoSteal.ini values.
  Exit code = number of FAILs.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Test-AutoSteal.ps1 -GameDir "C:\Games\Gothic 3"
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
    $nSec = [BitConverter]::ToUInt16($b, $pe + 6)
    $optSize = [BitConverter]::ToUInt16($b, $pe + 20)
    $opt = $pe + 24
    $secs = @()
    for ($i = 0; $i -lt $nSec; $i++) {
        $s = $opt + $optSize + 40 * $i
        $secs += [pscustomobject]@{
            VA    = [BitConverter]::ToUInt32($b, $s + 12)
            VSize = [BitConverter]::ToUInt32($b, $s + 8)
            Raw   = [BitConverter]::ToUInt32($b, $s + 20)
            RSize = [BitConverter]::ToUInt32($b, $s + 16)
            Exec  = ([BitConverter]::ToUInt32($b, $s + 36) -band 0x20000000) -ne 0
        }
    }
    [pscustomobject]@{ Bytes = $b; Machine = [BitConverter]::ToUInt16($b, $pe + 4)
                       ImageBase = [BitConverter]::ToUInt32($b, $opt + 28); SizeOfImage = [BitConverter]::ToUInt32($b, $opt + 56)
                       ExportRva = [BitConverter]::ToUInt32($b, $opt + 96); ImportRva = [BitConverter]::ToUInt32($b, $opt + 104)
                       Sections = $secs }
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
    while ($pe.Bytes[$o] -ne 0 -and $sb.Length -lt 512) { [void]$sb.Append([char]$pe.Bytes[$o]); $o++ }
    $sb.ToString()
}
function Get-Exports($pe) {
    $set = New-Object 'System.Collections.Generic.HashSet[string]'
    if (-not $pe.ExportRva) { return ,$set }
    $n = U32 $pe ($pe.ExportRva + 24); $names = U32 $pe ($pe.ExportRva + 32)
    for ($i = 0; $i -lt $n; $i++) { [void]$set.Add((CStr $pe (U32 $pe ($names + 4 * $i)))) }
    ,$set
}
function Get-Imports($pe) {
    $out = @()
    $d = $pe.ImportRva
    while ($d) {
        $oft = U32 $pe $d; $nameRva = U32 $pe ($d + 12); $ft = U32 $pe ($d + 16)
        if ($nameRva -eq 0) { break }
        $dll = CStr $pe $nameRva
        $t = if ($oft) { $oft } else { $ft }
        while ($true) {
            $e = U32 $pe $t
            if ($e -eq 0) { break }
            if (($e -band 0x80000000) -eq 0) { $out += [pscustomobject]@{ Dll = $dll; Name = (CStr $pe ($e + 2)) } }
            $t += 4
        }
        $d += 20
    }
    $out
}
$Latin1 = [Text.Encoding]::GetEncoding(28591)
# Code sections as one Latin-1 string each, with their VA, for regex searches.
function Get-Code($pe) {
    foreach ($s in $pe.Sections | Where-Object Exec) {
        [pscustomobject]@{ VA = $pe.ImageBase + $s.VA; Text = $Latin1.GetString($pe.Bytes, $s.Raw, [Math]::Min($s.RSize, $s.VSize)) }
    }
}
function Addr([string]$s) { [BitConverter]::ToUInt32($Latin1.GetBytes($s), 0) }
function InImage($pe, [uint32]$va) { $va -ge $pe.ImageBase -and $va -lt $pe.ImageBase + $pe.SizeOfImage }
$S = [Text.RegularExpressions.RegexOptions]::Singleline

Write-Host "== Script_AutoSteal static tests ==  GameDir: $GameDir"
$scripts = Join-Path $GameDir 'scripts'

# ---------- 1. QuickLoot ----------
Write-Host "`n-- 1. Script_QuickLoot.dll"
$qlPath = Join-Path $scripts 'Script_QuickLoot.dll'
if (-not (Test-Path $qlPath)) { Fail 'Script_QuickLoot.dll not installed: AutoSteal does nothing without it' }
else {
    $ql = Read-PE $qlPath
    Info ("size {0}, SHA-256 {1} (tested: CC2B90CC...88E6, QuickLoot 1.0.1)" -f $ql.Bytes.Length, (Get-FileHash $qlPath).Hash)
    $code = @(Get-Code $ql)
    $toggle = @(); $steal = @(); $auto = @()
    foreach ($c in $code) {
        foreach ($m in [regex]::Matches($c.Text, '\x80\x3D(.{4})\x00\xC6\x05.{4}\x01\x0F\x94\x05(.{4})', $S)) {
            if ($m.Groups[1].Value -eq $m.Groups[2].Value -and (InImage $ql (Addr $m.Groups[1].Value))) { $toggle += Addr $m.Groups[1].Value }
        }
        foreach ($m in [regex]::Matches($c.Text, '\x80\x3D(.{4})\x00\x74.\x68(.{4})', $S)) {
            $str = Addr $m.Groups[2].Value
            if (-not (InImage $ql $str) -or (CStr $ql ($str - $ql.ImageBase)) -ne 'Perk_MasterThief') { continue }
            $tail = $c.Text.Substring($m.Index + 14, [Math]::Min(0x62, $c.Text.Length - $m.Index - 14))
            $t = [regex]::Match($tail, '\x83\xF8\x03\x75.\x80\x3D(.{4})\x00', $S)
            if ($t.Success) { $steal += [pscustomobject]@{ Steal = Addr $m.Groups[1].Value; Combat = Addr $t.Groups[1].Value } }
        }
    }
    if ($toggle.Count -eq 1) { Pass ("autoloot toggle found (+0x{0:X})" -f ($toggle[0] - $ql.ImageBase)) } else { Fail "autoloot toggle: $($toggle.Count) matches (need 1)" }
    if ($steal.Count -eq 1) {
        Pass ("steal check found: QuickLootSteal +0x{0:X}, in-combat +0x{1:X}" -f ($steal[0].Steal - $ql.ImageBase), ($steal[0].Combat - $ql.ImageBase))
        $combat = $Latin1.GetString([BitConverter]::GetBytes([uint32]$steal[0].Combat))
        foreach ($c in $code) {
            foreach ($m in [regex]::Matches($c.Text, '\x55\x8B\xEC\x81\xEC.{4}\x80\x3D' + [regex]::Escape($combat) + '\x00\x53\x56\x57', $S)) { $auto += $c.VA + $m.Index }
        }
        if ($auto.Count -eq 1) { Pass ("autoloot function found (+0x{0:X})" -f ($auto[0] - $ql.ImageBase)) } else { Fail "autoloot function: $($auto.Count) matches (need 1)" }
    } else { Fail "steal check: $($steal.Count) matches (need 1)" }
    $qlIni = Join-Path $GameDir 'Ini\QuickLoot.ini'
    if ((Test-Path $qlIni) -and ((Get-Content $qlIni -Raw) -match '(?im)^\s*QuickLootSteal\s*=\s*(\S+)')) {
        if ($Matches[1] -match '^(true|1)$') { Pass "Ini\QuickLoot.ini QuickLootSteal=$($Matches[1])" } else { Warn "Ini\QuickLoot.ini QuickLootSteal=$($Matches[1]): QuickLoot (and AutoSteal) will not steal" }
    } else { Info 'QuickLootSteal not found in Ini\QuickLoot.ini (QuickLoot default)' }
}

# ---------- 2. TimeMultiplier ----------
Write-Host "`n-- 2. Script_TimeMultiplier.dll (optional, KeepTimeMultiplier)"
$tmPath = Join-Path $scripts 'Script_TimeMultiplier.dll'
if (-not (Test-Path $tmPath)) { Info 'not installed: KeepTimeMultiplier has nothing to do' }
else {
    $tm = Read-PE $tmPath
    $hits = @()
    foreach ($c in Get-Code $tm) {
        foreach ($m in [regex]::Matches($c.Text, '\xA0(.{4})\x84\xC0\x74.\x32\xC0\xA2(.{4})', $S)) {
            if ($m.Groups[1].Value -ne $m.Groups[2].Value) { continue }
            $from = [Math]::Max(0, $m.Index - 0x400)
            $p = $c.Text.LastIndexOf("$([char]0x55)$([char]0x8B)$([char]0xEC)$([char]0x83)$([char]0xE4)$([char]0xF8)", $m.Index, $m.Index - $from)
            $hits += [pscustomobject]@{ Flag = Addr $m.Groups[1].Value; Update = if ($p -ge 0) { $c.VA + $p } else { 0 } }
        }
    }
    if ($hits.Count -eq 1 -and $hits[0].Update) { Pass ("update +0x{0:X}, on-flag +0x{1:X}" -f ($hits[0].Update - $tm.ImageBase), ($hits[0].Flag - $tm.ImageBase)) }
    else { Warn "TimeMultiplier code not recognised ($($hits.Count) matches): KeepTimeMultiplier stays off, robbing still works" }
}

# ---------- 3. Mod installation ----------
Write-Host "`n-- 3. Mod installation"
$modPath = Join-Path $scripts 'Script_AutoSteal.dll'
if (Test-Path $modPath) {
    $mod = Read-PE $modPath
    if ($mod.Machine -eq 0x14C) { Pass 'Script_AutoSteal.dll is x86' } else { Fail 'Script_AutoSteal.dll is not x86' }
    if ((Get-Exports $mod).Contains('_ScriptInit@0')) { Pass 'exports _ScriptInit@0' } else { Fail 'ScriptInit export missing' }
    Info ("version {0}, SHA-256 {1}" -f (Get-Item $modPath).VersionInfo.FileVersion, (Get-FileHash $modPath).Hash)
    $exp = @{}
    foreach ($d in 'Script.dll', 'Game.dll', 'SharedBase.dll', 'Engine.dll') { $exp[$d.ToLower()] = Get-Exports (Read-PE (Join-Path $GameDir $d)) }
    $missing = Get-Imports $mod | Where-Object { $exp.ContainsKey($_.Dll.ToLower()) -and -not $exp[$_.Dll.ToLower()].Contains($_.Name) }
    if ($missing) { foreach ($x in $missing) { Fail "$($x.Dll) is missing $($x.Name)" } } else { Pass 'every game function the mod imports exists' }
} else { Fail 'scripts\Script_AutoSteal.dll not found' }
$dupes = Get-ChildItem $scripts -Filter '*AutoSteal*' | Where-Object { $_.Name -ne 'Script_AutoSteal.dll' }
if ($dupes) { Fail ('leftover files in scripts (the game loads every Script_*.dll*): ' + ($dupes.Name -join ', ')) } else { Pass 'no leftover AutoSteal copies in scripts' }
$iniPath = Join-Path $GameDir 'Ini\AutoSteal.ini'
if (Test-Path $iniPath) {
    $ini = Get-Content $iniPath -Raw
    foreach ($kv in @(@('Enabled', 'true'), @('KeepTimeMultiplier', 'true'), @('Debug', 'false'))) {
        if ($ini -match "(?im)^\s*$($kv[0])\s*=\s*(\S+)") {
            $v = $Matches[1]
            if ($v -notmatch '^(true|false|1|0)$') { Warn "Ini\AutoSteal.ini: $($kv[0])=$v is not true/false" }
            elseif ($kv[0] -eq 'Debug' -and $v -match '^(true|1)$') { Warn 'Ini\AutoSteal.ini: Debug=true (test only: F11 teleports the hero)' }
            else { Pass "Ini\AutoSteal.ini: $($kv[0])=$v" }
        } else { Info "Ini\AutoSteal.ini: $($kv[0]) missing, default $($kv[1])" }
    }
} else { Info 'Ini\AutoSteal.ini not found: defaults (Enabled, KeepTimeMultiplier on)' }
if (Test-Path (Join-Path $scripts 'Script_ScriptsMenu.dll')) { Pass 'Script_ScriptsMenu.dll installed: F10 page available' }
else { Info 'Script_ScriptsMenu.dll not installed: no F10 page' }

Write-Host "`n== Result: $script:Fails FAIL, $script:Warns WARN =="
exit $script:Fails
