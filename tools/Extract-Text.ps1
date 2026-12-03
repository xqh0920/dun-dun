<#
.SYNOPSIS
  Extract plain text from a local DOCX/XLSX/PPTX file.
  No network, no Office installation, no macro execution.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\tools\Extract-Text.ps1 -Path .\doc.docx
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Path
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)

try {
    if (-not (Test-Path -LiteralPath $Path)) {
        throw "File not found: $Path"
    }

    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem

    $ext = [System.IO.Path]::GetExtension($Path).ToLowerInvariant()
    $zip = [System.IO.Compression.ZipFile]::OpenRead($Path)
    try {
        if ($ext -eq '.docx') {
            $entry = $zip.GetEntry('word/document.xml')
            if (-not $entry) { throw 'Not a DOCX document.' }
            $reader = New-Object System.IO.StreamReader($entry.Open(), [System.Text.Encoding]::UTF8)
            try { $xmlText = $reader.ReadToEnd() } finally { $reader.Dispose() }
            $xml = New-Object System.Xml.XmlDocument
            $xml.LoadXml($xmlText)
            $ns = New-Object System.Xml.XmlNamespaceManager($xml.NameTable)
            $ns.AddNamespace('w', 'http://schemas.openxmlformats.org/wordprocessingml/2006/main')
            foreach ($p in $xml.SelectNodes('//w:p', $ns)) {
                $texts = $p.SelectNodes('.//w:t', $ns) | ForEach-Object { $_.InnerText }
                if ($texts) { ($texts -join '') }
            }
        } elseif ($ext -eq '.pptx') {
            $slides = $zip.Entries | Where-Object { $_.FullName -match '^ppt/slides/slide[0-9]+\.xml$' } |
                Sort-Object FullName
            foreach ($entry in $slides) {
                $reader = New-Object System.IO.StreamReader($entry.Open(), [System.Text.Encoding]::UTF8)
                try { $xmlText = $reader.ReadToEnd() } finally { $reader.Dispose() }
                $xml = New-Object System.Xml.XmlDocument
                $xml.LoadXml($xmlText)
                $ns = New-Object System.Xml.XmlNamespaceManager($xml.NameTable)
                $ns.AddNamespace('a', 'http://schemas.openxmlformats.org/drawingml/2006/main')
                $texts = $xml.SelectNodes('//a:t', $ns) | ForEach-Object { $_.InnerText }
                if ($texts) { ($texts -join ' ') }
            }
        } elseif ($ext -eq '.xlsx') {
            $shared = @()
            $sharedEntry = $zip.GetEntry('xl/sharedStrings.xml')
            if ($sharedEntry) {
                $reader = New-Object System.IO.StreamReader($sharedEntry.Open(), [System.Text.Encoding]::UTF8)
                try { $xmlText = $reader.ReadToEnd() } finally { $reader.Dispose() }
                $xml = New-Object System.Xml.XmlDocument
                $xml.LoadXml($xmlText)
                $ns = New-Object System.Xml.XmlNamespaceManager($xml.NameTable)
                $ns.AddNamespace('x', 'http://schemas.openxmlformats.org/spreadsheetml/2006/main')
                $shared = @($xml.SelectNodes('//x:si', $ns) | ForEach-Object {
                    ($_.SelectNodes('.//x:t', $ns) | ForEach-Object { $_.InnerText }) -join ''
                })
            }
            $sheets = $zip.Entries | Where-Object { $_.FullName -match '^xl/worksheets/sheet[0-9]+\.xml$' } |
                Sort-Object FullName
            foreach ($entry in $sheets) {
                $reader = New-Object System.IO.StreamReader($entry.Open(), [System.Text.Encoding]::UTF8)
                try { $xmlText = $reader.ReadToEnd() } finally { $reader.Dispose() }
                $xml = New-Object System.Xml.XmlDocument
                $xml.LoadXml($xmlText)
                $ns = New-Object System.Xml.XmlNamespaceManager($xml.NameTable)
                $ns.AddNamespace('x', 'http://schemas.openxmlformats.org/spreadsheetml/2006/main')
                foreach ($row in $xml.SelectNodes('//x:row', $ns)) {
                    $values = foreach ($cell in $row.SelectNodes('x:c', $ns)) {
                        $type = $cell.GetAttribute('t')
                        $valueNode = $cell.SelectSingleNode('x:v', $ns)
                        if (-not $valueNode) { continue }
                        if ($type -eq 's') {
                            $idx = [int]$valueNode.InnerText
                            if ($idx -ge 0 -and $idx -lt $shared.Count) { $shared[$idx] }
                        } else {
                            $valueNode.InnerText
                        }
                    }
                    if ($values) { ($values -join "`t") }
                }
            }
        } else {
            throw 'Only .docx, .xlsx and .pptx are supported by this extractor.'
        }
    } finally {
        $zip.Dispose()
    }
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}
