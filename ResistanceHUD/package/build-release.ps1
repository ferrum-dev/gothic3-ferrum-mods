<#
.SYNOPSIS
  Builds the ResistanceHUD release (folder + zips in ..\release). Build the DLL first:
  cmake --build ..\mod\build --config Release
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File build-release.ps1
#>
param([string]$Author = 'ferrum.dev')
$tool = Join-Path $PSScriptRoot '..\..\tools\Build-ModRelease.ps1'                       # repository layout
if (-not (Test-Path $tool)) { $tool = Join-Path $PSScriptRoot '..\..\publish\repo-root\tools\Build-ModRelease.ps1' }
& $tool -Root (Join-Path $PSScriptRoot '..') -Name 'ResistanceHUD' -Author $Author `
    -Dll 'mod\build\Release\Script_ResistanceHUD.dll' `
    -VersionFile 'mod\Version.h' -VersionPattern 'RH_VERSION_STRING "([0-9.]+)"' `
    -GameFiles @(@('scripts\Script_ResistanceHUD.dll', 'mod\build\Release\Script_ResistanceHUD.dll'),
                 @('Ini\ResistanceHUD.ini', 'package\ResistanceHUD.ini')) `
    -StarterTab 'package\StarterTab.ini' -MenuApi `
    -Sources @('mod\*.cpp', 'mod\*.h', 'mod\*.rc', 'mod\CMakeLists.txt', 'tests\*.cpp', 'tests\README.md',
               'package\*.ps1', 'package\*.ini', 'package\*.md', 'package\starter-readme\*.txt')
