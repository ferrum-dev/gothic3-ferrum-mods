param([string]$Dll = "$env:G3_GAME_DIR\scripts\Script_Game.dll")
$ErrorActionPreference='Stop'
$tool = Join-Path (Split-Path $PSScriptRoot) 'AlwaysSteal.ps1'
$tmp = Join-Path $env:TEMP "as-test-$PID"; New-Item -ItemType Directory $tmp | Out-Null
$t = Join-Path $tmp 'Script_Game.dll'; Copy-Item $Dll $t
$pass=0;$fail=0
function Check($n,$c){ if($c){$script:pass++}else{$script:fail++;"FAIL: $n"} }
# привести копию в исходное состояние
& $tool -Mode Revert -Dll $t | Out-Null
$h0=(Get-FileHash $t).Hash
Check 'status original' ((& $tool -Mode Status -Dll $t) -match 'original')
& $tool -Mode Apply -Dll $t | Out-Null
$a=[IO.File]::ReadAllBytes($t); $b=[IO.File]::ReadAllBytes($Dll)
Check 'status patched' ((& $tool -Mode Status -Dll $t) -match 'patched')
$diff=0; for($i=0;$i -lt $a.Length;$i++){ if($a[$i] -ne $b[$i]){$diff++} }
Check 'отличие от установленной DLL не больше 1 байта' ($diff -le 1)
& $tool -Mode Apply -Dll $t | Out-Null
$h1=(Get-FileHash $t).Hash
Check 'повторный Apply ничего не меняет' ((Get-FileHash $t).Hash -eq $h1)
Check 'Apply меняет файл' ($h1 -ne $h0)
& $tool -Mode Revert -Dll $t | Out-Null
Check 'Revert возвращает исходный файл' ((Get-FileHash $t).Hash -eq $h0)
$x=[IO.File]::ReadAllBytes($t); $o=[Array]::IndexOf($x,[byte]0xEB,0x3DF38,1); 
$x[0x3DF38-8]=0x00; [IO.File]::WriteAllBytes($t,$x)
$r = try { & $tool -Mode Apply -Dll $t; 'ok' } catch { 'refused' }
Check 'изменённая сигнатура: отказ, файл цел' ($r -eq 'refused' -and (Get-FileHash $t).Hash -ne $h1)
Remove-Item $tmp -Recurse -Force
"AlwaysSteal: $($pass+$fail) проверок, $fail FAIL"
