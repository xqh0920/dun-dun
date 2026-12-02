<#
.SYNOPSIS
  为个人使用创建自签名代码签名证书，并签名 DunDun.exe / dunscan.exe / 安装包。

.DESCRIPTION
  - 证书建在 CurrentUser\My（不需要管理员）；
  - -Trust 会把证书加入当前用户的“受信任根”和“受信任发布者”，仅建议自己的机器；
  - 自签名不能用于公开分发；SmartScreen 仍可能提示，因为自签名没有发布者信誉；
  - 默认不导出私钥；确需备份时用 -ExportPfx。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\tools\SelfSign.ps1 -Trust

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\tools\SelfSign.ps1 -ExportPfx -PfxPassword '***'
#>
[CmdletBinding()]
param(
    [string]$Subject = 'CN=DunDun Personal Code Signing',
    [switch]$Trust,
    [switch]$ExportPfx,
    [string]$PfxPassword,
    [string]$TimestampUrl,
    [string[]]$Files
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$certDir = Join-Path $root 'certs'
New-Item -ItemType Directory -Path $certDir -Force | Out-Null

$cert = Get-ChildItem Cert:\CurrentUser\My |
    Where-Object { $_.Subject -eq $Subject -and $_.HasPrivateKey } |
    Sort-Object NotAfter -Descending |
    Select-Object -First 1

if (-not $cert) {
    Write-Host "创建自签名代码签名证书: $Subject" -ForegroundColor Cyan
    $cert = New-SelfSignedCertificate `
        -Type CodeSigningCert `
        -Subject $Subject `
        -CertStoreLocation Cert:\CurrentUser\My `
        -KeyExportPolicy Exportable `
        -KeyUsage DigitalSignature `
        -KeyLength 2048 `
        -HashAlgorithm SHA256 `
        -NotAfter (Get-Date).AddYears(5)
    Write-Host "已创建: $($cert.Thumbprint)"
} else {
    Write-Host "使用已有证书: $($cert.Thumbprint)"
}

$cerPath = Join-Path $certDir 'DunDun-Personal.cer'
Export-Certificate -Cert $cert -FilePath $cerPath -Type CERT -Force | Out-Null
Write-Host "公钥证书: $cerPath"

if ($Trust) {
    Write-Warning "把自签名证书加入当前用户的受信任根/受信任发布者；只对这台机器有效，不要用于公开分发。"
    Import-Certificate -FilePath $cerPath -CertStoreLocation Cert:\CurrentUser\Root | Out-Null
    Import-Certificate -FilePath $cerPath -CertStoreLocation Cert:\CurrentUser\TrustedPublisher | Out-Null
    Write-Host "已加入 CurrentUser Root + TrustedPublisher"
}

if ($ExportPfx) {
    if (-not $PfxPassword) { throw "使用 -ExportPfx 时必须提供 -PfxPassword" }
    $pfxPath = Join-Path $certDir 'DunDun-Personal.pfx'
    $secure = ConvertTo-SecureString -String $PfxPassword -AsPlainText -Force
    Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $secure -Force | Out-Null
    Write-Warning "PFX 含私钥，泄露即可冒名签名；不要提交/上传。"
    Write-Host "PFX: $pfxPath"
}

$defaultFiles = @(
    (Join-Path $root 'skeleton-widgets\dist\DunDun.exe'),
    (Join-Path $root 'skeleton-widgets\dist\dunscan.exe'),
    (Join-Path $root 'release\DunDun-Setup-0.1.exe')
)
$files = if ($Files -and $Files.Count -gt 0) { $Files } else { $defaultFiles }
$files = $files | Where-Object { Test-Path -LiteralPath $_ }

if ($files.Count -eq 0) {
    throw "没有找到可签名的 exe；先构建 dist / release。"
}

foreach ($f in $files) {
    Write-Host "签名: $f"
    $params = @{
        FilePath     = $f
        Certificate  = $cert
        HashAlgorithm = 'SHA256'
    }
    if ($TimestampUrl) { $params.TimestampServer = $TimestampUrl }
    try {
        Set-AuthenticodeSignature @params | Out-Null
    } catch {
        Write-Warning "签名失败 $f : $($_.Exception.Message)"
        continue
    }

    $sig = Get-AuthenticodeSignature -FilePath $f
    Write-Host ("  status={0} subject={1}" -f $sig.Status, $sig.SignerCertificate.Subject)
}

Write-Host ""
Write-Host "完成。若状态不是 Valid，检查是否用了 -Trust，以及文件是否被占用。" -ForegroundColor Green
Write-Host "公开分发请不要用自签名；用 SignPath（开源）或 OV 证书。" -ForegroundColor Yellow
