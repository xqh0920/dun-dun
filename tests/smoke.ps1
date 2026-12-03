<#
.SYNOPSIS
  Local/CI smoke tests for DunDun. Read-only against a temporary directory.

.EXAMPLE
  .\tests\smoke.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$dunscan = Join-Path $root 'build\dunscan.exe'
$dist = Join-Path $root 'skeleton-widgets\dist'
$tmp = Join-Path $env:TEMP ('DunDunSmoke-' + [guid]::NewGuid().ToString('N'))
$failures = New-Object System.Collections.Generic.List[string]

function Check([bool]$condition, [string]$message) {
    if (-not $condition) {
        $failures.Add($message)
        Write-Host "FAIL  $message" -ForegroundColor Red
    } else {
        Write-Host "ok    $message" -ForegroundColor Green
    }
}

try {
    New-Item -ItemType Directory -Path $tmp -Force | Out-Null

    Check (Test-Path -LiteralPath $dunscan) "dunscan.exe exists: $dunscan"
    Check (Test-Path -LiteralPath (Join-Path $dist 'DunDun.exe')) 'DunDun.exe exists in dist'
    Check (Test-Path -LiteralPath (Join-Path $dist 'platforms\qwindows.dll')) 'Qt platform plugin deployed'
    Check (Test-Path -LiteralPath (Join-Path $dist 'assets\pet3d\idle_00.png')) 'Comi idle frame deployed'
    Check (Test-Path -LiteralPath (Join-Path $dist 'assets\pet3d\animation.json')) 'Comi animation manifest deployed'

    $a = Join-Path $tmp 'a.txt'
    $b = Join-Path $tmp 'b.txt'
    $c = Join-Path $tmp 'unique.txt'
    Set-Content -LiteralPath $a -Value 'DunDun smoke test payload' -Encoding UTF8
    Copy-Item -LiteralPath $a -Destination $b -Force
    Set-Content -LiteralPath $c -Value 'different payload' -Encoding UTF8

    $csv = Join-Path $tmp 'dups.csv'
    & $dunscan dups $tmp 0 $csv --no-cache 2>&1 | Out-Null
    Check ($LASTEXITCODE -eq 0) "dunscan dups exit code = 0 (got $LASTEXITCODE)"
    Check (Test-Path -LiteralPath $csv) 'dups CSV created'
    if (Test-Path -LiteralPath $csv) {
        $text = Get-Content -LiteralPath $csv -Raw
        Check ($text -match 'a\.txt') 'dups CSV contains a.txt'
        Check ($text -match 'b\.txt') 'dups CSV contains b.txt'
        Check ($text -notmatch 'unique\.txt') 'dups CSV excludes unique.txt'
    }

    $spaceCsv = Join-Path $tmp 'space.csv'
    & $dunscan space $tmp 5 $spaceCsv 2>&1 | Out-Null
    Check ($LASTEXITCODE -eq 0) "dunscan space exit code = 0 (got $LASTEXITCODE)"
    Check (Test-Path -LiteralPath $spaceCsv) 'space CSV created'

    $db = Join-Path $tmp 'index.db'
    & $dunscan index $tmp --db $db 2>&1 | Out-Null
    Check ($LASTEXITCODE -eq 0) "dunscan index exit code = 0 (got $LASTEXITCODE)"
    Check (Test-Path -LiteralPath $db) 'index database created'
    if (Test-Path -LiteralPath $db) {
        Check ((Get-Item -LiteralPath $db).Length -gt 0) 'index database is non-empty'
    }
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}

if ($failures.Count -gt 0) {
    Write-Host ""
    Write-Host ("Smoke tests failed: " + $failures.Count) -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "Smoke tests passed." -ForegroundColor Green
exit 0
