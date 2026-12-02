<#
.SYNOPSIS
  DunDun 只读重复文件扫描器（PowerShell 5.1+）。

.DESCRIPTION
  按“文件大小分组 -> 全量 SHA-256”找出字节级重复文件，输出 JSON 报告。
  本脚本没有任何删除/移动/写入目标目录的逻辑；只读取文件并写报告。

  重要：默认只算“逻辑重复”；微信 4 会把转发文件做成 NTFS 硬链接，
  多个路径可能共享同一份数据。加 -CheckHardlinks 会用 fsutil 查 File ID，
  额外输出“真实可省/已共享”。正式 C++ 版必须内置这个判定。

  适合在正式开发前快速核对重复规模，或作为 C++ 版本的对照实现。

.PARAMETER Path
  一个或多个要扫描的目录（只扫描目录，不扫描单个文件）。

.PARAMETER MinSizeMB
  只考虑不小于该大小的文件，默认 1 MB。小文件多但收益低，先扫大文件。

.PARAMETER OutFile
  报告路径（JSON）。默认当前目录 duplicate-report-yyyyMMdd-HHmmss.json。

.PARAMETER IncludeHidden
  包含隐藏/系统文件。默认跳过（微信/QQ 的正常文件不隐藏）。

.PARAMETER CheckHardlinks
  对重复组逐个调用 fsutil 查 File ID，区分“已共享”和“真实独立”。
  会比较慢（每个重复文件一次 fsutil）；不确定时先不加，只看逻辑重复。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\tools\Scan-Duplicates.ps1 `
    -Path "C:\Users\me\Documents\xwechat_files" -MinSizeMB 1 `
    -OutFile .\reports\wechat.json

.NOTES
  只读；不调用 DeleteFile/Remove-Item 处理扫描目标。
  长路径使用 \\?\ 前缀；跳过 junction/symlink，避免循环。
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [string[]]$Path,

    [double]$MinSizeMB = 1,

    [string]$OutFile,

    [switch]$IncludeHidden,

    [switch]$CheckHardlinks
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$MinSizeBytes = [int64]([math]::Round($MinSizeMB * 1MB))
if ($MinSizeBytes -lt 0) { throw "MinSizeMB 不能为负数。" }

function Get-FullPath([string]$p) {
    $resolved = Resolve-Path -LiteralPath $p -ErrorAction Stop
    if (-not (Test-Path -LiteralPath $resolved.ProviderPath -PathType Container)) {
        throw "不是目录: $p"
    }
    return [System.IO.Path]::GetFullPath($resolved.ProviderPath)
}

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

function Get-FilesSafe {
    param(
        [string]$Root,
        [int64]$MinSize,
        [bool]$WithHidden
    )

    $rootLong = ConvertTo-LongPath $Root
    $stack = New-Object 'System.Collections.Generic.Stack[string]'
    $stack.Push($rootLong)

    while ($stack.Count -gt 0) {
        $dir = $stack.Pop()
        $entries = $null
        try {
            $entries = [System.IO.Directory]::EnumerateFileSystemEntries($dir)
        }
        catch {
            Write-Warning ("跳过目录（无法读取）: {0} :: {1}" -f (ConvertFrom-LongPath $dir), $_.Exception.Message)
            continue
        }

        foreach ($entry in $entries) {
            $attr = $null
            try { $attr = [System.IO.File]::GetAttributes($entry) }
            catch { continue }

            # 不跟随 junction/symlink，防止循环与越界
            if (($attr -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) { continue }

            if (($attr -band [System.IO.FileAttributes]::Directory) -ne 0) {
                if ($WithHidden -or (($attr -band [System.IO.FileAttributes]::Hidden) -eq 0 -and
                                     ($attr -band [System.IO.FileAttributes]::System) -eq 0)) {
                    $stack.Push($entry)
                }
                continue
            }

            if (-not $WithHidden -and (($attr -band [System.IO.FileAttributes]::Hidden) -ne 0)) { continue }
            if (-not $WithHidden -and (($attr -band [System.IO.FileAttributes]::System) -ne 0)) { continue }

            try {
                $fi = New-Object System.IO.FileInfo($entry)
                # 0 字节文件不参与重复分组（没有去重收益），但仍可被统计忽略。
                if ($fi.Length -ge $MinSize -and $fi.Length -gt 0) { $fi }
            }
            catch { continue }
        }
    }
}

$sha = [System.Security.Cryptography.SHA256]::Create()

function Get-Sha256Hex {
    param([string]$LongPath)
    $fs = $null
    try {
        $fs = [System.IO.File]::Open(
            $LongPath,
            [System.IO.FileMode]::Open,
            [System.IO.FileAccess]::Read,
            [System.IO.FileShare]::ReadWrite)
        $bytes = $sha.ComputeHash($fs)
        return (($bytes | ForEach-Object { $_.ToString('x2') }) -join '')
    }
    finally {
        if ($null -ne $fs) { $fs.Dispose() }
    }
}

function Get-FileIdText {
    param([string]$Path)
    try {
        $out = & fsutil file queryfileid $Path 2>$null
        $m = [regex]::Match(($out -join ' '), '0x[0-9a-fA-F]+')
        if ($m.Success) { return $m.Value.ToLowerInvariant() }
    }
    catch { }
    return 'unknown'
}

# ---------------------------------------------------------------------------
# 1. 枚举
# ---------------------------------------------------------------------------
$roots = New-Object 'System.Collections.Generic.List[string]'
foreach ($p in $Path) {
    $full = Get-FullPath $p
    if (-not $roots.Contains($full)) { $roots.Add($full) }
}

Write-Host ("DunDun 只读扫描：{0} 个目录，最小 {1} MB" -f $roots.Count, $MinSizeMB) -ForegroundColor Cyan
$allFiles = New-Object 'System.Collections.Generic.List[System.IO.FileInfo]'
foreach ($r in $roots) {
    Write-Host ("  枚举: {0}" -f $r)
    $before = $allFiles.Count
    foreach ($f in (Get-FilesSafe -Root $r -MinSize $MinSizeBytes -WithHidden ([bool]$IncludeHidden))) {
        $allFiles.Add($f)
    }
    Write-Host ("    +{0} 个文件" -f ($allFiles.Count - $before))
}

if ($allFiles.Count -eq 0) {
    Write-Warning "没有找到符合条件的文件。"
}

# ---------------------------------------------------------------------------
# 2. 大小分组
# ---------------------------------------------------------------------------
$groupsBySize = $allFiles | Group-Object -Property Length | Where-Object { $_.Count -gt 1 }
$candidateFiles = New-Object 'System.Collections.Generic.List[System.IO.FileInfo]'
foreach ($g in $groupsBySize) {
    foreach ($f in $g.Group) { $candidateFiles.Add($f) }
}

Write-Host ("按大小初筛：{0} 组，{1} 个候选文件" -f $groupsBySize.Count, $candidateFiles.Count)

# ---------------------------------------------------------------------------
# 3. 全量 SHA-256
# ---------------------------------------------------------------------------
$hashed = New-Object 'System.Collections.Generic.List[object]'
$total = $candidateFiles.Count
$index = 0
foreach ($f in $candidateFiles) {
    $index++
    if ($total -gt 0) {
        $pct = [int](100.0 * $index / $total)
        Write-Progress -Activity "计算 SHA-256" -Status ("{0}/{1}" -f $index, $total) -PercentComplete $pct
    }

    $display = ConvertFrom-LongPath $f.FullName
    try {
        $h = Get-Sha256Hex -LongPath $f.FullName
        $hashed.Add([pscustomobject]@{
            Path = $display
            Size = [int64]$f.Length
            Hash = $h
        })
    }
    catch {
        Write-Warning ("跳过（无法读取）: {0} :: {1}" -f $display, $_.Exception.Message)
    }
}
Write-Progress -Activity "计算 SHA-256" -Completed

# ---------------------------------------------------------------------------
# 4. 分组与报告
# ---------------------------------------------------------------------------
$duplicates = $hashed | Group-Object -Property { "{0}|{1}" -f $_.Size, $_.Hash } | Where-Object { $_.Count -gt 1 }

$resultGroups = New-Object 'System.Collections.Generic.List[object]'
$logicalWasteTotal = [int64]0
$realWasteTotal = [int64]0
$sharedTotal = [int64]0
$unknownIdGroups = 0
$groupIndex = 0
foreach ($g in $duplicates) {
    $groupIndex++
    $size = [int64]$g.Group[0].Size
    $logical = [int64]($size * ($g.Count - 1))
    $logicalWasteTotal += $logical

    $ids = @()
    $idsKnown = $true
    if ($CheckHardlinks) {
        Write-Progress -Activity "检查 File ID" -Status ("{0}/{1}" -f $groupIndex, $duplicates.Count) `
            -PercentComplete ([int](100.0 * $groupIndex / [math]::Max(1, $duplicates.Count)))
        foreach ($row in $g.Group) {
            $id = Get-FileIdText $row.Path
            if ($id -eq 'unknown') { $idsKnown = $false }
            $ids += $id
        }
    }

    $distinctIds = @($ids | Select-Object -Unique)
    $real = $null
    $sharedBytes = $null
    $alreadyShared = $null
    if ($CheckHardlinks) {
        if ($idsKnown) {
            # 同一组内容相同；物理副本数 = 不同 File ID 数。
            $real = [int64]($size * ([math]::Max(1, $distinctIds.Count) - 1))
            $sharedBytes = [int64]($logical - $real)
            $alreadyShared = ($distinctIds.Count -eq 1)
            $realWasteTotal += $real
            $sharedTotal += $sharedBytes
        }
        else {
            $unknownIdGroups++
        }
    }

    $resultGroups.Add([pscustomobject]@{
        sizeBytes        = $size
        count            = $g.Count
        logicalWasteBytes = $logical
        realWasteBytes    = $real
        sharedBytes       = $sharedBytes
        alreadyShared     = $alreadyShared
        distinctFileIds   = if ($CheckHardlinks -and $idsKnown) { $distinctIds.Count } else { $null }
        idsKnown          = if ($CheckHardlinks) { $idsKnown } else { $null }
        hash              = $g.Group[0].Hash
        files             = @($g.Group | ForEach-Object { $_.Path })
    })
}
Write-Progress -Activity "检查 File ID" -Completed

$sortedGroups = @($resultGroups | Sort-Object -Property logicalWasteBytes -Descending)
$duplicateFiles = 0
foreach ($g in $sortedGroups) { $duplicateFiles += [int]$g.count }

$report = [pscustomobject]@{
    tool           = 'DunDun Scan-Duplicates'
    version        = '0.1.0'
    generatedAt    = (Get-Date).ToString('o')
    roots          = @($roots)
    minSizeBytes   = $MinSizeBytes
    includeHidden  = [bool]$IncludeHidden
    hardlinkChecked = [bool]$CheckHardlinks
    scannedFiles   = $allFiles.Count
    candidateFiles = $candidateFiles.Count
    duplicateGroups = $sortedGroups.Count
    duplicateFiles = $duplicateFiles
    logicalWasteBytes = $logicalWasteTotal
    realWasteBytes    = if ($CheckHardlinks) { $realWasteTotal } else { $null }
    sharedBytes       = if ($CheckHardlinks) { $sharedTotal } else { $null }
    unknownIdGroups   = $unknownIdGroups
    note = if ($CheckHardlinks) {
        'realWasteBytes 只算独立 File ID；已共享不计入。mixed 组按不同 File ID 数计算。'
    } else {
        '未检查 File ID；logicalWasteBytes 不是实际可省。微信 4 常把重复文件做成硬链接。'
    }
    groups         = $sortedGroups
}

if (-not $OutFile -or $OutFile.Trim().Length -eq 0) {
    $OutFile = Join-Path -Path (Get-Location).Path -ChildPath ("duplicate-report-{0}.json" -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
}
$outDir = Split-Path -Parent $OutFile
if ($outDir -and -not (Test-Path -LiteralPath $outDir)) {
    New-Item -ItemType Directory -Path $outDir -Force | Out-Null
}
$json = $report | ConvertTo-Json -Depth 6
[System.IO.File]::WriteAllText($OutFile, $json, (New-Object System.Text.UTF8Encoding($false)))

Write-Host ""
Write-Host ("扫描文件: {0}；候选: {1}；重复组: {2}；重复文件: {3}" -f `
    $report.scannedFiles, $report.candidateFiles, $report.duplicateGroups, $report.duplicateFiles) -ForegroundColor Green
Write-Host ("逻辑可省: {0:N2} GB" -f ($report.logicalWasteBytes / 1GB)) -ForegroundColor Green
if ($CheckHardlinks) {
    Write-Host ("真实可省: {0:N2} MB（已共享 {1:N2} GB）" -f `
        ($report.realWasteBytes / 1MB), ($report.sharedBytes / 1GB)) -ForegroundColor Green
    if ($unknownIdGroups -gt 0) {
        Write-Warning ("有 {0} 组无法读取 File ID，未计入真实可省。" -f $unknownIdGroups)
    }
}
else {
    Write-Warning "未检查 File ID：逻辑可省 ≠ 真实可省。微信 4 常把重复文件做成硬链接；加 -CheckHardlinks 复查。"
}
Write-Host ("报告: {0}" -f (Resolve-Path -LiteralPath $OutFile).ProviderPath)

if ($sortedGroups.Count -gt 0) {
    Write-Host ""
    Write-Host "Top 15 重复组（逻辑）：" -ForegroundColor Cyan
    if ($CheckHardlinks) {
        $sortedGroups |
            Select-Object -First 15 @{n = 'SizeMB'; e = { [math]::Round($_.sizeBytes / 1MB, 2) } },
                @{n = 'Count'; e = { $_.count } },
                @{n = 'LogicalMB'; e = { [math]::Round($_.logicalWasteBytes / 1MB, 1) } },
                @{n = 'RealMB'; e = { if ($null -eq $_.realWasteBytes) { '?' } else { [math]::Round($_.realWasteBytes / 1MB, 1) } } },
                @{n = 'IDs'; e = { if ($null -eq $_.distinctFileIds) { '?' } else { $_.distinctFileIds } } } |
            Format-Table -AutoSize
    }
    else {
        $sortedGroups |
            Select-Object -First 15 @{n = 'SizeMB'; e = { [math]::Round($_.sizeBytes / 1MB, 2) } },
                @{n = 'Count'; e = { $_.count } },
                @{n = 'LogicalMB'; e = { [math]::Round($_.logicalWasteBytes / 1MB, 1) } } |
            Format-Table -AutoSize
    }
}

$sha.Dispose()
