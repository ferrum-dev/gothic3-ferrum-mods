<#
.SYNOPSIS
  Downloads the Gothic 3 SDK (georgeto/gothic3sdk) at the commit both mods were built and tested with.
  Target: EscEndDialog\gothic3sdk (the default G3SDK_DIR of both CMake projects).
#>
$ErrorActionPreference = 'Stop'
$commit = '90bfd344de4510dda7ac9da7461cc7f1eac911f7'
$dir = Join-Path $PSScriptRoot '..\EscEndDialog\gothic3sdk'
if (-not (Test-Path $dir)) {
    git clone https://github.com/georgeto/gothic3sdk $dir
}
git -C $dir fetch --quiet origin $commit
git -C $dir checkout --quiet $commit
Write-Host "gothic3sdk at $commit in $((Resolve-Path $dir).Path)"
