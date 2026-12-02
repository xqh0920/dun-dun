<#
.SYNOPSIS
  按清理计划把“确定安全的重复文件”移动到隔离区（默认 dry-run）。

.DESCRIPTION
  只移动文件，不删除；移动前复制并校验 SHA-256，校验通过后才删除源文件。
  移动后保留 manifest，可据此还原。

  阶段：
    Temp           %TEMP%\Low\3M...\ControllerManagerLiteCore.exe（27 份）
    Installer      WorkBuddy/DeepSeek/Antigravity 重复安装包
    OldUpdateFiles DeepSeek Harness.new-{GUID} 里的重复文件（不移动整个目录）

  默认只打印计划；加 -Execute 才真正移动。

.PARAMETER PlanCsv
  reports\cleanup-plan.csv

.PARAMETER DupCsv
  reports\dunscan-C-Users-50mb.csv（OldUpdateFiles 阶段需要）

.PARAMETER QuarantineRoot
  隔离区根目录；默认 F:\DunDunQuarantine（不要放 C 盘，否则不省 C）

.PARAMETER Phase
  Temp / Installer / OldUpdateFiles / All

.PARAMETER BatchId
  批次目录名；默认 cleanup-yyyyMMdd-HHmmss

.PARAMETER Execute
  真正移动；不加只 dry-run。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\tools\Invoke-CleanupPlan.ps1 -Phase Temp
  powershell -ExecutionPolicy Bypass -File .\tools\Invoke-CleanupPlan.ps1 -Phase Temp -Execute -BatchId cleanup-20261202-1550
#>
[CmdletBinding()]
param(
    [string]$PlanCsv = (Join-Path (Get-Location) 'reports\cleanup-plan.csv'),
    [string]$DupCsv = (Join-Path (Get-Location) 'reports\dunscan-C-Users-50mb.csv'),
    [string]$QuarantineRoot = 'F:\DunDunQuarantine',
    [ValidateSet('Temp','Installer','OldUpdateFiles','All')]
    [string]$Phase = 'All',
    [string]$BatchId = ('cleanup-' + (Get-Date -Format 'yyyyMMdd-HHmmss')),
    [switch]$Execute
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Get-Sha256([string]$path) {
    $h = Get-FileHash -LiteralPath $path -Algorithm SHA256
    return $h.Hash.ToLowerInvariant()
}

function Get-RelativeQuarantinePath([string]$source) {
    $full = [System.IO.Path]::GetFullPath($source)
    $drive = [System.IO.Path]::GetPathRoot($full).TrimEnd('\').TrimEnd(':')
    if ([string]::IsNullOrWhiteSpace($drive)) { $drive = 'X' }
    $rest = $full.Substring([System.IO.Path]::GetPathRoot($full).Length)
    return (Join-Path $drive $rest)
}

if (-not (Test-Path -LiteralPath $PlanCsv)) { throw "找不到计划: $PlanCsv" }
if (-not (Test-Path -LiteralPath $DupCsv)) { throw "找不到 DunScan CSV: $DupCsv" }

$plan = Import-Csv -LiteralPath $PlanCsv
$items = New-Object 'System.Collections.Generic.List[object]'

if ($Phase -eq 'Temp' -or $Phase -eq 'All') {
    foreach ($r in @($plan | Where-Object { $_.category -eq 'Temp' -and $_.action -eq 'quarantine_all' })) {
        foreach ($t in ($r.targets -split ' \| ')) {
            if ($t.Trim()) {
                $items.Add([pscustomobject]@{ Source = $t.Trim(); Size = [int64]$r.realWasteBytes; Category = 'Temp' })
            }
        }
    }
}

if ($Phase -eq 'Installer' -or $Phase -eq 'All') {
    foreach ($r in @($plan | Where-Object { $_.category -eq 'Installer' -and $_.action -eq 'quarantine_one' })) {
        foreach ($t in ($r.targets -split ' \| ')) {
            if ($t.Trim()) {
                $items.Add([pscustomobject]@{ Source = $t.Trim(); Size = [int64]$r.realWasteBytes; Category = 'Installer' })
            }
        }
    }
}

if ($Phase -eq 'OldUpdateFiles' -or $Phase -eq 'All') {
    $dupRows = Import-Csv -LiteralPath $DupCsv
    foreach ($r in $dupRows) {
        $paths = @($r.paths -split ' \| ' | Where-Object { $_ -match '\\Programs\\DeepSeek Harness\.new-\{' })
        if ($paths.Count -eq 0) { continue }
        foreach ($t in $paths) {
            $items.Add([pscustomobject]@{ Source = $t; Size = [int64]$r.sizeBytes; Category = 'OldUpdateFiles' })
        }
    }
}

# 去重，避免同一路径被多个组重复处理
$seen = @{}
$unique = New-Object 'System.Collections.Generic.List[object]'
foreach ($i in $items) {
    $key = $i.Source.ToLowerInvariant()
    if ($seen.ContainsKey($key)) { continue }
    $seen[$key] = $true
    $unique.Add($i)
}
$items = $unique

$items = @($items | Where-Object { Test-Path -LiteralPath $_.Source })
if ($items.Count -eq 0) {
    Write-Host "没有需要移动的文件（阶段: $Phase）。" -ForegroundColor Yellow
    exit 0
}

# 用每个文件的实际大小，不能用组的 realWaste（否则 27 份会被重复累加）
foreach ($i in $items) {
    $i.Size = [int64](Get-Item -LiteralPath $i.Source).Length
}

$totalBytes = [int64]0
foreach ($i in $items) { $totalBytes += [int64]$i.Size }

$batchDir = Join-Path $QuarantineRoot $BatchId
Write-Host ("批次: {0}" -f $batchDir) -ForegroundColor Cyan
Write-Host ("阶段: {0}；文件: {1}；预计: {2:N2} GB" -f $Phase, $items.Count, ($totalBytes / 1GB))
Write-Host ("模式: {0}" -f ($(if ($Execute) { '执行（复制+校验+删除源）' } else { 'dry-run（只打印）' })))

if (-not $Execute) {
    $items | Select-Object Category,@{n='MB';e={[math]::Round($_.Size/1MB,1)}},Source | Format-Table -AutoSize
    Write-Host "未移动任何文件。加 -Execute 执行。" -ForegroundColor Yellow
    exit 0
}

$drive = New-Object System.IO.DriveInfo([System.IO.Path]::GetPathRoot($QuarantineRoot))
$free = [int64]$drive.AvailableFreeSpace
if ($free -lt ($totalBytes + 512MB)) {
    throw ("隔离区空间不足：需要 {0:N2} GB，F 只剩 {1:N2} GB" -f (($totalBytes + 512MB) / 1GB), ($free / 1GB))
}

New-Item -ItemType Directory -Path $batchDir -Force | Out-Null
$journalPath = Join-Path $batchDir ("journal-{0}.csv" -f $Phase)
$manifest = New-Object 'System.Collections.Generic.List[object]'
$ok = 0
$failed = 0
$movedBytes = [int64]0

foreach ($i in $items) {
    $src = $i.Source
    $rel = Get-RelativeQuarantinePath $src
    $dst = Join-Path $batchDir $rel
    $dstDir = Split-Path -Parent $dst
    if (-not (Test-Path -LiteralPath $dstDir)) {
        New-Item -ItemType Directory -Path $dstDir -Force | Out-Null
    }
    if (Test-Path -LiteralPath $dst) {
        $dst = $dst + '.dup-' + [guid]::NewGuid().ToString('N').Substring(0,8)
    }

    $record = [pscustomobject]@{
        source = $src
        dest   = $dst
        size   = [int64]$i.Size
        hash   = ''
        status = 'planned'
        error  = ''
    }

    try {
        $hash = Get-Sha256 $src
        $record.hash = $hash
        Copy-Item -LiteralPath $src -Destination $dst -Force -ErrorAction Stop
        $dstHash = Get-Sha256 $dst
        if ($dstHash -ne $hash) {
            throw "哈希不一致: $dstHash != $hash"
        }
        Remove-Item -LiteralPath $src -Force -ErrorAction Stop
        $record.status = 'moved'
        $ok++
        $movedBytes += [int64]$i.Size
        Write-Host ("  OK  {0}" -f $src)
    }
    catch {
        $record.status = 'failed'
        $record.error = $_.Exception.Message
        $failed++
        if (Test-Path -LiteralPath $dst) {
            Remove-Item -LiteralPath $dst -Force -ErrorAction SilentlyContinue
        }
        Write-Warning ("  FAIL {0} :: {1}" -f $src, $_.Exception.Message)
    }

    $manifest.Add($record)
    $record | Export-Csv -LiteralPath $journalPath -NoTypeInformation -Encoding UTF8 -Append
}

$manifestPath = Join-Path $batchDir ("manifest-{0}-{1}.json" -f $Phase, (Get-Date -Format 'HHmmss'))
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $manifestPath -Encoding UTF8

Write-Host ""
Write-Host ("完成: 成功 {0} / 失败 {1} / 移动 {2:N2} GB" -f $ok, $failed, ($movedBytes / 1GB)) -ForegroundColor Green
Write-Host ("manifest: {0}" -f $manifestPath)
Write-Host ("隔离区: {0}" -f $batchDir)
Write-Host "如需还原，按 manifest 的 source/dest 移回即可；不要清空隔离区直到确认系统正常。"
