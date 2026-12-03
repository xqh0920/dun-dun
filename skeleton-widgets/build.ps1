<#
.SYNOPSIS
  用 Qt 6.5.3 (MinGW) + w64devkit 构建 DunDun 桌宠。

.DESCRIPTION
  本机没有 MSVC/Qt 6.8；实际可用的是：
    Qt 6.5.3 mingw_64  %USERPROFILE%\Qt\6.5.3\mingw_64
    w64devkit GCC 16   %USERPROFILE%\w64devkit\w64devkit\bin
  Qt Quick(qtdeclarative) 没下载成功，所以先用 Qt Widgets 实现桌宠壳。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\skeleton-widgets\build.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent $here
$qmake = if ($env:QT_QMAKE) {
    $env:QT_QMAKE
} else {
    $cmd = Get-Command qmake.exe -ErrorAction SilentlyContinue
    if ($cmd) { $cmd.Source }
    else { Join-Path $env:USERPROFILE 'Qt\6.5.3\mingw_64\bin\qmake.exe' }
}
$mingw = if ($env:DUN_MINGW_BIN) {
    $env:DUN_MINGW_BIN
} else {
    $cmd = Get-Command g++.exe -ErrorAction SilentlyContinue
    if ($cmd) { Split-Path -Parent $cmd.Source }
    else { Join-Path $env:USERPROFILE 'w64devkit\w64devkit\bin' }
}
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

$exe = Join-Path $build 'release\DunDun.exe'
$dist = Join-Path $here 'dist'
New-Item -ItemType Directory -Path $dist -Force | Out-Null

Copy-Item -LiteralPath $exe -Destination (Join-Path $dist 'DunDun.exe') -Force

$dunscan = Join-Path $root 'build\dunscan.exe'
if (Test-Path -LiteralPath $dunscan) {
    Copy-Item -LiteralPath $dunscan -Destination (Join-Path $dist 'dunscan.exe') -Force
} else {
    Write-Warning "没有找到 $dunscan；安装包会缺少 dunscan.exe"
}

$windeploy = Join-Path $qtBin 'windeployqt.exe'
$deployOk = $false
if (Test-Path -LiteralPath $windeploy) {
    & $windeploy (Join-Path $dist 'DunDun.exe') --no-translations --no-opengl-sw --no-compiler-runtime
    if ($LASTEXITCODE -eq 0) { $deployOk = $true }
}
if (-not $deployOk) {
    Write-Warning "windeployqt 未完成，改用手动复制 Qt 运行库"
    foreach ($dll in @('Qt6Core.dll','Qt6Gui.dll','Qt6Widgets.dll')) {
        $src = Join-Path $qtBin $dll
        if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src -Destination $dist -Force }
    }
    foreach ($sub in @('platforms','styles','imageformats')) {
        $src = Join-Path $qtBin $sub
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination $dist -Recurse -Force
        }
    }
}
foreach ($dll in @('libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll')) {
    $src = Join-Path $mingw $dll
    if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src -Destination $dist -Force }
}

Copy-Item -LiteralPath (Join-Path $here 'app.ico') -Destination $dist -Force
$assets = Join-Path $here 'assets\pet3d'
if (Test-Path -LiteralPath $assets) {
    $assetDest = Join-Path $dist 'assets\pet3d'
    if (Test-Path -LiteralPath $assetDest) {
        Remove-Item -LiteralPath $assetDest -Recurse -Force
    }
    New-Item -ItemType Directory -Path $assetDest -Force | Out-Null
    Copy-Item -Path (Join-Path $assets '*') -Destination $assetDest -Force
}
foreach ($name in @('README.txt','NOTICE.txt')) {
    $src = Join-Path $here $name
    if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src -Destination $dist -Force }
}
foreach ($name in @('LICENSE','PRIVACY.md','CODE_SIGNING_POLICY.md','CHANGELOG.md','THIRD_PARTY_NOTICES.md')) {
    $src = Join-Path $root $name
    if (Test-Path -LiteralPath $src) { Copy-Item -LiteralPath $src -Destination $dist -Force }
}

foreach ($toolScript in @('Ocr-Image.ps1','Extract-Text.ps1')) {
    $src = Join-Path $root "tools\$toolScript"
    if (Test-Path -LiteralPath $src) {
        $toolsDir = Join-Path $dist 'tools'
        New-Item -ItemType Directory -Path $toolsDir -Force | Out-Null
        Copy-Item -LiteralPath $src -Destination $toolsDir -Force
    }
}

Write-Host ("构建完成: {0}" -f $exe) -ForegroundColor Green
Write-Host ("便携目录: {0}" -f $dist) -ForegroundColor Green
Write-Host "运行（开发环境）:"
Write-Host ("  `$env:PATH='{0};{1};' + `$env:PATH" -f $mingw, $qtBin)
Write-Host ("  & '{0}'" -f (Join-Path $build 'release\DunDun.exe'))
