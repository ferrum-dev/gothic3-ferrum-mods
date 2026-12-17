# Checks a built QuestMarkers DLL (1.13.53): every call of eCApplication::GetKeyboard is followed by a null check of
# its result. While the game closes the engine keyboard pointer is null, and the map window is still painted
# (17.12.2026: 3 AV read 00000200 in eCKeyboard::KeyPressed on every exit). The SDK returns a reference, so the
# compiler may drop a plain null check - this test catches that in the binary. Same test as ResistanceHUD's.
param(
    [string]$Dll = (Join-Path $PSScriptRoot '..\build\Release\Script_QuestMarkers.dll')
)
$ErrorActionPreference = 'Stop'
$script:checks = 0; $script:fails = 0
function Check([bool]$ok, [string]$what) {
    $script:checks++
    if (-not $ok) { $script:fails++; Write-Host "FAIL: $what" -ForegroundColor Red } else { Write-Host "ok:   $what" }
}

$vc = Get-ChildItem 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC' -Directory |
      Sort-Object Name | Select-Object -Last 1
$dumpbin = Join-Path $vc.FullName 'bin\Hostx64\x86\dumpbin.exe'
Check (Test-Path $Dll) "DLL exists: $Dll"
Check (Test-Path $dumpbin) 'dumpbin found'
if ($script:fails) { Write-Host "$script:checks checks, $script:fails FAIL"; exit 1 }

# IAT slot of GetKeyboard: Engine.dll block of /imports, slot = IAT start + 4 * position in the block
$imports = & $dumpbin /imports $Dll
$iat = $null; $slot = $null; $pos = -1; $inEngine = $false
foreach ($line in $imports) {
    $t = $line.Trim()
    if ($t -match '^\S+\.dll$') { $inEngine = ($t -ieq 'Engine.dll'); $pos = -1; continue }
    if (-not $inEngine) { continue }
    if ($t -match '^([0-9A-F]{8}) Import Address Table$') { $iat = [Convert]::ToInt64($Matches[1], 16); continue }
    if ($t -match '^[0-9A-F]+ (\?\S+)$') {
        $pos++
        if ($Matches[1] -like '?GetKeyboard@eCApplication@@*') { $slot = $iat + 4 * $pos; break }
    }
}
Check ($null -ne $slot) 'GetKeyboard is imported from Engine.dll'
if ($null -eq $slot) { Write-Host "$script:checks checks, $script:fails FAIL"; exit 1 }
# match the instruction bytes FF 15 <slot, little endian>: with a PDB beside the DLL dumpbin prints the symbol
# name instead of the address
$le = [BitConverter]::GetBytes([int32]$slot) | ForEach-Object { '{0:X2}' -f $_ }
$callRe = ': FF 15 ' + ($le -join ' ') + '\s+call'
Write-Host ('GetKeyboard IAT slot: {0:X8}' -f $slot)

$asm = & $dumpbin /disasm $Dll | Where-Object { $_ -match '^\s+[0-9A-F]{8}: ' }
$calls = 0
for ($i = 0; $i -lt $asm.Count; $i++) {
    if ($asm[$i] -notmatch $callRe) { continue }
    $calls++
    $guarded = $false
    for ($j = $i + 1; $j -lt [Math]::Min($i + 8, $asm.Count - 1); $j++) {
        if ($asm[$j] -match '\s(test\s+(\w+),\2|cmp\s+\S+,0)\s*$' -and $asm[$j + 1] -match '\s(je|jne|jz|jnz)\s') {
            $guarded = $true; break
        }
        if ($asm[$j] -match '\s(call|ret)\s') { break } # the result is used before any check
    }
    $addr = ($asm[$i].Trim() -split ':')[0]
    Check $guarded "GetKeyboard call at $addr is followed by a null check"
}
Check ($calls -ge 1) "GetKeyboard is called ($calls call sites)"
Write-Host "$script:checks checks, $script:fails FAIL"
exit [int]($script:fails -gt 0)
