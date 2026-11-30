$ErrorActionPreference = "Stop"

. (Join-Path $PSScriptRoot "..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$root = Join-Path $projRoot "help"
$distDir = $projRoot
$enc1251 = [Text.Encoding]::GetEncoding(1251)
$utf8bom = New-Object Text.UTF8Encoding($true)

function HtmlToText([string]$html)
{
    $html = [regex]::Replace($html, '(?is)<head.*?</head>', '')
    $html = [regex]::Replace($html, '(?is)<script.*?</script>', '')
    $html = [regex]::Replace($html, '(?is)<style.*?</style>', '')
    $html = [regex]::Replace($html, '(?i)<br\s*/?>', "`n")
    $html = [regex]::Replace($html, '(?i)</p>', "`n`n")
    $html = [regex]::Replace($html, '(?i)</h[1-6]>', "`n`n")
    $html = [regex]::Replace($html, '(?i)<li[^>]*>', '- ')
    $html = [regex]::Replace($html, '(?i)</li>', "`n")
    $html = [regex]::Replace($html, '(?i)</pre>', "`n")
    $html = [regex]::Replace($html, '(?i)</tr>', "`n")
    $html = [regex]::Replace($html, '(?i)</td>', '  ')
    $html = [regex]::Replace($html, '(?i)<[^>]+>', '')
    $html = $html.Replace('&nbsp;', ' ')
    $html = [regex]::Replace($html, '&#(\d+);', { param($m) [string][char][int]$m.Groups[1].Value })
    $html = $html.Replace('&amp;', '&').Replace('&lt;', '<').Replace('&gt;', '>')
    $html = $html.Replace('&quot;', '"').Replace('&apos;', "'")
    $html = $html.Replace('&mdash;', [string][char]0x2014).Replace('&ndash;', [string][char]0x2013)
    $html = $html.Replace('&laquo;', [string][char]0x00AB).Replace('&raquo;', [string][char]0x00BB)
    $html = $html.Replace('&copy;', [string][char]0x00A9).Replace('&reg;', [string][char]0x00AE).Replace('&hellip;', [string][char]0x2026)

    $lines = $html -split "`r?`n"
    $out = New-Object System.Collections.Generic.List[string]
    $blank = 0
    foreach ($ln in $lines)
    {
        $t = $ln.Trim()
        if ($t.Length -eq 0) { $blank++ }
        else
        {
            if ($blank -gt 0 -and $out.Count -gt 0) { $out.Add('') }
            $blank = 0
            $out.Add($t)
        }
    }
    return ($out -join "`r`n")
}

function Build-Txt([string]$src, [string]$headerFile, [string]$pagesFile, [string]$outFile)
{
    $header = [IO.File]::ReadAllText($headerFile, [Text.Encoding]::UTF8).TrimEnd()
    $pageLines = [IO.File]::ReadAllLines($pagesFile, [Text.Encoding]::UTF8)

    $sb = New-Object System.Text.StringBuilder
    [void]$sb.AppendLine($header)
    [void]$sb.AppendLine()
    [void]$sb.AppendLine()

    foreach ($line in $pageLines)
    {
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        $parts = $line -split "`t", 2
        $file = $parts[0].Trim()
        $name = $parts[1].Trim()
        $path = Join-Path $src $file
        if (-not (Test-Path $path)) { continue }
        $html = $enc1251.GetString([IO.File]::ReadAllBytes($path))
        $text = HtmlToText $html
        [void]$sb.AppendLine(('=' * 72))
        [void]$sb.AppendLine($name)
        [void]$sb.AppendLine(('=' * 72))
        [void]$sb.AppendLine()
        [void]$sb.AppendLine($text.Trim())
        [void]$sb.AppendLine()
    }

    $textOut = $sb.ToString() -replace "(`r`n){3,}", "`r`n`r`n"
    [IO.File]::WriteAllText($outFile, $textOut, $utf8bom)
    "written: $outFile  size=$((Get-Item $outFile).Length)"
    "lines: $((Get-Content $outFile).Count)"
}

Build-Txt (Join-Path $root "chm_work") (Join-Path $root "chm_new\txt_header_utf8.txt") (Join-Path $root "chm_new\txt_pages_utf8.txt") (Join-Path $distDir "dist_loader_ru\7zSD_RU_plus.txt")
Build-Txt (Join-Path $root "chm_en_work") (Join-Path $root "chm_new\txt_header_en_utf8.txt") (Join-Path $root "chm_new\txt_pages_en_utf8.txt") (Join-Path $distDir "dist_loader_en\7zSD_EN_plus.txt")