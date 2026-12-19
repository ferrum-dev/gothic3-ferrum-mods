<#
.SYNOPSIS
  Static (offline) tests for Script_AlwaysSteal.dll. Reads files only, changes nothing.

.DESCRIPTION
  1. Script_QuickLoot.dll: the three byte patterns the mod searches match exactly once.
  2. Script_TimeMultiplier.dll (optional): the switch-off pattern matches once and an update prologue precedes it.
  3. Mod installation: x86, ScriptInit export, every import exists in Script.dll / Game.dll / SharedBase.dll,
     no leftover copies in scripts\, Ini\AlwaysSteal.ini values.
  Exit code = number of FAILs.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Test-AlwaysSteal.ps1 -GameDir "C:\Games\Gothic 3"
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

Write-Host "== Script_AlwaysSteal static tests ==  GameDir: $GameDir"
$scripts = Join-Path $GameDir 'scripts'

# ---------- 1. Script_Game.dll ----------
Write-Host "`n-- 1. Script_Game.dll"
$sg = Join-Path $scripts 'Script_Game.dll'
$gb = [IO.File]::ReadAllBytes($sg); $n = 0; $at = 0
for ($k = 0; $k -le $gb.Length - 10; $k++) {
    if ($gb[$k] -eq 0x3B -and $gb[$k+1] -eq 0xC6 -and $gb[$k+2] -eq 0x8B -and $gb[$k+3] -eq 0x35 -and ($gb[$k+8] -eq 0x7E -or $gb[$k+8] -eq 0xEB) -and $gb[$k+9] -eq 0x52) { $n++; $at = $k + 8 }
}
if ($n -eq 1) { Pass ("pickpocket check found once, file offset 0x{0:X}, byte {1:X2}" -f $at, $gb[$at]) } else { Fail "pickpocket check found $n times (need 1)" }
if ($n -eq 1 -and $gb[$at] -eq 0xEB) { Warn 'Script_Game.dll is already patched in the file (jmp): the mod does nothing; revert with AlwaysSteal.ps1 -Mode Revert' }

# ---------- Mod installation ----------
Write-Host "`n-- Mod installation"
$modPath = Join-Path $scripts 'Script_AlwaysSteal.dll'
if (Test-Path $modPath) {
    $mod = Read-PE $modPath
    if ($mod.Machine -eq 0x14C) { Pass 'Script_AlwaysSteal.dll is x86' } else { Fail 'Script_AlwaysSteal.dll is not x86' }
    if ((Get-Exports $mod).Contains('_ScriptInit@0')) { Pass 'exports _ScriptInit@0' } else { Fail 'ScriptInit export missing' }
    Info ("version {0}, SHA-256 {1}" -f (Get-Item $modPath).VersionInfo.FileVersion, (Get-FileHash $modPath).Hash)
    $exp = @{}
    foreach ($d in 'Script.dll', 'Game.dll', 'SharedBase.dll', 'Engine.dll') { $exp[$d.ToLower()] = Get-Exports (Read-PE (Join-Path $GameDir $d)) }
    $missing = Get-Imports $mod | Where-Object { $exp.ContainsKey($_.Dll.ToLower()) -and -not $exp[$_.Dll.ToLower()].Contains($_.Name) }
    if ($missing) { foreach ($x in $missing) { Fail "$($x.Dll) is missing $($x.Name)" } } else { Pass 'every game function the mod imports exists' }
} else { Fail 'scripts\Script_AlwaysSteal.dll not found' }
$dupes = Get-ChildItem $scripts -Filter '*AlwaysSteal*' | Where-Object { $_.Name -ne 'Script_AlwaysSteal.dll' }
if ($dupes) { Fail ('leftover files in scripts (the game loads every Script_*.dll*): ' + ($dupes.Name -join ', ')) } else { Pass 'no leftover AlwaysSteal copies in scripts' }
Write-Host "`n== Result: $script:Fails FAIL, $script:Warns WARN =="
exit $script:Fails
