<#
.SYNOPSIS
  Builds the release folder and zips of one mod. Called by <Mod>\package\build-release.ps1, which passes the
  mod's own file lists. The built DLL must already exist (cmake --build ... --config Release).

.DESCRIPTION
  Output: <Mod>\release\<Name>-<version>\ , <Name>-<version>.zip and <Name>-<version>-manual.zip
    Union+\Mods\Script_<Name>\   UnionStarter mod package (Mod.ini, ScriptFiles, Readme, ModInfo)
    Union+\Scripts\<Name>.ini    optional UnionStarter settings tab (UTF-16 LE with BOM), if the mod has one
                                 Union+\ mirrors the UnionStarter folder: one copy of its contents installs both.
    Manual\                      files for a manual install, laid out like the game folder
    Source\                      full source code of the mod
    README*.md, CHANGELOG.md, LICENSE, THIRD-PARTY-NOTICES.txt, SHA256SUMS.txt
  The -manual.zip holds only the contents of Manual\ (unpack into the game folder; for Nexus / Vortex).
  An existing output of the same version is moved to <G3-setup>\backup\ (or <Mod>\release\old\) first, never deleted.
#>
param(
    [Parameter(Mandatory)][string]$Root,             # mod folder (the one with package\)
    [Parameter(Mandatory)][string]$Name,             # e.g. QuestMarkers -> Script_QuestMarkers, Union+ folder name
    [Parameter(Mandatory)][string]$Dll,              # built DLL, relative to $Root
    [Parameter(Mandatory)][string]$VersionFile,      # relative to $Root
    [Parameter(Mandatory)][string]$VersionPattern,   # regex with one group = version
    [object[]]$GameFiles = @(),                      # pairs @(target in game folder, source relative to $Root);
                                                     # a target ending in \ takes every file of a wildcard source
    [string[]]$Sources = @(),                        # source files for Source\, relative to $Root (wildcards ok)
    [string[]]$CodeFiles = @(),                      # files the DLL is built from (date check when it has no version)
    [string]$StarterTab = '',                        # package\StarterTab.ini or ''
    [switch]$MenuApi,                                # add EscEndDialog\mod\ScriptsMenuApi.h to Source\mod\
    [string]$Author = 'ferrum.dev'
)

$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path $Root).Path
$pkg = Join-Path $Root 'package'
$dllPath = Join-Path $Root $Dll
$tools = $PSScriptRoot

# ---------- version ----------
$verText = Get-Content (Join-Path $Root $VersionFile) -Raw
if ($verText -notmatch $VersionPattern) { throw "version not found in $VersionFile" }
$version = $Matches[1]
if (-not (Test-Path $dllPath)) { throw "build the mod first: $dllPath" }
$dllVer = (Get-Item $dllPath).VersionInfo.FileVersion
if ($dllVer) {
    if ($dllVer -ne $version) { throw "DLL version $dllVer does not match $VersionFile $version - rebuild" }
} else {
    # no version resource: the DLL must be newer than every file it is built from
    $dllTime = (Get-Item $dllPath).LastWriteTimeUtc
    foreach ($c in $CodeFiles) {
        $f = Get-Item (Join-Path $Root $c)
        if ($f.LastWriteTimeUtc -gt $dllTime) { throw "$c is newer than the DLL - rebuild" }
    }
}
$date = Get-Date -Format 'yyyyMMdd'

$relDir = Join-Path $Root 'release'
$out = Join-Path $relDir "$Name-$version"
$zip = "$out.zip"
$zipManual = "$out-manual.zip"
$backup = Join-Path $Root '..\backup'
if (-not (Test-Path $backup)) { $backup = Join-Path $relDir 'old' }
foreach ($p in $out, $zip, $zipManual) {
    if (Test-Path $p) {
        New-Item -ItemType Directory -Force $backup | Out-Null
        $dest = Join-Path $backup ('{0}.{1}' -f (Split-Path $p -Leaf), (Get-Date -Format 'yyyyMMdd_HHmmss'))
        Move-Item $p $dest
        Write-Host "old output moved to $dest"
    }
}

# ---------- helpers ----------
function Expand-Template([string]$text) {
    $text.Replace('{{VERSION}}', $version).Replace('{{AUTHOR}}', $Author).Replace('{{DATE}}', $date).Replace('{{NAME}}', $Name)
}
function Read-Utf8([string]$path) { [IO.File]::ReadAllText($path, [Text.Encoding]::UTF8) }
function Write-Text([string]$path, [string]$text, [Text.Encoding]$enc) {
    New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
    [IO.File]::WriteAllText($path, $text.Replace("`r`n", "`n").Replace("`n", "`r`n"), $enc)
}
$utf8 = New-Object Text.UTF8Encoding($false)
function Copy-To([string]$src, [string]$dst) {
    New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
    Copy-Item $src $dst
}
# game files: list of @(target, absolute source)
function Get-GameFileList {
    foreach ($pair in $GameFiles) {
        $target = $pair[0]; $src = Join-Path $Root $pair[1]
        $items = @(Get-ChildItem $src -File)
        if (-not $items) { throw "game file missing: $src" }
        foreach ($it in $items) {
            if ($target.EndsWith('\')) { , @(($target + $it.Name), $it.FullName) }
            else { , @($target, $it.FullName) }
        }
    }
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
        if ($line -match '^\|[-| ]+\|$') { continue }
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

$gameList = @(Get-GameFileList)
if (-not ($gameList | Where-Object { $_[0] -eq "scripts\Script_$Name.dll" })) { throw "GameFiles must contain scripts\Script_$Name.dll" }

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
$up = Join-Path $out "Union+\Mods\Script_$Name"
Write-Text (Join-Path $up 'Mod.ini') (Get-Content (Join-Path $pkg 'Mod.ini') -Raw) ([Text.Encoding]::ASCII)
foreach ($g in $gameList) { Copy-To $g[1] (Join-Path $up ('ScriptFiles\' + $g[0])) }
foreach ($lang in 'RU', 'EN', 'DE', 'UK', 'PL') {
    $t = Expand-Template (Read-Utf8 (Join-Path $pkg "starter-readme\$lang.txt"))
    Write-Text (Join-Path $up "Readme\Readme$lang.rtf") (ConvertTo-StarterRtf $t) ([Text.Encoding]::ASCII)
}
Copy-Item (Join-Path $up 'Readme\ReadmeEN.rtf') (Join-Path $up 'Readme\Readme.rtf')
foreach ($pair in @(@('RU', 'README_RU.md'), @('EN', 'README.md'))) {
    $t = Expand-Template (Read-Utf8 (Join-Path $pkg $pair[1]))
    Write-Text (Join-Path $up "ModInfo\ModInfo$($pair[0]).rtf") (ConvertTo-Rtf $t) ([Text.Encoding]::ASCII)
}
if ($StarterTab) {
    # UnionStarter settings tab: UTF-16 LE with BOM (required for Cyrillic)
    $tab = Expand-Template (Read-Utf8 (Join-Path $Root $StarterTab))
    Write-Text (Join-Path $out "Union+\Scripts\$Name.ini") $tab (New-Object Text.UnicodeEncoding($false, $true))
}

# ---------- manual install ----------
foreach ($g in $gameList) { Copy-To $g[1] (Join-Path $out ('Manual\' + $g[0])) }

# ---------- documents ----------
foreach ($f in 'README.md', 'README_RU.md', 'CHANGELOG.md') {
    Write-Text (Join-Path $out $f) (Expand-Template (Read-Utf8 (Join-Path $pkg $f))) $utf8
}
$notices = Join-Path $pkg 'THIRD-PARTY-NOTICES.txt'
if (-not (Test-Path $notices)) { $notices = Join-Path $tools 'THIRD-PARTY-NOTICES.template.txt' }
Write-Text (Join-Path $out 'THIRD-PARTY-NOTICES.txt') (Expand-Template (Read-Utf8 $notices)) $utf8
$gpl = Join-Path $Root '..\EscEndDialog\gothic3sdk\COPYING'
if (-not (Test-Path $gpl)) { $gpl = Join-Path $tools '..\LICENSE' }
if (-not (Test-Path $gpl)) { throw 'GPL text not found (run tools\get-sdk.ps1)' }
Copy-To $gpl (Join-Path $out 'LICENSE')

# ---------- source ----------
$srcOut = Join-Path $out 'Source'
foreach ($s in $Sources) {
    $items = @(Get-ChildItem (Join-Path $Root $s) -File)
    if (-not $items) { throw "source missing: $s" }
    foreach ($it in $items) { Copy-To $it.FullName (Join-Path $srcOut $it.FullName.Substring($Root.Length + 1)) }
}
if ($MenuApi) {
    $menuApiPath = Join-Path $Root '..\EscEndDialog\mod\ScriptsMenuApi.h'
    if (-not (Test-Path $menuApiPath)) { throw "ScriptsMenuApi.h not found: $menuApiPath" }
    Copy-To $menuApiPath (Join-Path $srcOut 'mod\ScriptsMenuApi.h')
}

# Zip with forward slashes (PowerShell 5.1 Compress-Archive writes "dir\file" entry names).
function New-ReleaseZip([string]$srcDir, [string]$zipPath) {
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    if (Test-Path $zipPath) { Remove-Item $zipPath }
    $z = [IO.Compression.ZipFile]::Open($zipPath, [IO.Compression.ZipArchiveMode]::Create)
    try {
        $full = (Resolve-Path $srcDir).Path.TrimEnd('\')
        Get-ChildItem $full -Recurse -File | Sort-Object FullName | ForEach-Object {
            $rel = $_.FullName.Substring($full.Length + 1).Replace('\', '/')
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $_.FullName, $rel, [IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $z.Dispose() }
}

# ---------- checksums + zips ----------
$sums = Get-ChildItem $out -Recurse -File | Sort-Object FullName | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.FullName.Substring($out.Length + 1).Replace('\', '/')
}
Write-Text (Join-Path $out 'SHA256SUMS.txt') (($sums -join "`n") + "`n") ([Text.Encoding]::ASCII)
New-ReleaseZip $out $zip
New-ReleaseZip (Join-Path $out 'Manual') $zipManual
Write-Host ("release: {0}`nzip:     {1} ({2:N0} bytes)`nmanual:  {3} ({4:N0} bytes)`nfiles:   {5}" -f $out, $zip, (Get-Item $zip).Length, $zipManual, (Get-Item $zipManual).Length, (Get-ChildItem $out -Recurse -File).Count)
