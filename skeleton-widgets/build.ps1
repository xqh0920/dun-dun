<#
.SYNOPSIS
  用 Qt 6.5.3 (MinGW) + w64devkit 构建 DunDun 桌宠。

.DESCRIPTION
  本机没有 MSVC/Qt 6.8；实际可用的是：
    Qt 6.5.3 mingw_64  C:\Users\18950\Qt\6.5.3\mingw_64
    w64devkit GCC 16   C:\Users\18950\w64devkit\w64devkit\bin
  Qt Quick(qtdeclarative) 没下载成功，所以先用 Qt Widgets 实现桌宠壳。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\skeleton-widgets\build.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$qmake = if ($env:QT_QMAKE) { $env:QT_QMAKE } else { 'C:\Users\18950\Qt\6.5.3\mingw_64\bin\qmake.exe' }
$mingw = if ($env:DUN_MINGW_BIN) { $env:DUN_MINGW_BIN } else { 'C:\Users\18950\w64devkit\w64devkit\bin' }
$qtBin = if ($env:QT_BIN) { $env:QT_BIN } else { Split-Path -Parent $qmake }

foreach ($p in @($qmake, (Join-Path $mingw 'g++.exe'), (Join-Path $mingw 'mingw32-make.exe'))) {
    if (-not (Test-Path -LiteralPath $p)) {
        throw "缺少工具: $p（见 README 的环境说明）"
    }
}

$env:PATH = $mingw + ';' + $qtBin + ';' + $env:PATH

$build = Join-Path $here 'build'
if (-not (Test-Path -LiteralPath $build)) {
    New-Item -ItemType Directory -Path $build -Force | Out-Null
}
Push-Location $build
try {
    & $qmake (Join-Path $here 'DunDun.pro') -spec win32-g++
    if ($LASTEXITCODE -ne 0) { throw "qmake 失败: $LASTEXITCODE" }

    & mingw32-make -j4
    if ($LASTEXITCODE -ne 0) { throw "make 失败: $LASTEXITCODE" }
}
finally {
    Pop-Location
}

Write-Host ("构建完成: {0}" -f (Join-Path $build 'release\DunDun.exe')) -ForegroundColor Green
Write-Host "运行（开发环境）:"
Write-Host ("  `$env:PATH='{0};{1};' + `$env:PATH" -f $mingw, $qtBin)
Write-Host ("  & '{0}'" -f (Join-Path $build 'release\DunDun.exe'))
