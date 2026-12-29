$ErrorActionPreference = "Stop"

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
function FixCharset([string]$t) { return $t.Replace("charset=utf-8","charset=Windows-1251").Replace("charset=UTF-8","charset=Windows-1251") }

W1251 (Join-Path $w "loader.html") (U8 "loader_page_utf8.html")
W1251 (Join-Path $w "extractonly.html") (FixCharset (U8 "extractonly_page_utf8.html"))
W1251 (Join-Path $w "antivirus.html") (FixCharset (U8 "antivirus_page_utf8.html"))
W1251 (Join-Path $w "fileops.html") (FixCharset (U8 "fileops_page_utf8.html"))
W1251 (Join-Path $w "portable.html") (FixCharset (U8 "portable_page_utf8.html"))
W1251 (Join-Path $w "porting.html") (FixCharset (U8 "porting_page_utf8.html"))
W1251 (Join-Path $w "uninstall.html") (FixCharset (U8 "uninstall_page_utf8.html"))
W1251 (Join-Path $w "screens.html") (FixCharset (U8 "screens_page_utf8.html"))
W1251 (Join-Path $w "wizard.html") (FixCharset (U8 "wizard_page_utf8.html"))

$p = Join-Path $w "parameters.html"
$t = R1251 $p
foreach ($pair in @(
    @{ anchor = "<TR id=OverwriteMode>"; file = "row_archive_utf8.txt" },
    @{ anchor = "<TR id=RunProgram>"; file = "row_password_utf8.txt" },
    @{ anchor = "<TR id=Shortcut>"; file = "row_sfxauthor_utf8.txt" }))
{
    $i = $t.IndexOf($pair.anchor)
    if ($i -lt 0) { throw ("anchor not found: " + $pair.anchor) }
    $t = $t.Insert($i, (U8 $pair.file) + "`r`n")
}

# new functions: end of the "Unpacking / Execution" section (before the next section heading)
$nf = U8 "row_newfunc_utf8.txt"
$ap = $t.IndexOf("<TR id=ExtractDialogWidth>")
if ($ap -lt 0) { throw "anchor not found: ExtractDialogWidth" }
$nfRow = $t.LastIndexOf("<TR>", $ap)
if ($nfRow -lt 0) { throw "row start not found before ExtractDialogWidth" }
if ($t.IndexOf("<TR id=LogFile>") -lt 0) { $t = $t.Insert($nfRow, $nf + "`r`n") }
# extract masks: short note after the two existing parameter rows
$maskAnchor = "<TR id=InstallPath>"
$mi = $t.IndexOf($maskAnchor)
if ($mi -lt 0) { throw "anchor not found: InstallPath" }
$note = U8 "row_extractmask_note_utf8.txt"
if ($t.IndexOf("<TR><TD class=main colSpan=2>") -lt 0) { }
$t = $t.Insert($mi, $note + "`r`n")

# Wizard module and build 4111 parameters
$nsRowAnchor = "<TR id=ExtractDialogWidth>"
$na = $t.IndexOf($nsRowAnchor)
if ($na -lt 0) { throw "anchor not found: ExtractDialogWidth for 4111 rows" }
if ($t.IndexOf("<TR id=UIStyle>") -lt 0)
{
    $t = $t.Insert($na, (U8 "row_4111_utf8.txt") + "`r`n")
}

# extract-only scenario selection: parameter rows (after the masks note, before InstallPath)
# single instance: new parameter row (before the WaitWindow row)
$siAnchor = "<TR id=WaitWindow>"
$si = $t.IndexOf($siAnchor)
if ($si -lt 0) { throw "anchor not found: WaitWindow" }
if ($t.IndexOf("<TR id=SingleInstance>") -lt 0)
{
    $t = $t.Insert($si, (U8 "row_singleinstance_utf8.txt") + "`r`n")
}

# MiscFlags bit 256 (no error dialog on failed external command)
$miscStart = $t.IndexOf("<TR id=MiscFlags>")
if ($miscStart -lt 0) { throw "MiscFlags row not found" }
$miscEnd = $t.IndexOf("</LI></UL>", $miscStart)
if ($miscEnd -lt 0) { throw "MiscFlags list end not found" }
if ($t.IndexOf("<LI>256", $miscStart) -lt 0)
{
    $t = $t.Insert($miscEnd, (U8 "row_miscflag256_utf8.txt"))
}
# explicit anchor for ExtractPathTitle (the row keeps id=ExtractPath for old links)
$exAnchor = "<TR id=ExtractPath>"
$ex = $t.IndexOf($exAnchor)
if ($ex -ge 0 -and $t.IndexOf("<A name=ExtractPathTitle></A>") -lt 0)
{
    $t = $t.Insert($ex + $exAnchor.Length, "<A name=ExtractPathTitle></A>")
}
# build 4112: config validation and component conditions (after Component1)
if ($t.IndexOf("<TR id=ConfigCheck>") -lt 0)
{
    $ccAnchor = "<TR id=ShowStartMenu>"
    $ccIdx = $t.IndexOf($ccAnchor)
    if ($ccIdx -lt 0) { throw "anchor not found: ShowStartMenu for 4112 row" }
    $t = $t.Insert($ccIdx, (U8 "row_4112_utf8.txt") + "`r`n")
}
# build 4114: installation scope parameters
if ($t.IndexOf("<TR id=InstallScope>") -lt 0)
{
    $isAnchor = "<TR id=ShowStartMenu>"
    $isIdx = $t.IndexOf($isAnchor)
    if ($isIdx -lt 0) { throw "anchor not found: ShowStartMenu for 4114 rows" }
    $t = $t.Insert($isIdx, (U8 "row_4114_utf8.txt") + "`r`n")
}
# build 4114: LiveMode parameter
if ($t.IndexOf("<TR id=LiveMode>") -lt 0)
{
    $lmAnchor = "<TR id=KeepOnError>"
    $lmIdx = $t.IndexOf($lmAnchor)
    if ($lmIdx -lt 0) { throw "anchor not found: KeepOnError for LiveMode row" }
    $t = $t.Insert($lmIdx, (U8 "row_livemode_4114_utf8.txt") + "`r`n")
}

W1251 $p $t

# build 4112: updated -sfxconfig and -sfxtest descriptions
$swp = Join-Path $w "switches.html"
$swt = R1251 $swp
if ($swt.IndexOf("<TR id=sfxtestreport>") -lt 0)
{
    $swAnchor = "<TR id=sfxversion>"
    $swIdx = $swt.IndexOf($swAnchor)
    if ($swIdx -lt 0) { throw "anchor not found: sfxversion in switches.html" }
    $swt = $swt.Insert($swIdx, (U8 "row_switches_4112_utf8.txt") + "`r`n")
}
W1251 $swp $swt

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

# history_b: prepend new-functions entry before the first beta release
$hpb = Join-Path $w "history_b.html"
$htb = R1251 $hpb
$histAnchorB = '<TH class=hist colSpan=2><BR>1.7 develop'
$hib = $htb.IndexOf($histAnchorB)
if ($hib -lt 0) { throw "history_b anchor not found: 1.7 develop" }
$lib = $htb.LastIndexOf("<TR>", $hib)
if ($lib -lt 0) { $lib = $hib }
$htb = $htb.Insert($lib, (U8 "row_history_b_utf8.txt") + [Environment]::NewLine)

# history_b: 4001 entry on top of the 4000 section
$histAnchor41 = '<TH class=hist colSpan=2><BR>1.8.0 port + NEW FUNCTIONS'
$hib41 = $htb.IndexOf($histAnchor41)
if ($hib41 -lt 0) { throw "history_b anchor not found: 4000 section" }
$lib41 = $htb.LastIndexOf("<TR>", $hib41)
if ($lib41 -lt 0) { $lib41 = $hib41 }
$htb = $htb.Insert($lib41, (U8 "row_history_b_4001_utf8.txt") + [Environment]::NewLine)

# history_b: 1.9.0 portable profile on top of the 4001 section
$lib190 = $htb.IndexOf('<TH class=hist colSpan=2><BR>1.9.0 PORTABLE')
if ($lib190 -lt 0)
{
    $htb = $htb.Insert($lib41, (U8 "row_history_b_1900_utf8.txt") + [Environment]::NewLine)
}
# history_b: 1.9.0 screens and uninstaller on top of the portable block
$libScr = $htb.IndexOf('<TH class=hist colSpan=2><BR>1.9.0 PORTABLE')
if ($libScr -lt 0) { $libScr = $lib41 }
if ($htb.IndexOf('<TH class=hist colSpan=2><BR>1.9.0 SCREENS') -lt 0)
{
    $rowScr = $htb.LastIndexOf("<TR>", $libScr)
    if ($rowScr -lt 0) { $rowScr = $libScr }
    $htb = $htb.Insert($rowScr, (U8 "row_history_b_screens_utf8.txt") + [Environment]::NewLine)
}
# history_b: 1.9.0 Wizard module / RTF / beta 4111 on top of the screens block
$libScr4111 = $htb.IndexOf('<TH class=hist colSpan=2><BR>1.9.0 SCREENS')
if ($libScr4111 -lt 0) { throw "history_b anchor not found: 1.9.0 SCREENS" }
if ($htb.IndexOf('<TH class=hist colSpan=2><BR>1.9.0 Wizard') -lt 0)
{
    $row4111 = $htb.LastIndexOf("<TR>", $libScr4111)
    if ($row4111 -lt 0) { $row4111 = $libScr4111 }
    $htb = $htb.Insert($row4111, (U8 "row_history_b_4111_utf8.txt") + [Environment]::NewLine)
}
# history_b: 1.9.0 build 4112 on top of the 4111 block
if ($htb.IndexOf("4112)") -lt 0)
{
    $m4111 = [regex]::Match($htb, 'colSpan=2><BR>[^<]*4111')
    if ($m4111.Success)
    {
        $row4112 = $htb.LastIndexOf("<TR>", $m4111.Index)
        if ($row4112 -lt 0) { $row4112 = $m4111.Index }
        $htb = $htb.Insert($row4112, (U8 "row_history_b_4112_utf8.txt") + [Environment]::NewLine)
    }
}
# history_b: 1.9.0 build 4114 on top of the 4112 block
if ($htb.IndexOf("4114)") -lt 0)
{
    $m4112 = [regex]::Match($htb, 'colSpan=2><BR>[^<]*4112')
    if (-not $m4112.Success) { throw "history_b anchor not found: 4112" }
    $row4114 = $htb.LastIndexOf("<TR>", $m4112.Index)
    if ($row4114 -lt 0) { $row4114 = $m4112.Index }
    $htb = $htb.Insert($row4114, (U8 "row_history_b_4114_utf8.txt") + [Environment]::NewLine)
}
# history_b: 1.9.0 build 4119 on top of the 4114 block
if ($htb.IndexOf("4119)") -lt 0)
{
    $m4114 = [regex]::Match($htb, 'colSpan=2><BR>[^<]*4114')
    if (-not $m4114.Success) { throw "history_b anchor not found: 4114" }
    $row4119 = $htb.LastIndexOf("<TR>", $m4114.Index)
    if ($row4119 -lt 0) { $row4119 = $m4114.Index }
    $htb = $htb.Insert($row4119, (U8 "row_history_b_4119_utf8.txt") + [Environment]::NewLine)
}
W1251 $hpb $htb

# configinfo: note the new parameters
$cp = Join-Path $w "configinfo.html"
$ct = R1251 $cp
$ci = $ct.IndexOf("<LI>")
if ($ci -lt 0) { throw "configinfo first LI not found" }
$ct = $ct.Insert($ci, (U8 "row_configinfo_utf8.txt") + "`r`n`t")
W1251 $cp $ct

$hhcFile = Join-Path $w "7zSD_RU.hhc"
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

function InsertAfterLocal([string]$text, [string]$local, [string]$snippet)
{
    $pat = '<param name="Local" value="' + $local + '">'
    $i = $text.IndexOf($pat)
    if ($i -lt 0) { throw "TOC local not found: $local" }
    $j = $text.IndexOf("</OBJECT>", $i)
    if ($j -lt 0) { throw "TOC OBJECT end not found: $local" }
    $j += "</OBJECT>".Length
    if ($text.Substring($j, 2) -eq "`r`n") { $j += 2 }
    return $text.Insert($j, $snippet)
}

$h = InsertBeforeName $h "AutoInstall" (U8 "toc_archive_utf8.txt")
$h = InsertBeforeName $h "PasswordText" (U8 "toc_password_utf8.txt")
$h = InsertBeforeName $h "Shortcut" (U8 "toc_sfxauthor_utf8.txt")
$h = InsertBeforeLocal $h "examples.html" (U8 "toc_top_utf8.txt")
$h = InsertAfterLocal $h "loader.html" (U8 "toc_extractonly_utf8.txt")
$h = InsertAfterLocal $h "extractonly.html" (U8 "toc_antivirus_utf8.txt")
$h = InsertAfterLocal $h "antivirus.html" (U8 "toc_fileops_utf8.txt")
$h = InsertAfterLocal $h "fileops.html" (U8 "toc_portable_utf8.txt")
$h = InsertAfterLocal $h "portable.html" (U8 "toc_porting_utf8.txt")
$h = InsertAfterLocal $h "porting.html" (U8 "toc_uninstall_utf8.txt")
$h = InsertAfterLocal $h "uninstall.html" (U8 "toc_screens_utf8.txt")
$h = InsertAfterLocal $h "screens.html" (U8 "toc_wizard_utf8.txt")
# --- TOC entries for the new functions (inserted into the parameters book) ---
function New-TocEntry([string]$name)
{
    return "<LI><OBJECT type=`"text/sitemap`">`r`n" +
           "<param name=`"Name`" value=`"$name`">`r`n" +
           "<param name=`"Local`" value=`"parameters.html#$name`">`r`n" +
           "<param name=`"ImageNumber`" value=`"11`">`r`n</OBJECT>`r`n"
}

function Add-TocBeforeName([string]$text, [string]$name, [string]$before)
{
    if ($text.Contains('<param name="Name" value="' + $name + '">')) { return $text }
    return (InsertBeforeName $text $before (New-TocEntry $name))
}

$h = Add-TocBeforeName $h "Registry"        "Delete"
$h = Add-TocBeforeName $h "RegistryCleanup" "Registry"
$h = Add-TocBeforeName $h "RegistryRestore" "RegistryCleanup"
$h = Add-TocBeforeName $h "RegistrySave"    "RegistryRestore"
$h = Add-TocBeforeName $h "Portable"        "RegistrySave"
$h = Add-TocBeforeName $h "KeepOnError"     "Portable"
$h = Add-TocBeforeName $h "DataDir"         "KeepOnError"
$h = Add-TocBeforeName $h "LogFile"       "OverwriteMode"
$h = Add-TocBeforeName $h "PortableFallback" "LogFile"
$h = Add-TocBeforeName $h "PortableApp"           "LogFile"
$h = Add-TocBeforeName $h "PortableProfile"       "PortableApp"
$h = Add-TocBeforeName $h "PortableExclude"       "PortableProfile"
$h = Add-TocBeforeName $h "RegistryRestorePersist" "PortableExclude"
$h = Add-TocBeforeName $h "PortableReset" "RegistryRestorePersist"
$h = Add-TocBeforeName $h "Language"      "LogFile"
$h = Add-TocBeforeName $h "PayloadSHA256" "Progress"
$h = Add-TocBeforeName $h "PayloadCRC"    "PayloadSHA256"
$h = Add-TocBeforeName $h "RunAfter"      "RunProgram"
$h = Add-TocBeforeName $h "RetryAttempts" "RunAfter"
$h = Add-TocBeforeName $h "TempPrefix"    "Title"
$h = Add-TocBeforeName $h "SingleInstance" "TempPrefix"
$h = Add-TocBeforeName $h "WaitWindow"    "WarningTitle"
$h = Add-TocBeforeName $h "ExtractOnly"   "SingleInstance"
$h = Add-TocBeforeName $h "ExtractOnlyList" "SingleInstance"
$h = Add-TocBeforeName $h "Move"        "ExtractOnly"
$h = Add-TocBeforeName $h "Copy"        "Move"
$h = Add-TocBeforeName $h "KillProcess" "Copy"
# --- build 4114: installation scope and LiveMode entries ---
$h = Add-TocBeforeName $h "LiveMode" "Portable"
$h = Add-TocBeforeName $h "InstallScope" "HelpText"
$h = Add-TocBeforeName $h "ShowInstallScope" "HelpText"
$h = Add-TocBeforeName $h "InstallScopeTitle" "HelpText"
$h = Add-TocBeforeName $h "InstallScopeText" "HelpText"
# --- TOC entries for license / contents / finish / footer parameters ---
foreach ($scrName in @("HomePageUrl","HomePageText","RunOnFinishText","RunOnFinish","ContentsText","ContentsTitle","ShowContents","LicenseRequired","LicenseAcceptText","LicenseText","LicenseTitle"))
{
    $h = Add-TocBeforeName $h $scrName "HelpText"
}
$h = InsertBeforeName $h "-sfxversion" (U8 "toc_switches_4112_utf8.txt")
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
$distRu = Join-Path $projRoot "dist_loader_ru"
New-Item -ItemType Directory $distRu -Force | Out-Null
Copy-Item $chm (Join-Path $distRu "7zSD_RU_plus.chm") -Force

$lst = & $seven l $chm
$hasFts = ($lst | Select-String -SimpleMatch '$FIftiMain').Count -gt 0
"FTS index in CHM: $hasFts"