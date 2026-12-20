<#
.SYNOPSIS
  Builds the DialogHotkeys release folder and zip from the built DLL and the texts in this folder.

.DESCRIPTION
  Output: ..\release\DialogHotkeys-<version>\ and ..\release\DialogHotkeys-<version>.zip
    Union+\Mods\Script_DialogHotkeys\   UnionStarter mod package (Mod.ini, ScriptFiles, Readme, ModInfo)
    Union+\Scripts\DialogHotkeys.ini  optional UnionStarter settings tab (UTF-16 LE with BOM)
    Manual\                      files for a manual install (scripts\, Ini\)
    Source\                      full source code (mod, diag, tests, package)
    README*.md, DEVELOPMENT*.md, CHANGELOG.md, LICENSE, THIRD-PARTY-NOTICES.txt, SHA256SUMS.txt
  An existing output of the same version is moved to ..\..\backup\ first (never deleted).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File build-release.ps1 
#>
param(
    [string]$Author = 'ferrum.dev',
    [string]$SdkLicense = (Join-Path $PSScriptRoot '..\..\EscEndDialog\gothic3sdk\COPYING')
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path          # G3-setup\DialogHotkeys
$pkg = $PSScriptRoot
$dll = Join-Path $root 'mod\build\Release\Script_DialogHotkeys.dll'

$verH = Get-Content (Join-Path $root 'mod\Version.h') -Raw
if ($verH -notmatch 'DH_VERSION_STRING "([0-9.]+)"') { throw 'version not found in Version.h' }
$version = $Matches[1]
if (-not (Test-Path $dll)) { throw "build the mod first: $dll" }
$dllVer = (Get-Item $dll).VersionInfo.FileVersion
if ($dllVer -ne $version) { throw "DLL version $dllVer does not match Version.h $version - rebuild" }
if ($Author -eq 'YOUR_NAME') { Write-Warning 'Author not set: texts will say YOUR_NAME (use -Author "nick")' }
$date = Get-Date -Format 'yyyyMMdd'

$out = Join-Path $root "release\DialogHotkeys-$version"
$zip = "$out.zip"
$backup = Join-Path $root '..\backup'
foreach ($p in $out, $zip, "$out-manual.zip") {
    if (Test-Path $p) {
        $dest = Join-Path $backup ("{0}.{1}" -f (Split-Path $p -Leaf), (Get-Date -Format 'yyyyMMdd_HHmmss'))
        Move-Item $p $dest
        Write-Host "old output moved to $dest"
    }
}

function Expand-Template([string]$text) {
    $text.Replace('{{VERSION}}', $version).Replace('{{AUTHOR}}', $Author).Replace('{{DATE}}', $date)
}
function Write-Utf8([string]$path, [string]$text) {
    New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
    [IO.File]::WriteAllText($path, $text.Replace("`r`n", "`n").Replace("`n", "`r`n"), (New-Object Text.UTF8Encoding($false)))
}
function Write-Ascii([string]$path, [string]$text) {
    New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
    [IO.File]::WriteAllText($path, $text.Replace("`r`n", "`n").Replace("`n", "`r`n"), [Text.Encoding]::ASCII)
}
function Copy-To([string]$src, [string]$dst) {
    New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
    Copy-Item $src $dst
}

# Plain text / light Markdown -> RTF. Non-ASCII characters as \uN? so any code page shows them.
function ConvertTo-Rtf([string]$text) {
    function Esc([string]$s) {
        $sb = New-Object Text.StringBuilder
        foreach ($ch in $s.ToCharArray()) {
            $c = [int]$ch
            if ($ch -eq '\' -or $ch -eq '{' -or $ch -eq '}') { [void]$sb.Append('\').Append($ch) }
            elseif ($c -gt 127) { $v = if ($c -gt 32767) { $c - 65536 } else { $c }; [void]$sb.Append("\u${v}?") }
            else { [void]$sb.Append($ch) }
        }
        $sb.ToString()
    }
    $body = New-Object Text.StringBuilder
    $inCode = $false
    foreach ($raw in ($text -replace "`r", '') -split "`n") {
        $line = $raw
        if ($line -match '^```') { $inCode = -not $inCode; continue }
        if ($inCode) { [void]$body.Append('\f1\fs18 ' + (Esc $line) + '\f0\fs20\par' + "`n"); continue }
        if ($line -match '^\|[-| ]+\|$') { continue }                               # table separator
        $line = $line -replace '\*\*', '' -replace '`', '' -replace '\[([^\]]+)\]\([^)]+\)', '$1'
        if ($line -match '^\|(.*)\|$') { $line = ($Matches[1] -split '\|' | ForEach-Object { $_.Trim() }) -join '  |  ' }
        if ($line -match '^# (.*)') { [void]$body.Append('\qc\b\fs28 ' + (Esc $Matches[1]) + '\b0\fs20\par\ql' + "`n"); continue }
        if ($line -match '^#{2,3} (.*)') { [void]$body.Append('\par\b\fs22 ' + (Esc $Matches[1]) + '\b0\fs20\par' + "`n"); continue }
        if ($line -match '^\s*[-*] (.*)') { [void]$body.Append('\bullet  ' + (Esc $Matches[1]) + '\par' + "`n"); continue }
        if ($line -match '^\*(.*)\*$') { [void]$body.Append('\i ' + (Esc $Matches[1]) + '\i0\par' + "`n"); continue }
        [void]$body.Append((Esc $line) + '\par' + "`n")
    }
    "{\rtf1\ansi\ansicpg1252\deff0{\fonttbl{\f0\fswiss\fcharset0 Arial;}{\f1\fmodern\fcharset0 Consolas;}}`n\viewkind4\uc1\pard\f0\fs20`n" + $body.ToString() + '}'
}

# Launcher description in the layout of Union Starter's own Readme*.rtf (e.g. Z_EasyPaladin): empty line, red bold
# centered title (Arial 14), green bold language line (Calibri), bold label + value (Comic Sans), description,
# author line (bold italic label, bold red underlined name). Blank lines are real empty paragraphs, as in those files. Input: starter-readme\<lang>.txt after template expansion: "# Title", optional "**Label:** value",
# body lines, last line "**Author:**  name".
function ConvertTo-StarterRtf([string]$text) {
    function Esc([string]$s) {
        $sb = New-Object Text.StringBuilder
        foreach ($ch in $s.ToCharArray()) {
            $c = [int]$ch
            if ($ch -eq '\' -or $ch -eq '{' -or $ch -eq '}') { [void]$sb.Append('\').Append($ch) }
            elseif ($c -gt 127) { $v = if ($c -gt 32767) { $c - 65536 } else { $c }; [void]$sb.Append("\u${v}?") }
            else { [void]$sb.Append($ch) }
        }
        $sb.ToString()
    }
    $pl = '\pard\plain\ql\li0\ri0\widctlpar '      # left paragraph
    $pc = '\pard\plain\qc\li0\ri0\widctlpar '      # centered
    $lines = @(($text -replace "`r", '') -split "`n" | Where-Object { $_.Trim() -ne '' })
    $title = $lines[0] -replace '^#\s*', ''
    $b = New-Object Text.StringBuilder
    [void]$b.Append($pl + '\b\f1\fs24\cf1\par' + "`n")                                       # empty line above the title
    [void]$b.Append($pc + '\b\f1\fs28\cf1 ' + (Esc $title) + '\par' + "`n")
    [void]$b.Append($pl + '\b\f39\fs20\cf2 RU EN GE PO\par' + "`n")
    for ($i = 1; $i -lt $lines.Count; $i++) {
        $line = $lines[$i].Trim()
        $isLast = ($i -eq $lines.Count - 1)
        [void]$b.Append($pl + '\f42\fs20\par' + "`n")                                         # empty line between blocks
        if ($line -match '^\*\*(.+?)\*\*\s*(.*)$') {
            $label = $Matches[1]; $val = $Matches[2]
            if ($isLast) {
                [void]$b.Append($pl + '\b\i\f41\fs20 ' + (Esc $label) + '\b0\i0   \b\f42\ul\cf1 ' + (Esc $val) + '\ulnone\cf0\b0\par' + "`n")
            } else {
                [void]$b.Append($pl + '\b\f42\fs20 ' + (Esc $label) + '\b0   \f42 ' + (Esc $val) + '\par' + "`n")
            }
        } else {
            [void]$b.Append($pl + '\f42\fs20 ' + (Esc $line) + '\par' + "`n")
        }
    }
    "{\rtf1\ansi\ansicpg1252\uc1\deff0\deflang1049{\fonttbl{\f0\froman\fcharset0 Times New Roman;}{\f1\fswiss\fcharset0 Arial;}{\f39\fswiss\fcharset0 Calibri;}{\f41\fswiss\fcharset0 Arial CYR;}{\f42\fscript\fcharset0 Comic Sans MS;}}`n{\colortbl;\red255\green0\blue0;\red0\green176\blue80;}`n\viewkind4\fs20`n" + $b.ToString() + '}'
}

# ---------- Union+ package ----------
$up = Join-Path $out 'Union+\Mods\Script_DialogHotkeys'
Write-Ascii (Join-Path $up 'Mod.ini') (Get-Content (Join-Path $pkg 'Mod.ini') -Raw)
Copy-To $dll (Join-Path $up 'ScriptFiles\scripts\Script_DialogHotkeys.dll')
Write-Ascii (Join-Path $up 'ScriptFiles\Ini\DialogHotkeys.ini') (Get-Content (Join-Path $pkg 'DialogHotkeys.ini') -Raw)
foreach ($lang in 'RU', 'EN', 'DE', 'UK', 'PL') {
    $t = Expand-Template ([IO.File]::ReadAllText((Join-Path $pkg "starter-readme\$lang.txt"), [Text.Encoding]::UTF8))
    Write-Ascii (Join-Path $up "Readme\Readme$lang.rtf") (ConvertTo-StarterRtf $t)
}
Copy-Item (Join-Path $up 'Readme\ReadmeEN.rtf') (Join-Path $up 'Readme\Readme.rtf')
foreach ($pair in @(@('RU', 'README_RU.md'), @('EN', 'README.md'))) {
    $t = Expand-Template ([IO.File]::ReadAllText((Join-Path $pkg $pair[1]), [Text.Encoding]::UTF8))
    Write-Ascii (Join-Path $up "ModInfo\ModInfo$($pair[0]).rtf") (ConvertTo-Rtf $t)
}
# UnionStarter settings tab: UTF-16 LE with BOM (required for Cyrillic)
$tab = Expand-Template ([IO.File]::ReadAllText((Join-Path $pkg 'StarterTab.ini'), [Text.Encoding]::UTF8))
$tabPath = Join-Path $out 'Union+\Scripts\DialogHotkeys.ini'
New-Item -ItemType Directory -Force (Split-Path $tabPath) | Out-Null
[IO.File]::WriteAllText($tabPath, $tab.Replace("`r`n", "`n").Replace("`n", "`r`n"), (New-Object Text.UnicodeEncoding($false, $true)))

# ---------- manual install ----------
Copy-To $dll (Join-Path $out 'Manual\scripts\Script_DialogHotkeys.dll')
Write-Ascii (Join-Path $out 'Manual\Ini\DialogHotkeys.ini') (Get-Content (Join-Path $pkg 'DialogHotkeys.ini') -Raw)

# ---------- documents ----------
foreach ($f in 'README.md', 'README_RU.md', 'DEVELOPMENT.md', 'DEVELOPMENT_RU.md', 'CHANGELOG.md', 'THIRD-PARTY-NOTICES.txt') {
    Write-Utf8 (Join-Path $out $f) (Expand-Template ([IO.File]::ReadAllText((Join-Path $pkg $f), [Text.Encoding]::UTF8)))
}
if (-not (Test-Path $SdkLicense)) { throw "GPL text not found: $SdkLicense" }
Copy-To $SdkLicense (Join-Path $out 'LICENSE')

# ---------- source ----------
$srcOut = Join-Path $out 'Source'
$sources = @(
    'mod\Script_DialogHotkeys.cpp', 'mod\DialogHotkeysLogic.h','mod\Version.h', 'mod\Script_DialogHotkeys.rc', 'mod\CMakeLists.txt',
    'diag\Script_DialogHotkeysDiag.cpp', 'diag\CMakeLists.txt',
    'tests\DialogHotkeysLogicTest.cpp', 'tests\Test-DialogHotkeys.ps1', 'tests\README.md',
    'package\build-release.ps1', 'package\Mod.ini', 'package\DialogHotkeys.ini', 'package\StarterTab.ini',
    'package\README.md', 'package\README_RU.md', 'package\DEVELOPMENT.md', 'package\DEVELOPMENT_RU.md',
    'package\CHANGELOG.md', 'package\THIRD-PARTY-NOTICES.txt',
    'package\starter-readme\RU.txt', 'package\starter-readme\EN.txt', 'package\starter-readme\DE.txt',
    'package\starter-readme\UK.txt', 'package\starter-readme\PL.txt'
)
foreach ($s in $sources) { Copy-To (Join-Path $root $s) (Join-Path $srcOut $s) }
# shared menu interface (one copy in EscEndDialog\mod while developing); Source gets its own copy, which
# mod\CMakeLists.txt then prefers, so the released source builds without the EscEndDialog folder
$menuApi = Join-Path $root '..\EscEndDialog\mod\ScriptsMenuApi.h'
if (-not (Test-Path $menuApi)) { throw "ScriptsMenuApi.h not found: $menuApi" }
Copy-To $menuApi (Join-Path $srcOut 'mod\ScriptsMenuApi.h')

# Zip with forward slashes (PowerShell 5.1 Compress-Archive writes "dir\file" entry names, which breaks
# unpacking on Linux/macOS and in some mod managers). $base = folder inside the zip ('' = files at the root).
function New-ReleaseZip([string]$srcDir, [string]$zipPath, [string]$base = '') {
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    if (Test-Path $zipPath) { Remove-Item $zipPath }
    $z = [IO.Compression.ZipFile]::Open($zipPath, [IO.Compression.ZipArchiveMode]::Create)
    try {
        $full = (Resolve-Path $srcDir).Path.TrimEnd('\')
        Get-ChildItem $full -Recurse -File | Sort-Object FullName | ForEach-Object {
            $rel = $_.FullName.Substring($full.Length + 1).Replace('\', '/')
            if ($base) { $rel = "$base/$rel" }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $_.FullName, $rel, [IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $z.Dispose() }
}

# ---------- checksums + zip ----------
$sums = Get-ChildItem $out -Recurse -File | Sort-Object FullName | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.FullName.Substring($out.Length + 1).Replace('\', '/')
}
Write-Ascii (Join-Path $out 'SHA256SUMS.txt') (($sums -join "`n") + "`n")
New-ReleaseZip $out $zip
# Second archive for Nexus / Vortex / manual install: only scripts\ and Ini\, unpacked into the game folder.
$zipManual = "$out-manual.zip"
New-ReleaseZip (Join-Path $out 'Manual') $zipManual
Write-Host ("release: {0}`nzip:     {1} ({2:N0} bytes)`nmanual:  {4} ({5:N0} bytes)`nfiles:   {3}" -f $out, $zip, (Get-Item $zip).Length, (Get-ChildItem $out -Recurse -File).Count, $zipManual, (Get-Item $zipManual).Length)
