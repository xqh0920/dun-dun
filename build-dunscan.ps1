<#
.SYNOPSIS
  用 w64devkit g++ 编译 C++ CLI 原型 dunscan.exe。

.DESCRIPTION
  - 无 Qt 依赖；只使用 Win32 + BCrypt(SHA-256) + std::filesystem
  - 输出 dups / space 两种命令，CSV 在 build 目录
  - 需要 w64devkit（或设置 DUN_GPP 指向 g++.exe）

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\build-dunscan.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$gpp = if ($env:DUN_GPP) {
    $env:DUN_GPP
} else {
    $cmd = Get-Command g++.exe -ErrorAction SilentlyContinue
    if ($cmd) { $cmd.Source }
    else { Join-Path $env:USERPROFILE 'w64devkit\w64devkit\bin\g++.exe' }
}
if (-not (Test-Path -LiteralPath $gpp)) {
    throw "找不到 g++: $gpp（先安装 w64devkit）"
}

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$build = Join-Path $here 'build'
if (-not (Test-Path -LiteralPath $build)) {
    New-Item -ItemType Directory -Path $build -Force | Out-Null
}

$gcc = Join-Path (Split-Path -Parent $gpp) 'gcc.exe'
$sqliteSrc = Join-Path $here 'third_party\sqlite\sqlite3.c'
$sqliteObj = Join-Path $build 'sqlite3.o'
if (-not (Test-Path -LiteralPath $sqliteSrc)) {
    throw "缺少 SQLite amalgamation: $sqliteSrc"
}

# SQLite 用 C 编译器；每次重编约 2 秒，保证与源码一致
& $gcc -O2 -c $sqliteSrc -o $sqliteObj `
    -DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_DEFAULT_MEMSTATUS=0
if ($LASTEXITCODE -ne 0) {
    throw "SQLite 编译失败，退出码 $LASTEXITCODE"
}

$out = Join-Path $build 'dunscan.exe'
& $gpp -std=c++20 -O2 -static -Wall -Wextra `
    -I (Join-Path $here 'third_party\sqlite') `
    -o $out `
    (Join-Path $here 'src\cli\dunscan.cpp') `
    $sqliteObj `
    -lbcrypt -lshell32 -lws2_32

if ($LASTEXITCODE -ne 0) {
    throw "g++ 编译失败，退出码 $LASTEXITCODE"
}

Write-Host ("构建完成: {0}" -f $out) -ForegroundColor Green
Write-Host "  .\build\dunscan.exe dups  <目录> [minSizeMB] [out.csv] [--db cache.db] [--threads N]"
Write-Host "  .\build\dunscan.exe index <目录1> [目录2 ...] [--db cache.db]"
Write-Host "  .\build\dunscan.exe space <目录> [top]       [out.csv]"
