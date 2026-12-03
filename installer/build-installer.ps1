<#
.SYNOPSIS
  构建 NSIS 安装包 + 便携 ZIP。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\installer\build-installer.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = Split-Path -Parent $here
$makensis = if ($env:MAKENSIS) {
    $env:MAKENSIS
} else {
    $cmd = Get-Command makensis.exe -ErrorAction SilentlyContinue
    if ($cmd) { $cmd.Source }
    elseif (Test-Path 'C:\Program Files (x86)\NSIS\makensis.exe') { 'C:\Program Files (x86)\NSIS\makensis.exe' }
    else { 'C:\Program Files\NSIS\makensis.exe' }
}
$dist = Join-Path $root 'skeleton-widgets\dist'
$release = Join-Path $root 'release'

if (-not (Test-Path -LiteralPath $makensis)) {
    throw "找不到 makensis: $makensis（解压 NSIS 3.11 到该路径）"
}
if (-not (Test-Path -LiteralPath (Join-Path $dist 'DunDun.exe'))) {
    throw "dist 不完整，先构建并打包 skeleton-widgets/dist"
}

New-Item -ItemType Directory -Path $release -Force | Out-Null

Push-Location $root
try {
    & $makensis (Join-Path $here 'DunDun.nsi')
    if ($LASTEXITCODE -ne 0) { throw "makensis 失败: $LASTEXITCODE" }

    $zip = Join-Path $release 'DunDun-0.1-portable.zip'
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
    Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $zip -CompressionLevel Optimal

    $lines = Get-ChildItem $release -File -Filter 'DunDun-*' | Sort-Object Name | ForEach-Object {
        $hash = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLower()
        "$hash  $($_.Name)"
    }
    Set-Content -LiteralPath (Join-Path $release 'SHA256SUMS.txt') -Value $lines -Encoding ASCII
}
finally {
    Pop-Location
}

Get-ChildItem $release -Filter 'DunDun-*' | Select-Object Name, Length | Format-Table -AutoSize
Write-Host "完成：$release" -ForegroundColor Green
