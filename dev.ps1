<#
.SYNOPSIS
  本地开发：重新构建并启动 DunDun，不生成安装包。

.EXAMPLE
  .\dev.ps1

.EXAMPLE
  .\dev.ps1 -AppArgs --open-search

.EXAMPLE
  .\dev.ps1 -NoBuild
#>
[CmdletBinding()]
param(
    [switch]$NoBuild,
    [string[]]$AppArgs = @()
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildScript = Join-Path $root 'skeleton-widgets\build.ps1'
$exe = Join-Path $root 'skeleton-widgets\dist\DunDun.exe'
$powershell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'

Get-Process DunDun -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 300

if (-not $NoBuild) {
    Write-Host "构建中..." -ForegroundColor Cyan
    & $powershell -ExecutionPolicy Bypass -File $buildScript
    if ($LASTEXITCODE -ne 0) {
        throw "构建失败，退出码 $LASTEXITCODE"
    }
}

if (-not (Test-Path -LiteralPath $exe)) {
    throw "没有找到 $exe，先运行一次构建"
}

Write-Host "启动: $exe" -ForegroundColor Green
if ($AppArgs.Count -gt 0) {
    Write-Host ("参数: " + ($AppArgs -join ' ')) -ForegroundColor DarkGray
    Start-Process -FilePath $exe -ArgumentList $AppArgs | Out-Null
} else {
    Start-Process -FilePath $exe | Out-Null
}
