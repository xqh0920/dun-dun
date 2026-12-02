<#
.SYNOPSIS
  用 signtool 给 DunDun.exe / dunscan.exe / 安装包签名。

.DESCRIPTION
  需要：
    - Windows SDK 的 signtool.exe（或 PATH 里能找）
    - 代码签名证书（PFX 或本机证书存储里的 Thumbprint）
  没有证书时只打印说明，不改文件。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\installer\sign-release.ps1 `
    -PfxPath .\certs\codesign.pfx -PfxPassword '***'

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\installer\sign-release.ps1 `
    -Thumbprint 'ABCDEF...'
#>
[CmdletBinding(DefaultParameterSetName = 'Thumbprint')]
param(
    [Parameter(ParameterSetName = 'Pfx', Mandatory = $true)]
    [string]$PfxPath,
    [Parameter(ParameterSetName = 'Pfx', Mandatory = $true)]
    [string]$PfxPassword,

    [Parameter(ParameterSetName = 'Thumbprint', Mandatory = $true)]
    [string]$Thumbprint,

    [string]$TimestampUrl = 'http://timestamp.digicert.com'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)

function Find-SignTool {
    $cmd = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $kits = 'C:\Program Files (x86)\Windows Kits\10\bin'
    if (Test-Path $kits) {
        $found = Get-ChildItem $kits -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending | Select-Object -First 1
        if ($found) { return $found.FullName }
    }
    return $null
}

if ($PSCmdlet.ParameterSetName -eq 'Pfx') {
    Write-Warning "PFX 只适合旧证书/自签名；2023+ 公共 CA 通常要求硬件 token/HSM/云签名，请优先用 -Thumbprint 或证书商云签名工具。"
}

$signtool = Find-SignTool
if (-not $signtool) {
    Write-Host "找不到 signtool.exe。" -ForegroundColor Yellow
    Write-Host "安装 Windows SDK（只勾 Signing Tools）后重试；或把 signtool.exe 放到 PATH。"
    Write-Host "证书可以买 OV/EV 代码签名证书；自签名只能本机测试，SmartScreen 不认。"
    exit 2
}

$files = @(
    (Join-Path $root 'skeleton-widgets\dist\DunDun.exe'),
    (Join-Path $root 'skeleton-widgets\dist\dunscan.exe'),
    (Join-Path $root 'release\DunDun-Setup-0.1.exe')
)

foreach ($f in $files) {
    if (-not (Test-Path -LiteralPath $f)) { throw "缺少文件: $f" }
}

foreach ($f in $files) {
    Write-Host "签名: $f"
    if ($PSCmdlet.ParameterSetName -eq 'Pfx') {
        & $signtool sign /fd SHA256 /td SHA256 /tr $TimestampUrl `
            /f $PfxPath /p $PfxPassword $f
    } else {
        & $signtool sign /fd SHA256 /td SHA256 /tr $TimestampUrl `
            /sha1 $Thumbprint $f
    }
    if ($LASTEXITCODE -ne 0) { throw "签名失败: $f ($LASTEXITCODE)" }

    & $signtool verify /pa /v $f
    if ($LASTEXITCODE -ne 0) { throw "签名校验失败: $f" }
}

Write-Host "全部签名并校验通过。" -ForegroundColor Green
