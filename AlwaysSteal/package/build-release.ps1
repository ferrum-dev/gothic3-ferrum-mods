<#
.SYNOPSIS
  Builds the AlwaysSteal release (folder + zips in ..\release). Build the DLL first:
  cmake --build ..\build --config Release
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File build-release.ps1
#>
param([string]$Author = 'ferrum.dev')
$tool = Join-Path $PSScriptRoot '..\..\tools\Build-ModRelease.ps1'                       # repository layout
if (-not (Test-Path $tool)) { $tool = Join-Path $PSScriptRoot '..\..\publish\repo-root\tools\Build-ModRelease.ps1' }
& $tool -Root (Join-Path $PSScriptRoot '..') -Name 'AlwaysSteal' -Author $Author `
    -Dll 'build\Release\Script_AlwaysSteal.dll' `
    -VersionFile 'Script_AlwaysSteal.cpp' -VersionPattern '// Script_AlwaysSteal ([0-9.]+)' `
    -CodeFiles @('Script_AlwaysSteal.cpp', 'AlwaysStealLogic.h') `
    -GameFiles @(, @('scripts\Script_AlwaysSteal.dll', 'build\Release\Script_AlwaysSteal.dll')) `
    -Sources @('*.cpp', '*.h', '*.ps1', 'CMakeLists.txt', 'tests\*.cpp', 'tests\*.ps1', 'tests\README.md',
               'package\*.ps1', 'package\*.ini', 'package\*.md', 'package\starter-readme\*.txt')
