<#
.SYNOPSIS
  Static checks of built release folders (<Mod>\release\<Name>-<version>\): texts, sources, Union+ package layout,
  Union+ dependencies, DLL imports, checksums, zip entry names. Prints "N checks, M FAIL"; exit code = M.
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Test-Release.ps1 -ReleaseDir ..\QuestMarkers\release\QuestMarkers-1.13.20 `
      -GameDir "D:\Games\Gothic3" -UnionModsDir "D:\Games\Gothic3\Union+ v1.8.2\Mods"
#>
param([Parameter(Mandatory)][string[]]$ReleaseDir, [string]$GameDir = '', [string]$UnionModsDir = '',
      [string]$Author = 'ferrum.dev')
$ErrorActionPreference = 'Stop'
$script:checks = 0; $script:fails = 0
function Check([bool]$ok, [string]$what) {
    $script:checks++
    if (-not $ok) { $script:fails++; Write-Host "FAIL  $what" }
}
function Get-Imports([string]$path) {
    $b = [IO.File]::ReadAllBytes($path)
    $pe = [BitConverter]::ToInt32($b, 0x3C)
    $nSec = [BitConverter]::ToUInt16($b, $pe + 6); $opt = [BitConverter]::ToUInt16($b, $pe + 20)
    $secs = for ($i = 0; $i -lt $nSec; $i++) { $s = $pe + 24 + $opt + 40 * $i
        @{ Va = [BitConverter]::ToUInt32($b, $s + 12); Size = [Math]::Max([BitConverter]::ToUInt32($b, $s + 8), [BitConverter]::ToUInt32($b, $s + 16)); Raw = [BitConverter]::ToUInt32($b, $s + 20) } }
    function Off([uint32]$rva) { foreach ($s in $secs) { if ($rva -ge $s.Va -and $rva -lt $s.Va + $s.Size) { return $rva - $s.Va + $s.Raw } }; throw "rva $rva" }
    $imp = Off ([BitConverter]::ToUInt32($b, $pe + 24 + 104))
    for ($i = 0; ; $i++) {
        $n = [BitConverter]::ToUInt32($b, $imp + 20 * $i + 12); if ($n -eq 0) { break }
        $o = Off $n; $e = $o; while ($b[$e] -ne 0) { $e++ }
        [Text.Encoding]::ASCII.GetString($b, $o, $e - $o)
    }
}
$unionNames = @()
if ($UnionModsDir -and (Test-Path $UnionModsDir)) {
    $unionNames = Get-ChildItem $UnionModsDir -Directory | ForEach-Object {
        $ini = Join-Path $_.FullName 'Mod.ini'
        if (Test-Path $ini) { (Get-Content $ini | Where-Object { $_ -match '^Name=' }) -replace '^Name=', '' } }
}

foreach ($rd in $ReleaseDir) {
    $rd = (Resolve-Path $rd).Path
    $leaf = Split-Path $rd -Leaf
    if ($leaf -notmatch '^(.+)-([0-9.]+)$') { Check $false "$leaf : folder name is not <Name>-<version>"; continue }
    $name = $Matches[1]; $ver = $Matches[2]
    $before = $script:fails
    # --- texts
    foreach ($f in 'README.md', 'README_RU.md', 'CHANGELOG.md', 'LICENSE', 'THIRD-PARTY-NOTICES.txt', 'SHA256SUMS.txt') {
        Check (Test-Path (Join-Path $rd $f)) "$name : $f present"
    }
    $en = Get-Content (Join-Path $rd 'README.md') -Raw -Encoding UTF8
    $ru = Get-Content (Join-Path $rd 'README_RU.md') -Raw -Encoding UTF8
    foreach ($pair in @(@('README.md', $en), @('README_RU.md', $ru))) {
        $t = $pair[1]; $f = $pair[0]
        Check ($t -notmatch 'YOUR_NAME|\{\{') "$name : $f has no placeholders"
        Check ($t.Contains($Author)) "$name : $f names the author $Author"
        Check ($t.Contains('Claude Opus 5.5')) "$name : $f says developed with Claude Opus 5.5"
        Check ($t -match 'Zliden Mod Pack\*\*') "$name : $f says tested by the author on Zliden Mod Pack"
        Check ($t.Contains($ver)) "$name : $f shows version $ver"
    }
    Check ($en.Contains('**No warranty:**')) "$name : README.md has the no-warranty note"
    Check ($ru -match '\*\*\u0411\u0435\u0437 \u0433\u0430\u0440\u0430\u043d\u0442\u0438\u0439:\*\*') "$name : README_RU.md has the no-warranty note (RU)"
    # Union+ install: checked by the author on 2026-12-19 (before that the texts said "not tested")
    Check ($en.Contains('Installation through Union+ 1.8.2 (UnionStarter) was checked by the author on 19 December 2026')) "$name : README.md says Union+ install was checked on 2026-12-19"
    Check (-not $en.Contains('has not been tested either')) "$name : README.md has no old 'Union+ install untested' note"
    # RU: "Ustanovka cherez Union+ 1.8.2 (UnionStarter) proverena avtorom 19 dekabrya 2026" / old: "tozhe ne proveryalas'" (file stays ASCII for PS 5.1)
    Check ($ru -match '\u0423\u0441\u0442\u0430\u043d\u043e\u0432\u043a\u0430 \u0447\u0435\u0440\u0435\u0437 Union\+ 1\.8\.2 \(UnionStarter\) \u043f\u0440\u043e\u0432\u0435\u0440\u0435\u043d\u0430 \u0430\u0432\u0442\u043e\u0440\u043e\u043c 19 \u0434\u0435\u043a\u0430\u0431\u0440\u044f 2026') "$name : README_RU.md says Union+ install was checked on 2026-12-19 (RU)"
    Check ($ru -notmatch '\u0442\u043e\u0436\u0435 \u043d\u0435 \u043f\u0440\u043e\u0432\u0435\u0440\u044f\u043b\u0430\u0441\u044c') "$name : README_RU.md has no old 'Union+ install untested' note (RU)"
    $starterEn = Get-ChildItem $rd -Recurse -Filter 'ReadmeEN.rtf' | Select-Object -First 1
    $starterEnText = if ($starterEn) { Get-Content $starterEn.FullName -Raw } else { '' }
    Check ($starterEnText.Contains('Installing through Union+ 1.8.2 was checked by the author on 19 December 2026')) "$name : UnionStarter ReadmeEN.rtf says Union+ install was checked on 2026-12-19"
    Check ($starterEn -and -not $starterEnText.Contains('installing through Union+ are not tested')) "$name : UnionStarter ReadmeEN.rtf has no old 'Union+ install untested' note"
    Check ($en.Contains('**No support:**')) "$name : README.md has the no-support note"
    Check ($ru -match '\*\*\u0411\u0435\u0437 \u043f\u043e\u0434\u0434\u0435\u0440\u0436\u043a\u0438:\*\*') "$name : README_RU.md has the no-support note (RU)"
    Check ($en -match '## Permissions') "$name : README.md has Permissions"
    Check ($ru -match '## \u0420\u0430\u0437\u0440\u0435\u0448\u0435\u043d\u0438\u044f') "$name : README_RU.md has the Permissions section (RU)"
    Check (([regex]::Matches($ru, '[\u0400-\u04FF]')).Count -gt 1000) "$name : README_RU.md is in Russian"
    Check ((Get-Content (Join-Path $rd 'CHANGELOG.md') -Raw).Contains($ver)) "$name : CHANGELOG mentions $ver"
    # --- sources
    $src = Join-Path $rd 'Source'
    Check (@(Get-ChildItem $src -Recurse -Filter CMakeLists.txt).Count -ge 1) "$name : Source has CMakeLists.txt"
    Check (@(Get-ChildItem $src -Recurse -Filter "Script_$name.cpp").Count -eq 1) "$name : Source has Script_$name.cpp"
    Check (@(Get-ChildItem $src -Recurse -Include *.dll, *.exe, *.obj, *.pdb).Count -eq 0) "$name : Source has no binaries"
    # --- manual install
    $dll = Join-Path $rd "Manual\scripts\Script_$name.dll"
    Check (Test-Path $dll) "$name : Manual\scripts\Script_$name.dll"
    if (Test-Path $dll) {
        $fv = (Get-Item $dll).VersionInfo.FileVersion
        Check (-not $fv -or $fv -eq $ver) "$name : DLL file version ($fv) = $ver"
        if ($GameDir) {
            foreach ($imp in Get-Imports $dll) {
                $ok = (Test-Path (Join-Path $GameDir $imp)) -or (Test-Path (Join-Path $env:WINDIR "SysWOW64\$imp"))
                Check $ok "$name : import $imp found in the game folder or Windows"
            }
        }
    }
    $manualTop = @(Get-ChildItem (Join-Path $rd 'Manual') | ForEach-Object Name)
    Check (@($manualTop | Where-Object { $_ -notin 'scripts', 'Ini', 'Data' }).Count -eq 0) "$name : Manual has only scripts\, Ini\, Data\ ($($manualTop -join ','))"
    # --- Union+ package
    # Union+\ mirrors the UnionStarter folder (since 2026-12-19): Mods\Script_<Name>, optional Scripts\<Name>.ini,
    # so one copy of its contents into "Union+ v1.8.2\" installs the package
    $upTop = @(Get-ChildItem (Join-Path $rd 'Union+') -ErrorAction SilentlyContinue | ForEach-Object Name)
    Check ($upTop -contains 'Mods' -and @($upTop | Where-Object { $_ -notin 'Mods', 'Scripts' }).Count -eq 0) "$name : Union+ has only Mods\ and Scripts\ ($($upTop -join ','))"
    $upMods = @(Get-ChildItem (Join-Path $rd 'Union+\Mods') -ErrorAction SilentlyContinue | ForEach-Object Name)
    Check ($upMods.Count -eq 1 -and $upMods[0] -eq "Script_$name") "$name : Union+\Mods holds only Script_$name ($($upMods -join ','))"
    $upScripts = @(Get-ChildItem (Join-Path $rd 'Union+\Scripts') -ErrorAction SilentlyContinue | ForEach-Object Name)
    Check (@($upScripts | Where-Object { $_ -ne "$name.ini" }).Count -eq 0) "$name : Union+\Scripts holds only $name.ini ($($upScripts -join ','))"
    Check ($en.Contains("``Mods\Script_$name``") -and -not $en.Contains("``Union+\Script_$name``")) "$name : README.md install steps use Union+\Mods\Script_$name"
    Check ($ru.Contains("``Mods\Script_$name``") -and -not $ru.Contains("``Union+\Script_$name``")) "$name : README_RU.md install steps use Union+\Mods\Script_$name"
    $up = Join-Path $rd "Union+\Mods\Script_$name"
    $modIni = Join-Path $up 'Mod.ini'
    Check (Test-Path $modIni) "$name : Union+ Mod.ini"
    if (Test-Path $modIni) {
        $mi = Get-Content $modIni
        Check ($mi[0] -eq '[Main]') "$name : Mod.ini starts with [Main]"
        Check (($mi -match '^Name=.+').Count -eq 1) "$name : Mod.ini Name="
        Check (($mi -match '^Category=.+').Count -eq 1) "$name : Mod.ini Category="
        Check (($mi -contains 'SafeInstallationRemoving=1')) "$name : Mod.ini SafeInstallationRemoving=1"
        $req = ($mi | Where-Object { $_ -match '^Required=' }) -replace '^Required=', ''
        if ($req -and $unionNames) {
            foreach ($r in $req -split ';') { Check ($unionNames -contains $r) "$name : Required '$r' is a mod name in Union+" }
        }
    }
    $sf = Join-Path $up 'ScriptFiles'
    Check (Test-Path (Join-Path $sf "scripts\Script_$name.dll")) "$name : Union+ ScriptFiles\scripts\Script_$name.dll"
    $sfTop = @(Get-ChildItem $sf -ErrorAction SilentlyContinue | ForEach-Object Name)
    Check (@($sfTop | Where-Object { $_ -notin 'scripts', 'Ini', 'Data' }).Count -eq 0) "$name : ScriptFiles has only scripts\, Ini\, Data\"
    if (Test-Path $dll) {
        $uDll = Join-Path $sf "scripts\Script_$name.dll"
        Check ((Test-Path $uDll) -and (Get-FileHash $dll).Hash -eq (Get-FileHash $uDll).Hash) "$name : Manual and Union+ DLL identical"
    }
    foreach ($l in 'RU', 'EN', 'DE', 'UK', 'PL') { Check (Test-Path (Join-Path $up "Readme\Readme$l.rtf")) "$name : Readme$l.rtf" }
    foreach ($rtf in Get-ChildItem $up -Recurse -Filter *.rtf -ErrorAction SilentlyContinue) {
        $t = [IO.File]::ReadAllText($rtf.FullName)
        Check ($t.StartsWith('{\rtf1') -and $t -notmatch '[^\x00-\x7F]') "$name : $($rtf.Name) is 7-bit RTF"
    }
    $tab = Join-Path $rd "Union+\Scripts\$name.ini"
    if (Test-Path $tab) {
        $bom = [IO.File]::ReadAllBytes($tab)[0..1]
        Check ($bom[0] -eq 0xFF -and $bom[1] -eq 0xFE) "$name : settings tab is UTF-16 LE with BOM"
        $tt = [IO.File]::ReadAllText($tab, [Text.Encoding]::Unicode)
        Check ($tt -notmatch '\{\{') "$name : settings tab has no placeholders"
        $ini = Get-ChildItem (Join-Path $sf 'Ini') -Filter "$name.ini" -ErrorAction SilentlyContinue
        if ($ini) {
            $keys = (Get-Content $ini.FullName | Where-Object { $_ -match '^[A-Za-z]+=' }) -replace '=.*', ''
            foreach ($k in ([regex]::Matches($tt, '(?m)^\[([A-Za-z]+)\]') | ForEach-Object { $_.Groups[1].Value } | Where-Object { $_ -ne 'Main' })) {
                Check ($keys -contains $k) "$name : settings tab key $k exists in $name.ini"
            }
        }
    }
    # --- checksums
    $sums = Get-Content (Join-Path $rd 'SHA256SUMS.txt')
    foreach ($line in $sums) {
        if ($line -notmatch '^([0-9a-f]{64})  (.+)$') { continue }
        $p = Join-Path $rd ($Matches[2].Replace('/', '\'))
        Check ((Test-Path $p) -and (Get-FileHash $p).Hash.ToLower() -eq $Matches[1]) "$name : checksum $($Matches[2])"
    }
    # --- zips
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    foreach ($z in "$rd.zip", "$rd-manual.zip") {
        Check (Test-Path $z) "$name : $(Split-Path $z -Leaf) exists"
        if (Test-Path $z) {
            $a = [IO.Compression.ZipFile]::OpenRead($z)
            try { Check (@($a.Entries | Where-Object { $_.FullName.Contains('\') }).Count -eq 0) "$name : $(Split-Path $z -Leaf) uses / in entry names" }
            finally { $a.Dispose() }
        }
    }
    Write-Host ("{0,-17} {1}" -f $name, $(if ($script:fails -eq $before) { 'ok' } else { "$($script:fails - $before) FAIL" }))
}
Write-Host "$script:checks checks, $script:fails FAIL"
exit $script:fails
