$ErrorActionPreference = "Continue"

. (Join-Path $PSScriptRoot "..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$root = Join-Path $projRoot "help"
$orig = Join-Path $root "chm_src\7zSD_RU.chm"
$w = Join-Path $root "chm_work"
$src = Join-Path $root "chm_new"
$hhc = Get-SfxHhcPath -ProjectRoot $projRoot
$seven = Get-Sfx7zPath
$enc = [Text.Encoding]::GetEncoding(1251)

Remove-Item $w -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $w -Force | Out-Null
& $seven x $orig "-o$w" -y | Out-Null
if (-not (Test-Path (Join-Path $w "parameters.html"))) { throw "extract failed" }

function U8([string]$name) { return [IO.File]::ReadAllText((Join-Path $src $name), [Text.Encoding]::UTF8) }
function R1251([string]$p) { return $enc.GetString([IO.File]::ReadAllBytes($p)) }
function W1251([string]$p, [string]$t) { [IO.File]::WriteAllBytes($p, $enc.GetBytes($t)) }

W1251 (Join-Path $w "loader.html") (U8 "loader_page_utf8.html")

$p = Join-Path $w "parameters.html"
$t = R1251 $p
foreach ($pair in @(
    @{ anchor = "<TR id=OverwriteMode>"; file = "row_archive_utf8.txt" },
    @{ anchor = "<TR id=PasswordText>"; file = "row_password_utf8.txt" },
    @{ anchor = "<TR id=PasswordTitle>"; file = "row_sfxauthor_utf8.txt" },
    @{ anchor = "<TR id=HelpText>"; file = "row_newfunc_utf8.txt" }))
{
    $i = $t.IndexOf($pair.anchor)
    if ($i -lt 0) { throw ("anchor not found: " + $pair.anchor) }
    $t = $t.Insert($i, (U8 $pair.file) + "`r`n")
}
W1251 $p $t

# history: prepend new-functions entry before the first stable release
$hp = Join-Path $w "history_s.html"
$ht = R1251 $hp
$histAnchor = "<br>1.6.2 Release"
$hi = $ht.IndexOf($histAnchor)
if ($hi -lt 0) { throw "history anchor not found: 1.6.2 Release" }
$li = $ht.LastIndexOf("<TR>", $hi)
if ($li -lt 0) { $li = $hi }
$ht = $ht.Insert($li, (U8 "row_history_utf8.txt") + [Environment]::NewLine)
W1251 $hp $ht

$h = R1251 $hhcFile

function InsertBeforeName([string]$text, [string]$name, [string]$snippet)
{
    $pat = '<param name="Name" value="' + $name + '">'
    $i = $text.IndexOf($pat)
    if ($i -lt 0) { throw "TOC name not found: $name" }
    $j = $text.LastIndexOf("<LI>", $i)
    if ($j -lt 0) { throw "TOC LI not found: $name" }
    return $text.Insert($j, $snippet)
}

function InsertBeforeLocal([string]$text, [string]$local, [string]$snippet)
{
    $pat = '<param name="Local" value="' + $local + '">'
    $i = $text.IndexOf($pat)
    if ($i -lt 0) { throw "TOC local not found: $local" }
    $j = $text.LastIndexOf("<LI>", $i)
    if ($j -lt 0) { throw "TOC LI not found: $local" }
    return $text.Insert($j, $snippet)
}

$h = InsertBeforeName $h "AutoInstall" (U8 "toc_archive_utf8.txt")
$h = InsertBeforeName $h "PasswordText" (U8 "toc_password_utf8.txt")
$h = InsertBeforeName $h "Shortcut" (U8 "toc_sfxauthor_utf8.txt")
$h = InsertBeforeLocal $h "examples.html" (U8 "toc_top_utf8.txt")
W1251 $hhcFile $h

$fts = $false
$dll = Join-Path $env:SystemRoot "SysWOW64\itircl.dll"
$reg = Join-Path $env:SystemRoot "SysWOW64\regsvr32.exe"
if ((Test-Path $dll) -and (Test-Path $reg))
{
    & $reg /s $dll | Out-Null
    if ($LASTEXITCODE -eq 0) { $fts = $true }
}
if (-not $fts)
{
    $dll2 = Join-Path $env:SystemRoot "System32\itircl.dll"
    $reg2 = Join-Path $env:SystemRoot "System32\regsvr32.exe"
    if ((Test-Path $dll2) -and (Test-Path $reg2))
    {
        & $reg2 /s $dll2 | Out-Null
        if ($LASTEXITCODE -eq 0) { $fts = $true }
    }
}
"itircl registered: $fts"

$files = Get-ChildItem $w -Recurse -File | Where-Object {
    ($_.Name -notlike "#*") -and ($_.Name -notlike '$*') -and
    ($_.Extension -in ".html", ".htm", ".png", ".gif", ".jpg", ".jpeg", ".css", ".js")
}
$list = ($files | ForEach-Object { $_.FullName.Substring($w.Length + 1) }) -join "`r`n"
$title = (U8 "title_utf8.txt").Trim()
$hhp = "[OPTIONS]`r`n" +
       "Compatibility=1.1 or later`r`n" +
       "Compiled file=7zSD_RU_plus.chm`r`n" +
       "Contents file=7zSD_RU.hhc`r`n" +
       "Default topic=intro.html`r`n" +
       "Display compile progress=No`r`n" +
       "Language=0x419 Russian (Cyrillic)`r`n" +
       "Title=$title`r`n" +
       "Full-text search=" + ($(if ($fts) { "Yes" } else { "No" })) + "`r`n`r`n" +
       "[FILES]`r`n" + $list + "`r`n"
W1251 (Join-Path $w "7zSD_RU_plus.hhp") $hhp

$chm = Join-Path $w "7zSD_RU_plus.chm"
Remove-Item $chm -Force -ErrorAction SilentlyContinue
Push-Location $w
$log = & $hhc (Join-Path $w "7zSD_RU_plus.hhp") 2>&1
Pop-Location
$log | ForEach-Object { $_.ToString() } | Select-Object -First 12

if (-not (Test-Path $chm)) { throw "CHM not created" }
"CHM size=$((Get-Item $chm).Length)"

$lst = & $seven l $chm
$hasFts = ($lst | Select-String -SimpleMatch '$FIftiMain').Count -gt 0
"FTS index in CHM: $hasFts"
