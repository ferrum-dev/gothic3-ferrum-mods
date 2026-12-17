<#
.SYNOPSIS
  Builds the ItemMapCPFix release (folder + zips in ..\release). Build the DLL first:
  cmake --build ..\build --config Release
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File build-release.ps1
#>
param([string]$Author = 'ferrum.dev')
$tool = Join-Path $PSScriptRoot '..\..\tools\Build-ModRelease.ps1'                       # repository layout
if (-not (Test-Path $tool)) { $tool = Join-Path $PSScriptRoot '..\..\publish\repo-root\tools\Build-ModRelease.ps1' }
& $tool -Root (Join-Path $PSScriptRoot '..') -Name 'ItemMapCPFix' -Author $Author `
    -Dll 'build\Release\Script_ItemMapCPFix.dll' `
    -VersionFile 'Script_ItemMapCPFix.cpp' -VersionPattern '// Script_ItemMapCPFix ([0-9.]+)' `
    -CodeFiles @('Script_ItemMapCPFix.cpp', 'ItemMapCPFixLogic.h') `
    -GameFiles @(, @('scripts\Script_ItemMapCPFix.dll', 'build\Release\Script_ItemMapCPFix.dll')) `
    -Sources @('*.cpp', '*.h', 'tests\*.cpp', 'CMakeLists.txt', 'tests\*.ps1', 'tests\README.md',
               'package\*.ps1', 'package\*.ini', 'package\*.md', 'package\starter-readme\*.txt')
