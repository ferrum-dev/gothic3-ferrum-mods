<#
AlwaysSteal - мини-мод: карманная кража всегда удаётся (100%).
Правит ОДИН байт в scripts\Script_GameDll: условный переход jle (7E) -> jmp (EB)
после сравнения rand(0..99) с 85 + Воровство/2 - min(уровень NPC, 50).
Режимы: Status | Apply | Revert.  Копия перед правкой: папка backup рядом с папкой мода.
#>
param(
    [ValidateSet('Status','Apply','Revert')][string]$Mode = 'Status',
    [string]$GameDir = $env:G3_GAME_DIR,
    [string]$Dll
)
$ErrorActionPreference = 'Stop'
if (-not $Dll) {
    if (-not $GameDir) { throw 'Укажите -GameDir или задайте G3_GAME_DIR (или -Dll).' }
    $Dll = Join-Path $GameDir 'scripts\Script_Game.dll'
}
# сигнатура: cmp eax,esi ; mov esi,[abs] ; jle +52  (jle -> jmp = патч)
$sig = [byte[]](0x3B,0xC6,0x8B,0x35,0,0,0,0,0x7E,0x52)
$mask = 1,1,1,1,0,0,0,0,1,1
function Find-Sig([byte[]]$d) {
    $hits = @()
    for ($i = 0; $i -le $d.Length - $sig.Length; $i++) {
        $ok = $true
        for ($j = 0; $j -lt $sig.Length; $j++) {
            $b = $d[$i+$j]; $e = $sig[$j]
            if ($mask[$j] -and $b -ne $e) {
                if ($j -eq 8 -and $b -eq 0xEB) { continue }   # уже пропатчено
                $ok = $false; break
            }
        }
        if ($ok) { $hits += ($i + 8) }
    }
    return ,$hits
}
$bytes = [IO.File]::ReadAllBytes($Dll)
$hits = Find-Sig $bytes
if ($hits.Count -ne 1) { throw "Сигнатура найдена $($hits.Count) раз (нужно ровно 1): другая версия Script_Game.dll, ничего не меняю." }
$off = $hits[0]
$state = switch ($bytes[$off]) { 0x7E {'original'} 0xEB {'patched'} default {'unknown'} }
if ($Mode -eq 'Status') { "AlwaysSteal: смещение 0x{0:X}, состояние: {1}" -f $off, $state; return }
if (Get-Process Gothic3 -ErrorAction SilentlyContinue) { throw 'Gothic3.exe запущен: выйдите из игры через меню (принудительно не закрывать).' }
$want = if ($Mode -eq 'Apply') { 'patched' } else { 'original' }
if ($state -eq $want) { "Уже $want, ничего не делаю."; return }
$bk = Join-Path (Split-Path $PSScriptRoot) 'backup'
New-Item -ItemType Directory -Force $bk | Out-Null
$hash = (Get-FileHash $Dll -Algorithm SHA256).Hash.Substring(0,8)
Copy-Item $Dll (Join-Path $bk ("Script_Game.dll.{0}.{1:yyyyMMdd_HHmmss}.bak" -f $hash,(Get-Date)))
$bytes[$off] = if ($Mode -eq 'Apply') { 0xEB } else { 0x7E }
[IO.File]::WriteAllBytes($Dll, $bytes)
"AlwaysSteal: $Mode выполнен (0x{0:X}), копия в backup." -f $off
