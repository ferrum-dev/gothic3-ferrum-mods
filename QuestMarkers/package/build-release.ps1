<#
.SYNOPSIS
  Builds the QuestMarkers release (folder + zips in ..\release). Build the single release DLL first:
  cmake --build ..\mod\build --config Release --target Script_QuestMarkers
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File build-release.ps1
#>
param([string]$Author = 'ferrum.dev')
$tool = Join-Path $PSScriptRoot '..\..\tools\Build-ModRelease.ps1'                       # repository layout
if (-not (Test-Path $tool)) { $tool = Join-Path $PSScriptRoot '..\..\publish\repo-root\tools\Build-ModRelease.ps1' }
& $tool -Root (Join-Path $PSScriptRoot '..') -Name 'QuestMarkers' -Author $Author `
    -Dll 'mod\build\Release\Script_QuestMarkers.dll' `
    -VersionFile 'mod\Script_QuestMarkers.cpp' -VersionPattern '#define QM_VERSION "([0-9.]+)"' `
    -CodeFiles @('mod\Script_QuestMarkers.cpp', 'mod\QuestMarkersLogic.h') `
    -GameFiles @(@('scripts\Script_QuestMarkers.dll', 'mod\build\Release\Script_QuestMarkers.dll'),
                 @('Ini\QuestMarkers.ini', 'package\QuestMarkers.ini'),
                 @('Data\_compiledImage\QuestMarkers\', 'mod\images\*.png')) `
    -StarterTab 'package\StarterTab.ini' `
    -Sources @('mod\Script_QuestMarkers.cpp', 'mod\QuestMarkersLogic.h', 'mod\QuestMarkersLoader.cpp',
               'mod\CMakeLists.txt', 'mod\make_icons.py', 'mod\images\*.png', 'mod\tests\*.cpp', 'mod\tests\*.py',
               'package\*.ps1', 'package\*.ini', 'package\*.md', 'package\starter-readme\*.txt')
