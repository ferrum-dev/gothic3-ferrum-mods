<#
.SYNOPSIS
  Offline check of ItemMapCPFix against a game folder: does GUI.dll contain the exact Community Patch 1.75 code the
  mod patches (GUI+52E6C, 21 bytes) and the "match" branch (GUI+52E93, 7 bytes)? Same bytes as in
  Script_ItemMapCPFix.cpp. Also checks that the built DLL imports only from DLLs that exist in the game folder.
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Test-ItemMapCPFix.ps1 -GameDir "C:\Games\Gothic 3"
#>
param([string]$GameDir = (Join-Path $PSScriptRoot '..\..\..'),
      [string]$Dll = (Join-Path $PSScriptRoot '..\build\Release\Script_ItemMapCPFix.dll'))
$ErrorActionPreference = 'Stop'
$script:checks = 0; $script:fails = 0
function Check([bool]$ok, [string]$what) {
    $script:checks++
    if ($ok) { Write-Host "ok    $what" } else { $script:fails++; Write-Host "FAIL  $what" }
}
function Read-Pe([string]$path) {
    $b = [IO.File]::ReadAllBytes($path)
    $pe = [BitConverter]::ToInt32($b, 0x3C)
    $nSec = [BitConverter]::ToUInt16($b, $pe + 6)
    $optSize = [BitConverter]::ToUInt16($b, $pe + 20)
    $secs = for ($i = 0; $i -lt $nSec; $i++) {
        $s = $pe + 24 + $optSize + 40 * $i
        [pscustomobject]@{ Va = [BitConverter]::ToUInt32($b, $s + 12); Size = [BitConverter]::ToUInt32($b, $s + 8)
                           Raw = [BitConverter]::ToUInt32($b, $s + 20)
                           RawSize = [BitConverter]::ToUInt32($b, $s + 16) }
    }
    [pscustomobject]@{ Bytes = $b; Pe = $pe; Sections = $secs }
}
# CP 1.75 put its code after VirtualSize of .text but inside its raw data, so the larger size counts.
function Get-At($img, [uint32]$rva, [int]$n) {
    foreach ($s in $img.Sections) {
        if ($rva -ge $s.Va -and $rva + $n -le $s.Va + [Math]::Max($s.Size, $s.RawSize)) {
            $o = $rva - $s.Va + $s.Raw
            return , $img.Bytes[$o..($o + $n - 1)]
        }
    }
    $null
}
function Hex($a) { ($a | ForEach-Object { '{0:X2}' -f $_ }) -join ' ' }

$insertion = [byte[]](0x60, 0x31, 0xC9, 0x8B, 0x54, 0xE4, 0x28, 0x66, 0x81, 0x7D, 0x64, 0x87, 0xDC, 0x74, 0x18,
                      0x66, 0x81, 0x7D, 0x24, 0xF3, 0x7A)
$match = [byte[]](0x66, 0x81, 0x7D, 0x64, 0x87, 0xDC, 0x75)

# 1. the expected bytes are consistent with the branch target written in the source (je +18h -> 52E93)
Check (0x52E6C + 15 + 0x18 -eq 0x52E93) 'je at GUI+52E79 jumps to GUI+52E93 (match branch)'

# 2. the installed GUI.dll
$gui = Join-Path $GameDir 'GUI.dll'
if (Test-Path $gui) {
    $img = Read-Pe $gui
    $a = Get-At $img 0x52E6C $insertion.Length
    Check ($a -and (Hex $a) -eq (Hex $insertion)) "GUI.dll+52E6C = CP 1.75 insertion ($(if ($a) { Hex $a } else { 'outside image' }))"
    $m = Get-At $img 0x52E93 $match.Length
    Check ($m -and (Hex $m) -eq (Hex $match)) 'GUI.dll+52E93 = match branch'
} else { Write-Host "skip  no GUI.dll in $GameDir" }

# 3. the built DLL imports only DLLs that exist in the game folder or in Windows
if (Test-Path $Dll) {
    $img = Read-Pe $Dll
    $impRva = [BitConverter]::ToUInt32($img.Bytes, $img.Pe + 24 + 104)    # PE32 data directory 1 = imports
    $names = @(); $i = 0
    while ($true) {
        $d = Get-At $img ([uint32]($impRva + 20 * $i)) 20
        $nameRva = [BitConverter]::ToUInt32([byte[]]$d, 12)
        if ($nameRva -eq 0) { break }
        $raw = Get-At $img $nameRva 64
        $names += [Text.Encoding]::ASCII.GetString([byte[]]$raw).Split([char]0)[0]
        $i++
    }
    foreach ($n in $names) {
        $found = (Test-Path (Join-Path $GameDir $n)) -or (Test-Path (Join-Path $env:WINDIR "SysWOW64\$n"))
        Check $found "import $n available"
    }
} else { Write-Host "skip  DLL not built: $Dll" }

Write-Host "$script:checks checks, $script:fails FAIL"
exit $script:fails
