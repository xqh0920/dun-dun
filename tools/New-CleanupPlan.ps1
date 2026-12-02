<#
.SYNOPSIS
  从 DunScan 的重复 CSV 生成“清理计划”（只读，不删除/不移动）。

.DESCRIPTION
  读取 DunScan.exe dups 生成的 CSV，按类别标记：
    Temp / OldUpdateDir / Installer / WeChatShared / UserFile / Quark / CacheOrAppData / Other
  并给出建议动作：
    quarantine_all / quarantine_dir / quarantine_one / review / skip / do_not_touch

  它只生成计划 CSV + 控制台汇总；不会调用 Remove-Item/Move-Item。

.PARAMETER DupCsv
  DunScan dups 输出的 CSV，默认 reports\dunscan-C-Users-50mb.csv。

.PARAMETER OutCsv
  计划输出 CSV，默认 reports\cleanup-plan.csv。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\tools\New-CleanupPlan.ps1
#>
[CmdletBinding()]
param(
    [string]$DupCsv = (Join-Path (Get-Location) 'reports\dunscan-C-Users-50mb.csv'),
    [string]$OutCsv = (Join-Path (Get-Location) 'reports\cleanup-plan.csv')
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $DupCsv)) {
    throw "找不到 DunScan CSV: $DupCsv（先运行 DunScan.exe dups ...）"
}

$rows = Import-Csv -LiteralPath $DupCsv
$plan = New-Object 'System.Collections.Generic.List[object]'

function Get-NewUpdateRoot([string]$path) {
    $m = [regex]::Match($path, '(?i)^(.*?\\Programs\\DeepSeek Harness\.new-\{[0-9A-Fa-f-]+\})')
    if ($m.Success) { return $m.Groups[1].Value }
    return (Split-Path -Parent $path)
}

function Get-DirBytes([string]$dir) {
    try {
        $m = Get-ChildItem -LiteralPath $dir -Recurse -File -Force -ErrorAction SilentlyContinue |
            Measure-Object -Property Length -Sum
        if ($null -eq $m.Sum) { return [int64]0 }
        return [int64]$m.Sum
    }
    catch { return [int64]0 }
}

foreach ($g in $rows) {
    $paths = @($g.paths -split ' \| ' | Where-Object { $_ -and $_.Trim().Length -gt 0 })
    $size = [int64]$g.sizeBytes
    $real = [int64]$g.realWasteBytes
    $count = [int]$g.count

    $category = 'Other'
    $action = 'review'
    $keep = ''
    $targets = @()
    $reason = ''
    $wholeDirBytes = [int64]0

    $tempPaths = @($paths | Where-Object { $_ -match '\\AppData\\Local\\Temp\\' })
    $newDirs = @($paths | Where-Object { $_ -match '\\Programs\\DeepSeek Harness\.new-\{' } |
        ForEach-Object { Get-NewUpdateRoot $_ } | Select-Object -Unique)
    $nodePaths = @($paths | Where-Object { $_ -match '\\binaries\\node\\' })
    $installerPaths = @($paths | Where-Object { $_ -match '\.(exe|msi)$' })
    $wechatPaths = @($paths | Where-Object { $_ -match '\\Documents\\xwechat_files\\' })
    $userPaths = @($paths | Where-Object { $_ -match '\\(Videos|Desktop)\\' })
    $quarkPaths = @($paths | Where-Object { $_ -match '\\Programs\\Quark\\' })
    $cachePaths = @($paths | Where-Object {
        $_ -match '\\(Microsoft\\Edge|\.gemini|electron|pip|\.workbuddy|\.workbuddy-ai)\\'
    })

    if ($tempPaths.Count -eq $paths.Count) {
        $category = 'Temp'
        $action = 'quarantine_all'
        $targets = $paths
        $reason = '临时解压残留；无相关进程运行，优先清理'
    }
    elseif ($newDirs.Count -gt 0) {
        $category = 'OldUpdateDir'
        $action = 'quarantine_dir'
        $targets = $newDirs
        foreach ($d in $newDirs) { $wholeDirBytes += Get-DirBytes $d }
        $reason = '旧 .new-{GUID} 更新目录；当前程序从非 .new 目录运行'
    }
    elseif ($nodePaths.Count -eq $paths.Count) {
        $category = 'Node'
        $action = 'review'
        $reason = '两个应用各自的 node.exe；删了可能影响应用，需人工确认'
    }
    elseif ($installerPaths.Count -eq $paths.Count) {
        $category = 'Installer'
        $action = 'quarantine_one'
        $keepCandidates = @($paths | Where-Object { $_ -match '\\Downloads\\' })
        if ($keepCandidates.Count -gt 0) {
            $keep = $keepCandidates[0]
        }
        else {
            $keep = $paths[0]
        }
        $targets = @($paths | Where-Object { $_ -ne $keep })
        $reason = '重复安装包；保留一份，其余回收/隔离'
    }
    elseif ($wechatPaths.Count -eq $paths.Count) {
        $category = 'WeChatShared'
        $action = 'skip'
        $reason = '微信已硬链接（File ID 相同），删了不省空间'
    }
    elseif ($userPaths.Count -eq $paths.Count) {
        $category = 'UserFile'
        $action = 'review'
        $reason = '用户文件同名副本；保留哪份需人工确认'
    }
    elseif ($quarkPaths.Count -eq $paths.Count) {
        $category = 'Quark'
        $action = 'do_not_touch'
        $reason = 'Quark 运行文件（app.asar/app_asar.dll），删了可能坏'
    }
    elseif ($cachePaths.Count -gt 0) {
        $category = 'CacheOrAppData'
        $action = 'review'
        $reason = '缓存/应用数据；建议用应用自带清理，不要手删'
    }

    $plan.Add([pscustomobject]@{
        group            = $g.group
        sizeBytes        = $size
        count            = $count
        logicalWasteBytes = [int64]$g.logicalWasteBytes
        realWasteBytes   = $real
        category         = $category
        action           = $action
        keepPath         = $keep
        targets          = ($targets -join ' | ')
        wholeDirBytes    = $wholeDirBytes
        reason           = $reason
    })
}

# 把 4 组旧 .new 目录合并成一条计划，避免重复目标/重复计算
$oldRows = @($plan | Where-Object { $_.category -eq 'OldUpdateDir' })
if ($oldRows.Count -gt 0) {
    $oldRoots = @($oldRows | ForEach-Object { $_.targets -split ' \| ' } | Select-Object -Unique)
    $oldReal = [int64]0
    $oldLogical = [int64]0
    $oldCount = 0
    foreach ($r in $oldRows) {
        $oldReal += [int64]$r.realWasteBytes
        $oldLogical += [int64]$r.logicalWasteBytes
        $oldCount += [int64]$r.count
    }
    $oldWhole = [int64]0
    foreach ($d in $oldRoots) { $oldWhole += Get-DirBytes $d }

    $filtered = @($plan | Where-Object { $_.category -ne 'OldUpdateDir' })
    $plan = New-Object 'System.Collections.Generic.List[object]'
    foreach ($r in $filtered) { $plan.Add($r) }
    $plan.Add([pscustomobject]@{
        group            = 'old-update-dirs'
        sizeBytes        = 0
        count            = $oldCount
        logicalWasteBytes = $oldLogical
        realWasteBytes   = $oldReal
        category         = 'OldUpdateDir'
        action           = 'quarantine_dir'
        keepPath         = ''
        targets          = ($oldRoots -join ' | ')
        wholeDirBytes    = $oldWhole
        reason           = '旧 .new-{GUID} 更新目录；当前程序从非 .new 目录运行'
    })
}

$plan | Export-Csv -LiteralPath $OutCsv -NoTypeInformation -Encoding UTF8

# 汇总
$summary = @()
foreach ($cat in @('Temp','OldUpdateDir','Installer','CacheOrAppData','UserFile','Node','Quark','WeChatShared','Other')) {
    $items = @($plan | Where-Object { $_.category -eq $cat })
    if ($items.Count -eq 0) { continue }
    $bytes = [int64]0
    foreach ($i in $items) { $bytes += [int64]$i.realWasteBytes }
    $actions = @($items | Select-Object -ExpandProperty action -Unique) -join ','
    $summary += [pscustomobject]@{
        Category = $cat
        Groups = $items.Count
        RealMB = [math]::Round($bytes / 1MB, 1)
        Actions = $actions
    }
}

$safeActions = @('quarantine_all','quarantine_dir','quarantine_one')
$safeBytes = [int64]0
foreach ($i in @($plan | Where-Object { $safeActions -contains $_.action })) {
    $safeBytes += [int64]$i.realWasteBytes
}

Write-Host ("清理计划（只读，不删除）: {0}" -f (Resolve-Path -LiteralPath $OutCsv).ProviderPath) -ForegroundColor Green
Write-Host ""
$summary | Format-Table -AutoSize
Write-Host ("建议先隔离（Temp/旧目录/重复安装包）: {0:N2} GB" -f ($safeBytes / 1GB)) -ForegroundColor Yellow
Write-Host "注意：CacheOrAppData/UserFile/Quark 需人工复核；WeChatShared 跳过。"
