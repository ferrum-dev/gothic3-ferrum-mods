<#
.SYNOPSIS
  Builds the StaleEntityGuard release (folder + zips in ..\release). Build the DLL first:
  cmake --build ..\build --config Release
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File build-release.ps1
#>
param([string]$Author = 'ferrum.dev')
$tool = Join-Path $PSScriptRoot '..\..\tools\Build-ModRelease.ps1'                       # repository layout
if (-not (Test-Path $tool)) { $tool = Join-Path $PSScriptRoot '..\..\publish\repo-root\tools\Build-ModRelease.ps1' }
& $tool -Root (Join-Path $PSScriptRoot '..') -Name 'StaleEntityGuard' -Author $Author `
    -Dll 'build\Release\Script_StaleEntityGuard.dll' `
    -VersionFile 'Script_StaleEntityGuard.cpp' -VersionPattern '// Script_StaleEntityGuard ([0-9.]+)' `
    -CodeFiles @('Script_StaleEntityGuard.cpp', 'StaleEntityGuardLogic.h', 'StaleEntityGuardProxyStub.h') `
    -GameFiles @(, @('scripts\Script_StaleEntityGuard.dll', 'build\Release\Script_StaleEntityGuard.dll')) `
    -Sources @('*.cpp', '*.h', 'CMakeLists.txt', 'tests\*.cpp', 'tests\README.md',
               'package\*.ps1', 'package\*.ini', 'package\*.md', 'package\starter-readme\*.txt')
