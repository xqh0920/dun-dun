<#
.SYNOPSIS
  用 Windows 自带 .NET Framework C# 编译器构建 DunScan.exe。

.DESCRIPTION
  本机没有安装 VS/MSVC/Qt；先用系统自带的 csc.exe 做一个可执行原型，
  验证 File ID / 哈希 / 空间地图算法。C++/Qt 版是正式目标。

  需要 .NET Framework 4.x（Windows 10/11 自带）。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\prototype\build.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$cscCandidates = @(
    (Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'),
    (Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe')
)
$csc = $cscCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $csc) {
    throw '找不到 csc.exe（需要 .NET Framework 4.x）'
}

$outDir = Join-Path $here 'bin'
if (-not (Test-Path -LiteralPath $outDir)) {
    New-Item -ItemType Directory -Path $outDir -Force | Out-Null
}

& $csc `
    /nologo `
    /target:exe `
    /platform:x64 `
    /optimize+ `
    /win32manifest:"$(Join-Path $here 'app.manifest')" `
    /out:"$(Join-Path $outDir 'DunScan.exe')" `
    "$(Join-Path $here 'DunScan.cs')"

if ($LASTEXITCODE -ne 0) {
    throw "csc 编译失败，退出码 $LASTEXITCODE"
}

Write-Host ("构建完成: {0}" -f (Join-Path $outDir 'DunScan.exe')) -ForegroundColor Green
Write-Host "用法: DunScan.exe dups <目录> [minSizeMB] [out.csv]"
Write-Host "      DunScan.exe space <目录> [top] [out.csv]"
