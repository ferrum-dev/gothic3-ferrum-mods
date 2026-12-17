# Checks the built Script_ResistanceHUD.dll: every call of the listed eCApplication getters (GetKeyboard, GetMouse) is followed
# by a null check of its result. While the game closes the engine input devices are gone, and the HUD is still
# painted (17.12.2026: 5 AV read 00000200 in eCKeyboard::KeyPressed on every exit). The SDK returns references, so
# the compiler may drop a plain null check - this test catches that in the binary.
# 1.1.2: null checks against memory (cmp dword ptr [..],0) and a jcc up to 2 instructions later count; the search
# stops at ret/jmp/int 3; ordinal and C imports are counted for the IAT slot; a DLL older than -Source fails.
# Same script as QuestMarkers\mod\tests\Test-KeyboardNullCheck.ps1.
param(
    [string]$Dll = (Join-Path $PSScriptRoot '..\mod\build\Release\Script_ResistanceHUD.dll'),
    [string[]]$Function = @('GetKeyboard'),
    [string]$Source = (Join-Path $PSScriptRoot '..\mod\Script_ResistanceHUD.cpp')
)
$ErrorActionPreference = 'Stop'
$script:checks = 0; $script:fails = 0
function Check([bool]$ok, [string]$what) {
    $script:checks++
    if (-not $ok) { $script:fails++; Write-Host "FAIL: $what" -ForegroundColor Red } else { Write-Host "ok:   $what" }
}
function Done { Write-Host "$script:checks checks, $script:fails FAIL"; exit [int]($script:fails -gt 0) }

$vc = Get-ChildItem 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC' -Directory |
      Sort-Object Name | Select-Object -Last 1
$dumpbin = Join-Path $vc.FullName 'bin\Hostx64\x86\dumpbin.exe'
Check (Test-Path $Dll) "DLL exists: $Dll"
Check (Test-Path $dumpbin) 'dumpbin found'
if ($script:fails) { Done }
if ($Source -and (Test-Path $Source)) {
    Check ((Get-Item $Dll).LastWriteTime -ge (Get-Item $Source).LastWriteTime) "DLL is newer than $(Split-Path $Source -Leaf) (rebuilt)"
}

# IAT slots: Engine.dll block of /imports, slot = IAT start + 4 * position of the entry in the block. Every entry
# counts - C++ names, C names and 'Ordinal N' lines.
$imports = & $dumpbin /imports $Dll
$iat = $null; $pos = -1; $inEngine = $false; $slots = @{}
foreach ($line in $imports) {
    $t = $line.Trim()
    if ($t -match '^\S+\.dll$') { $inEngine = ($t -ieq 'Engine.dll'); $pos = -1; continue }
    if (-not $inEngine) { continue }
    if ($t -match '^([0-9A-F]{8}) Import Address Table$') { $iat = [Convert]::ToInt64($Matches[1], 16); continue }
    if ($t -match '^Ordinal\s+\d+$') { $pos++; continue }
    if ($t -match '^[0-9A-F]+ (\S+)$') {
        $pos++
        foreach ($f in $Function) {
            if ($Matches[1] -like "?$f@eCApplication@@*") { $slots[$f] = $iat + 4 * $pos }
        }
    }
}

$asm = @(& $dumpbin /disasm $Dll | Where-Object { $_ -match '^\s+[0-9A-F]{8}: ' })
foreach ($f in $Function) {
    $slot = $slots[$f]
    Check ($null -ne $slot) "$f is imported from Engine.dll"
    if ($null -eq $slot) { continue }
    # match the instruction bytes FF 15 <slot, little endian>: with a PDB beside the DLL dumpbin prints the symbol
    # name instead of the address
    $le = [BitConverter]::GetBytes([int32]$slot) | ForEach-Object { '{0:X2}' -f $_ }
    $callRe = ': FF 15 ' + ($le -join ' ') + '\s+call'
    Write-Host ('{0} IAT slot: {1:X8}' -f $f, $slot)
    $calls = 0
    for ($i = 0; $i -lt $asm.Count; $i++) {
        if ($asm[$i] -notmatch $callRe) { continue }
        $calls++
        $guarded = $false
        for ($j = $i + 1; $j -lt [Math]::Min($i + 10, $asm.Count); $j++) {
            if ($asm[$j] -match '\s(call|ret|retn|jmp)(\s|$)' -or $asm[$j] -match '\sint\s+3\s*$') { break } # used before any check
            if ($asm[$j] -match '\s(test\s+(\w+),\2|cmp\s+.+,0+h?)\s*$') {
                for ($k = $j + 1; $k -le [Math]::Min($j + 3, $asm.Count - 1); $k++) {
                    if ($asm[$k] -match '\s(je|jne|jz|jnz)\s') { $guarded = $true; break }
                    if ($asm[$k] -match '\s(call|ret|retn|jmp|test|cmp)(\s|$)') { break }
                }
                if ($guarded) { break }
            }
        }
        $addr = ($asm[$i].Trim() -split ':')[0]
        Check $guarded "$f call at $addr is followed by a null check"
    }
    Check ($calls -ge 1) "$f is called ($calls call sites)"
}
Done
