<#
.SYNOPSIS
  DunDun 只读空间地图：按目录/文件统计占用，找出 C 盘大头。

.DESCRIPTION
  递归统计指定目录下每个“第一层子项”的大小，并列出最大的文件。
  只读，不删除/移动任何文件。

  注意：这是“逻辑大小”，硬链接会被重复计算。
  - 微信 4 的转发文件大量使用硬链接，所以微信目录的“逻辑大小”可能大于实际占用。
  - 要精确到物理占用，请用 WizTree/TreeSize（读 MFT，会计硬链接）。
  - 本脚本用于快速回答：“C 盘大概是谁在吃？”

  性能：小目录很快；C:\Users、C:\ 这种几十万文件的大目录可能需要十几分钟。
  建议先扫 Documents/AppData/Program Files 等子目录，或用 WizTree 看全盘。

.PARAMETER Path
  要统计的目录，默认 C:\。

.PARAMETER Top
  控制台/报告保留前多少个子项和文件，默认 20。

.PARAMETER OutFile
  JSON 报告路径。默认 reports\spacemap-<名字>-<时间>.json。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\tools\Get-SpaceMap.ps1 -Path C:\ -Top 20
#>
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string]$Path = 'C:\',

    [int]$Top = 20,

    [string]$OutFile
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($Top -lt 1) { throw "Top 必须 >= 1" }

function ConvertTo-LongPath([string]$p) {
    if ($p.StartsWith('\\?\')) { return $p }
    if ($p.StartsWith('\\')) { return '\\?\UNC\' + $p.Substring(2) }
    return '\\?\' + $p
}

function ConvertFrom-LongPath([string]$p) {
    if ($p.StartsWith('\\?\UNC\')) { return '\\' + $p.Substring(8) }
    if ($p.StartsWith('\\?\')) { return $p.Substring(4) }
    return $p
}

function Add-TopFile {
    param(
        [System.Collections.Generic.List[object]]$List,
        [object]$Item,
        [int]$Limit
    )
    # 小顶堆的简化版：只在可能进榜时插入，避免每个文件都排序。
    if ($List.Count -lt $Limit) {
        $List.Add($Item)
        return
    }
    if ($Item.Length -le $List[$List.Count - 1].Length) { return }

    $List.RemoveAt($List.Count - 1)
    $insertAt = $List.Count
    for ($i = 0; $i -lt $List.Count; $i++) {
        if ($Item.Length -gt $List[$i].Length) {
            $insertAt = $i
            break
        }
    }
    $List.Insert($insertAt, $Item)
}

function Measure-Tree {
    param(
        [string]$RootLong,
        [int]$TopN
    )

    $bytes = [int64]0
    $fileCount = 0
    $errors = 0
    $topFiles = New-Object 'System.Collections.Generic.List[object]'
    $stack = New-Object 'System.Collections.Generic.Stack[string]'
    $stack.Push($RootLong)

    while ($stack.Count -gt 0) {
        $dir = $stack.Pop()
        $entries = $null
        try {
            $entries = [System.IO.Directory]::EnumerateFileSystemEntries($dir)
        }
        catch {
            $errors++
            continue
        }

        foreach ($entry in $entries) {
            $attr = $null
            try { $attr = [System.IO.File]::GetAttributes($entry) }
            catch { $errors++; continue }

            # 跳过 junction/symlink，避免循环/越界
            if (($attr -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) { continue }

            if (($attr -band [System.IO.FileAttributes]::Directory) -ne 0) {
                $stack.Push($entry)
                continue
            }

            try {
                $fi = New-Object System.IO.FileInfo($entry)
                $len = [int64]$fi.Length
            }
            catch {
                $errors++
                continue
            }

            $bytes += $len
            $fileCount++

            if ($TopN -gt 0) {
                Add-TopFile -List $topFiles -Item ([pscustomobject]@{
                    Path   = (ConvertFrom-LongPath $entry)
                    Length = $len
                }) -Limit $TopN
            }
        }
    }

    return [pscustomobject]@{
        Bytes    = $bytes
        Files    = $fileCount
        Errors   = $errors
        TopFiles = $topFiles.ToArray()
    }
}

$resolved = Resolve-Path -LiteralPath $Path -ErrorAction Stop
$rootFull = [System.IO.Path]::GetFullPath($resolved.ProviderPath).TrimEnd('\')
if ([string]::IsNullOrWhiteSpace($rootFull)) { $rootFull = $resolved.ProviderPath }
$rootLong = ConvertTo-LongPath ($rootFull + '\')

# 驱动器信息
$drive = $null
try {
    $rootPath = [System.IO.Path]::GetPathRoot($rootFull)
    $drive = New-Object System.IO.DriveInfo($rootPath)
} catch { }

Write-Host ("DunDun 空间地图（只读）：{0}" -f $rootFull) -ForegroundColor Cyan
if ($null -ne $drive -and $drive.IsReady) {
    Write-Host ("  驱动器 {0}  总 {1:N1} GB / 已用 {2:N1} GB / 空闲 {3:N1} GB" -f `
        $drive.Name, ($drive.TotalSize / 1GB), (($drive.TotalSize - $drive.AvailableFreeSpace) / 1GB), ($drive.AvailableFreeSpace / 1GB))
}

$sw = [System.Diagnostics.Stopwatch]::StartNew()
$entries = $null
try {
    $entries = [System.IO.Directory]::EnumerateFileSystemEntries($rootLong)
}
catch {
    throw "无法读取目录: $rootFull :: $($_.Exception.Message)"
}

$children = New-Object 'System.Collections.Generic.List[object]'
$allTopFiles = New-Object 'System.Collections.Generic.List[object]'
$totalBytes = [int64]0
$totalFiles = 0
$totalErrors = 0
$index = 0

$entryList = @($entries)
foreach ($entry in $entryList) {
    $index++
    $name = [System.IO.Path]::GetFileName($entry)
    Write-Progress -Activity "统计空间" -Status ("{0}/{1}  {2}" -f $index, $entryList.Count, $name) `
        -PercentComplete ([int](100.0 * $index / [math]::Max(1, $entryList.Count)))

    $attr = $null
    try { $attr = [System.IO.File]::GetAttributes($entry) }
    catch { $totalErrors++; continue }

    if (($attr -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
        $children.Add([pscustomobject]@{
            Name = $name; Path = (ConvertFrom-LongPath $entry); Type = 'Reparse'; Bytes = 0; Files = 0; Errors = 0
        })
        continue
    }

    if (($attr -band [System.IO.FileAttributes]::Directory) -ne 0) {
        try {
            $m = Measure-Tree -RootLong $entry -TopN $Top
            $children.Add([pscustomobject]@{
                Name   = $name
                Path   = (ConvertFrom-LongPath $entry)
                Type   = 'Directory'
                Bytes  = [int64]$m.Bytes
                Files  = [int]$m.Files
                Errors = [int]$m.Errors
            })
            $totalBytes += [int64]$m.Bytes
            $totalFiles += [int]$m.Files
            $totalErrors += [int]$m.Errors
            foreach ($tf in $m.TopFiles) { Add-TopFile -List $allTopFiles -Item $tf -Limit $Top }
        }
        catch {
            $totalErrors++
            Write-Warning ("目录统计失败: {0} :: {1}" -f (ConvertFrom-LongPath $entry), $_.Exception.Message)
            $children.Add([pscustomobject]@{
                Name = $name; Path = (ConvertFrom-LongPath $entry); Type = 'Directory'; Bytes = 0; Files = 0; Errors = 1
            })
        }
    }
    else {
        try {
            $fi = New-Object System.IO.FileInfo($entry)
            $children.Add([pscustomobject]@{
                Name = $name; Path = (ConvertFrom-LongPath $entry); Type = 'File'; Bytes = [int64]$fi.Length; Files = 1; Errors = 0
            })
            $totalBytes += [int64]$fi.Length
            $totalFiles++
            Add-TopFile -List $allTopFiles -Item ([pscustomobject]@{
                Path = (ConvertFrom-LongPath $entry); Length = [int64]$fi.Length
            }) -Limit $Top
        }
        catch { $totalErrors++ }
    }
}
Write-Progress -Activity "统计空间" -Completed

$sortedChildren = @($children | Sort-Object -Property Bytes -Descending)
$sortedTopFiles = @($allTopFiles | Sort-Object -Property Length -Descending)

$report = [pscustomobject]@{
    tool        = 'DunDun Get-SpaceMap'
    version     = '0.1.0'
    generatedAt = (Get-Date).ToString('o')
    root        = $rootFull
    drive       = if ($null -ne $drive -and $drive.IsReady) {
        [pscustomobject]@{
            name       = $drive.Name
            totalBytes = [int64]$drive.TotalSize
            freeBytes  = [int64]$drive.AvailableFreeSpace
            usedBytes  = [int64]($drive.TotalSize - $drive.AvailableFreeSpace)
        }
    } else { $null }
    scannedBytes = $totalBytes
    scannedFiles = $totalFiles
    errors       = $totalErrors
    logicalBytes = $true
    note         = '逻辑大小；硬链接会重复计算。精确物理占用请用 WizTree/TreeSize。'
    children     = @($sortedChildren | Select-Object -First $Top)
    topFiles     = @($sortedTopFiles | Select-Object -First $Top)
    elapsedSeconds = [math]::Round($sw.Elapsed.TotalSeconds, 1)
}

if (-not $OutFile -or $OutFile.Trim().Length -eq 0) {
    $safeName = ($rootFull -replace '[\\/:*?"<>|]', '_').Trim('_')
    if ([string]::IsNullOrWhiteSpace($safeName)) { $safeName = 'root' }
    $OutFile = Join-Path (Get-Location).Path ("reports\spacemap-{0}-{1}.json" -f $safeName, (Get-Date -Format 'yyyyMMdd-HHmmss'))
}
$outDir = Split-Path -Parent $OutFile
if ($outDir -and -not (Test-Path -LiteralPath $outDir)) {
    New-Item -ItemType Directory -Path $outDir -Force | Out-Null
}
$json = $report | ConvertTo-Json -Depth 6
[System.IO.File]::WriteAllText($OutFile, $json, (New-Object System.Text.UTF8Encoding($false)))

Write-Host ""
Write-Host ("扫描: {0:N1} GB / {1:N0} 个文件 / 错误 {2} / {3:N1}s" -f `
    ($totalBytes / 1GB), $totalFiles, $totalErrors, $report.elapsedSeconds) -ForegroundColor Green
Write-Host ""
Write-Host "Top 子项（逻辑大小）：" -ForegroundColor Cyan
$sortedChildren |
    Select-Object -First $Top @{n = 'GB'; e = { [math]::Round($_.Bytes / 1GB, 2) } },
        @{n = 'Files'; e = { $_.Files } },
        @{n = 'Type'; e = { $_.Type } },
        @{n = 'Name'; e = { $_.Name } } |
    Format-Table -AutoSize

Write-Host "Top 文件（逻辑大小）：" -ForegroundColor Cyan
$sortedTopFiles |
    Select-Object -First ([math]::Min(10, $Top)) @{n = 'MB'; e = { [math]::Round($_.Length / 1MB, 1) } },
        @{n = 'Path'; e = { $_.Path } } |
    Format-Table -AutoSize

Write-Host ("报告: {0}" -f (Resolve-Path -LiteralPath $OutFile).ProviderPath)
