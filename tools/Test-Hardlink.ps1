<#
.SYNOPSIS
  验证 NTFS 硬链接行为（只操作临时目录）。

.DESCRIPTION
  创建 a.txt / b.txt（普通副本）/ c-link.txt（a 的硬链接），然后：
    1. 打印三个文件内容；
    2. 打印 File ID（a 与 c 应相同，b 不同）；
    3. 修改 a，观察 c 一起变、b 不变。

  这就是为什么正式工具默认只对“不会被原地编辑”的媒体/压缩包做硬链接，
  并且必须提供撤销。

.PARAMETER Keep
  保留临时目录（默认测试完删除）。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\tools\Test-Hardlink.ps1
#>
[CmdletBinding()]
param(
    [switch]$Keep
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$tempRoot = [System.IO.Path]::GetTempPath()
$dir = Join-Path $tempRoot ("dun-hardlink-test-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $dir -Force | Out-Null

# 安全兜底：只允许删除临时目录下的内容
if (-not $dir.StartsWith($tempRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "临时目录不在 TEMP 下，拒绝继续: $dir"
}

try {
    $a = Join-Path $dir 'a.txt'
    $b = Join-Path $dir 'b.txt'
    $c = Join-Path $dir 'c-link.txt'

    Set-Content -LiteralPath $a -Value 'hello' -NoNewline
    Copy-Item -LiteralPath $a -Destination $b
    New-Item -ItemType HardLink -Path $c -Target $a | Out-Null

    Write-Host "临时目录: $dir" -ForegroundColor Cyan
    Write-Host ""
    Write-Host "初始内容:" -ForegroundColor Cyan
    Write-Host ("  a = '{0}'" -f (Get-Content -LiteralPath $a -Raw))
    Write-Host ("  b = '{0}'" -f (Get-Content -LiteralPath $b -Raw))
    Write-Host ("  c = '{0}'" -f (Get-Content -LiteralPath $c -Raw))

    Write-Host ""
    Write-Host "File ID（a 与 c 应相同）:" -ForegroundColor Cyan
    & fsutil file queryfileid $a
    & fsutil file queryfileid $c

    Write-Host ""
    Write-Host "a 的硬链接列表:" -ForegroundColor Cyan
    & fsutil hardlink list $a

    Add-Content -LiteralPath $a -Value ' world' -NoNewline

    $aText = Get-Content -LiteralPath $a -Raw
    $bText = Get-Content -LiteralPath $b -Raw
    $cText = Get-Content -LiteralPath $c -Raw

    Write-Host ""
    Write-Host "修改 a 之后:" -ForegroundColor Cyan
    Write-Host ("  a = '{0}'" -f $aText)
    Write-Host ("  b = '{0}'" -f $bText)
    Write-Host ("  c = '{0}'" -f $cText)

    if ($aText -ne 'hello world') { throw "a 内容异常: $aText" }
    if ($bText -ne 'hello') { throw "b 不应变化，实际: $bText" }
    if ($cText -ne 'hello world') { throw "c 应随 a 变化，实际: $cText" }

    Write-Host ""
    Write-Host "结论：a 与 c 共享同一份数据；b 是独立副本。" -ForegroundColor Green
    Write-Host "所以：硬链接只适合不会被原地编辑的文件；文档类默认不做。" -ForegroundColor Yellow
}
finally {
    if ($Keep) {
        Write-Host "已保留临时目录: $dir" -ForegroundColor Yellow
    }
    else {
        Remove-Item -LiteralPath $dir -Recurse -Force -ErrorAction SilentlyContinue
    }
}
