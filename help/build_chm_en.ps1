$ErrorActionPreference = "Stop"

. (Join-Path $PSScriptRoot "..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$root = Join-Path $projRoot "help"
$src = Join-Path $root "chm_en_src\html"
$dst = Join-Path $root "chm_en_work"
$enc = [Text.Encoding]::GetEncoding(1251)

# --- дубли в исходнике: предупреждаем до сборки, иначе они молча уедут в CHM ---
function Get-DuplicateMarkers([string]$path, [string]$pattern)
{
    if (-not (Test-Path $path)) { return @() }
    $text = [IO.File]::ReadAllText($path, $enc)
    $items = [regex]::Matches($text, $pattern) | ForEach-Object { $_.Value }
    $dups = @()
    foreach ($g in ($items | Group-Object)) {
        if ($g.Count -gt 1) { $dups += ($g.Name + " x" + $g.Count) }
    }
    return $dups
}

$srcParams = Join-Path $src "parameters.html"
$srcHhc = Join-Path $src "7zSD_EN.hhc"
$dupParams = Get-DuplicateMarkers $srcParams '<TR id="[^"]+">'
$dupHhc = Get-DuplicateMarkers $srcHhc '<param name="Name" value="[^"]+">'
foreach ($d in $dupParams) { Write-Warning ("parameters.html: дубль " + $d) }
foreach ($d in $dupHhc) { Write-Warning ("7zSD_EN.hhc: дубль " + $d) }
if ($dupParams.Count -eq 0 -and $dupHhc.Count -eq 0) { "help-en: исходник без дублей" }
Remove-Item $dst -Recurse -Force -ErrorAction SilentlyContinue
Copy-Item $src $dst -Recurse

function Get-InsertMarker([string]$fragment)
{
    $m = [regex]::Match($fragment, '<TR id="[^"]+"')
    if ($m.Success) { return $m.Value }
    $m = [regex]::Match($fragment, '<B>[^<]+</B>')
    if ($m.Success) { return $m.Value }
    return ''
}

function Insert-Before([string]$path, [string]$anchor, [string]$fragment)
{
    $t = [IO.File]::ReadAllText($path, $enc)
    if ($t.IndexOf($anchor) -lt 0) { throw "anchor not found in $path : $anchor" }
    # idempotent: skip when the fragment is already there (a second run must not duplicate it)
    $marker = Get-InsertMarker $fragment
    if ($marker -ne '' -and $t.IndexOf($marker) -ge 0) { return }
    $t = $t.Replace($anchor, $fragment + "`r`n" + $anchor)
    [IO.File]::WriteAllText($path, $t, $enc)
}

function Insert-After-Local([string]$path, [string]$local, [string]$fragment)
{
    $t = [IO.File]::ReadAllText($path, $enc)
    $pat = '<param name="Local" value="' + [regex]::Escape($local) + '">'
    $i = $t.IndexOf($pat)
    if ($i -lt 0) { throw "toc local not found: $local" }
    $j = $t.IndexOf("</OBJECT>", $i)
    if ($j -lt 0) { throw "toc object end not found: $local" }
    $m = [regex]::Match($fragment, '<param name="Name" value="[^"]+">')
    if ($m.Success -and $t.IndexOf($m.Value) -ge 0) { return }
    $j += "</OBJECT>".Length
    if ($t.Substring($j, 2) -eq "`r`n") { $j += 2 }
    $t = $t.Insert($j, $fragment + "`r`n")
    [IO.File]::WriteAllText($path, $t, $enc)
}

function Insert-Toc([string]$path, [string]$name, [string]$fragment)
{
    $t = [IO.File]::ReadAllText($path, $enc)
    $pattern = '(<LI><OBJECT type="text/sitemap">\s*<param name="Name" value="' + [regex]::Escape($name) + '">)'
    if (-not [regex]::IsMatch($t, $pattern)) { throw "toc anchor not found: $name" }
    # idempotent: skip when this TOC entry already exists
    $m = [regex]::Match($fragment, '<param name="Name" value="[^"]+">')
    if ($m.Success -and $t.IndexOf($m.Value) -ge 0) { return }
    $t = [regex]::Replace($t, $pattern, ($fragment + "`r`n" + '$1'), 1)
    [IO.File]::WriteAllText($path, $t, $enc)
}

$archiveRow = @'
<TR id="Archive">
	<TD class="main"><P><B><tt>Archive</tt>=&quot;path_to_archive&quot;</B></P></TD>
	<TD class="main"><P>Optional path to an external 7z archive used in <A href="loader.html" class="int">loader mode</A>. If an archive is passed on the command line or by drag &amp; drop, that value takes precedence over this parameter.</P>
	<P>Relative paths are resolved against the folder containing the module. The archive is not embedded into the module and can be replaced without rebuilding the loader.</P></TD></TR>
'@

$passwordRow = @'
<TR id="Password">
	<TD class="main"><P><B><tt>Password</tt>=&quot;password&quot;</B></P></TD>
	<TD class="main"><P>Password of the 7z archive. When set, the module extracts the archive without showing the password dialog. The command-line password has priority over this parameter.</P>
	<P>This parameter is an addition of this build. The value is stored in the configuration as plain text and can be displayed with <A href="switches.html#sfxconfig">'-sfxconfig'</A>.</P></TD></TR>
'@

$sfxAuthorRow = @'
<TR id="SfxAuthor">
	<TD class="main"><P><B><tt>SfxAuthor</tt>=&quot;author_code&quot;</B></P></TD>
	<TD class="main"><P>Author code produced by the standard 7zSFX algorithm. If no password is defined (neither on the command line nor by <A href="#Password">'Password'</A>), the code is used as the archive password, exactly as in the original module.</P>
	<P>The code is derived from the public author name and is not a secret; do not use it for protection.</P></TD></TR>
'@

$params = Join-Path $dst "parameters.html"
Insert-Before $params '<TR id="Delete">' $archiveRow
Insert-Before $params '<TR id="RunProgram">' $passwordRow
Insert-Before $params '<TR id="Shortcut">' $sfxAuthorRow

$extractOnlyRow = @'
<TR id="ExtractOnly">
	<TD class="main"><P><B><tt>ExtractOnly</tt>=&quot;folder&quot;</B></P></TD>
	<TD class="main"><P>Selects one scenario inside the container: the given folder becomes the root of the archive and the configuration is read only from it. The name must be relative (no drive, no leading '<tt>\</tt>', no '<tt>..</tt>' components), otherwise the exit code is <tt>4</tt>; an empty folder gives <tt>8</tt>.</P></TD></TR>
'@

$extractOnlyListRow = @'
<TR id="ExtractOnlyList">
	<TD class="main"><P><B><tt>ExtractOnlyList</tt>[=&quot;list.txt&quot;]</B></P></TD>
	<TD class="main"><P>Lists the scenarios found in the container without unpacking anything. Without a value a window with the list is shown (exit code <tt>0</tt>); with a value a <tt>UTF-8</tt> file is written, one folder per line, folders that carry their own configuration are marked '<tt>[config]</tt>'. A write error gives code <tt>4</tt>. The parameter also works from the configuration file.</P>
	<P>Details: <A href="extractonly.html" class="int">Scenarios In One Container</A>.</P></TD></TR>
'@





Insert-Before $params '<TR id="InstallPath">' $extractOnlyRow
Insert-Before $params '<TR id="InstallPath">' $extractOnlyListRow

# Wizard module / build 4111 parameter rows
$rows4111 = [IO.File]::ReadAllText((Join-Path $root "en_rows\rows4111.txt"), [Text.Encoding]::UTF8)
Insert-Before $params '<TR id="HelpText">' $rows4111

# build 4112: configuration validation and component conditions (after Component1)
$rows4112 = [IO.File]::ReadAllText((Join-Path $root "en_rows\rows_4112.txt"), [Text.Encoding]::UTF8)
Insert-Before $params '<TR id="ShowStartMenu">' $rows4112

# build 4114: installation scope and LiveMode parameters
$rows4114 = [IO.File]::ReadAllText((Join-Path $root "en_rows\rows_4114.txt"), [Text.Encoding]::UTF8)
Insert-Before $params '<TR id="ShowStartMenu">' $rows4114
$rowLiveMode = [IO.File]::ReadAllText((Join-Path $root "en_rows\row_livemode_4114.txt"), [Text.Encoding]::UTF8)
Insert-Before $params '<TR id="KeepOnError">' $rowLiveMode

$hhc = Join-Path $dst "7zSD_EN.hhc"

$tocFileOps = (@(
'<LI><OBJECT type="text/sitemap">',
'<param name="Name" value="File Operations">',
'<param name="Local" value="fileops.html">',
'<param name="ImageNumber" value="1">',
'</OBJECT>'
) -join "`r`n")
$history190 = (Get-Content (Join-Path $root "en_rows\history190.txt") -Raw)
$tocPortable = (Get-Content (Join-Path $root "en_rows\toc_portable.txt") -Raw)
$tocPortableParams = (Get-Content (Join-Path $root "en_rows\toc_portable_params.txt") -Raw)
Insert-Toc $hhc "Delete" $tocPortableParams
$tocArchive = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="Archive">
<param name="Local" value="parameters.html#Archive">
<param name="ImageNumber" value="11">
</OBJECT>
'@

$tocPassword = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="Password">
<param name="Local" value="parameters.html#Password">
<param name="ImageNumber" value="11">
</OBJECT>
'@

$tocAuthor = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="SfxAuthor">
<param name="Local" value="parameters.html#SfxAuthor">
<param name="ImageNumber" value="11">
</OBJECT>
'@

$tocLoader = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="Loader Mode">
<param name="Local" value="loader.html">
<param name="ImageNumber" value="1">
</OBJECT>
'@

Insert-Toc $hhc "BeginPrompt" $tocArchive
Insert-Toc $hhc "Progress" $tocPassword
Insert-Toc $hhc "Shortcut" $tocAuthor
Insert-Toc $hhc "Examples" $tocLoader

$tocExtractOnly = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="ExtractOnly">
<param name="Local" value="parameters.html#ExtractOnly">
<param name="ImageNumber" value="11">
</OBJECT>
'@

$tocExtractOnlyList = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="ExtractOnlyList">
<param name="Local" value="parameters.html#ExtractOnlyList">
<param name="ImageNumber" value="11">
</OBJECT>
'@

Insert-Toc $hhc "SingleInstance" $tocExtractOnly
Insert-Toc $hhc "SingleInstance" $tocExtractOnlyList
$tocMove = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="Move">
<param name="Local" value="parameters.html#Move">
<param name="ImageNumber" value="11">
</OBJECT>
'@

$tocCopy = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="Copy">
<param name="Local" value="parameters.html#Copy">
<param name="ImageNumber" value="11">
</OBJECT>
'@

$tocKillProcess = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="KillProcess">
<param name="Local" value="parameters.html#KillProcess">
<param name="ImageNumber" value="11">
</OBJECT>
'@

Insert-Toc $hhc "SingleInstance" $tocMove
Insert-Toc $hhc "SingleInstance" $tocCopy
Insert-Toc $hhc "SingleInstance" $tocKillProcess

$tocScenarios = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="Scenarios In One Container">
<param name="Local" value="extractonly.html">
<param name="ImageNumber" value="1">
</OBJECT>
'@

$tocAntivirus = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="Antivirus False Positives">
<param name="Local" value="antivirus.html">
<param name="ImageNumber" value="1">
</OBJECT>
'@

Insert-Toc $hhc "Examples" $tocScenarios
Insert-Toc $hhc "Examples" $tocAntivirus
$tocPorting = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="Porting Programs">
<param name="Local" value="porting.html">
</OBJECT>
'@

$tocDocs = $tocFileOps + "`r`n" + $tocPortable + "`r`n" + $tocPorting
Insert-Toc $hhc "Examples" $tocDocs
$tocUninstall = (@(
'<LI><OBJECT type="text/sitemap">',
'<param name="Name" value="Uninstaller">',
'<param name="Local" value="uninstall.html">',
'<param name="ImageNumber" value="1">',
'</OBJECT>'
) -join "`r`n")
Insert-Toc $hhc "Examples" $tocUninstall
$tocScreens = (@(
'<LI><OBJECT type="text/sitemap">',
'<param name="Name" value="Installer Screens">',
'<param name="Local" value="screens.html">',
'<param name="ImageNumber" value="1">',
'</OBJECT>'
) -join "`r`n")
Insert-Toc $hhc "Examples" $tocScreens

$tocWizard = @'
<LI><OBJECT type="text/sitemap">
<param name="Name" value="Wizard Module">
<param name="Local" value="wizard.html">
<param name="ImageNumber" value="1">
</OBJECT>
'@
Insert-Toc $hhc "Examples" $tocWizard

# build 4114: installation scope and LiveMode parameter entries
foreach ($pname in @("LiveMode","InstallScope","ShowInstallScope","InstallScopeTitle","InstallScopeText"))
{
    $frag = (@(
        '<LI><OBJECT type="text/sitemap">',
        ('<param name="Name" value="' + $pname + '">'),
        ('<param name="Local" value="parameters.html#' + $pname + '">'),
        '<param name="ImageNumber" value="11">',
        '</OBJECT>'
    ) -join "`r`n")
    Insert-Toc $hhc "HelpText" $frag
}

# license / contents / finish / footer parameter entries (parameters.html anchors)
foreach ($pname in @("HomePageUrl","HomePageText","RunOnFinishText","RunOnFinish","ContentsText","ContentsTitle","ShowContents","LicenseRequired","LicenseAcceptText","LicenseText","LicenseTitle"))
{
    $frag = (@(
        '<LI><OBJECT type="text/sitemap">',
        ('<param name="Name" value="' + $pname + '">'),
        ('<param name="Local" value="parameters.html#' + $pname + '">'),
        '<param name="ImageNumber" value="11">',
        '</OBJECT>'
    ) -join "`r`n")
    Insert-Toc $hhc "HelpText" $frag
}

$introAdd = @'
<HR align=left width="100%">
<P><B>This Build Adds:</B></P>
<UL>
<LI><B>Loader mode</B> - the archive is supplied as a separate file and can be replaced without rebuilding the module. See <A class=int href="loader.html">Loader Mode</A>.
<LI><B>Wizard module</B> - <TT>7zsd_Wizard.sfx</TT> and <TT>7zsd_Wizard_x64.sfx</TT> provide the Wizard-style wizard (<TT>UIStyle</TT>) with language, components, Start Menu and finish pages. See <A class=int href="wizard.html">Wizard Module</A>.
<LI><B>New parameters</B> - <A class=int href="parameters.html#Archive">Archive</A>, <A class=int href="parameters.html#Password">Password</A>, <A class=int href="parameters.html#PasswordWrongText">PasswordWrongText</A>, <A class=int href="parameters.html#SfxAuthor">SfxAuthor</A>, <A class=int href="parameters.html#UIStyle">UIStyle</A>, installation scope parameters <A class=int href="parameters.html#InstallScope">InstallScope</A>, <A class=int href="parameters.html#ShowInstallScope">ShowInstallScope</A>, <A class=int href="parameters.html#InstallScopeTitle">InstallScopeTitle</A>, <A class=int href="parameters.html#InstallScopeText">InstallScopeText</A>, <A class=int href="parameters.html#LiveMode">LiveMode</A> and the Wizard installer parameters.
</UL>
'@

Insert-Before (Join-Path $dst "intro.html") '<P>Modules Exist In Two Versions:</P>' $introAdd

$history4001 = @'
<TR>
    <TH class=hist colSpan=2><BR>1.8.0 port + NEW FUNCTIONS (Build 4001) 30.11.2026</TH></TR>
  <TR>
    <TD class=hist>+</TD>
    <TD class=hist>Parameter '<tt>ExtractOnly</tt>' - one scenario inside a container: the selected folder becomes the root of the archive and the configuration is read only from it</TD></TR>
  <TR>
    <TD class=hist>+</TD>
    <TD class=hist>Parameter '<tt>ExtractOnlyList</tt>' - the list of scenarios in the container (window or UTF-8 file), nothing is unpacked</TD></TR>
  <TR>
    <TD class=hist>+</TD>
    <TD class=hist>Two dialog modules '<tt>7zsd_LZMA_Dialogs</tt>' (x86) and '<tt>7zsd_LZMA_Dialogs_x64</tt>'; 14 modules rebuilt in total (12 standard + 2 dialog)</TD></TR>
    <TR>
    <TD class=hist>+</TD>
    <TD class=hist>Parameters '<tt>Move</tt>' and '<tt>Copy</tt>' - move, rename and copy files and directories without <tt>cmd</tt>; flags <tt>overwrite</tt>, <tt>failifexists</tt>, <tt>allowcopy</tt>, <tt>recursive</tt>, <tt>createpath</tt></TD></TR>
  <TR>
    <TD class=hist>+</TD>
    <TD class=hist>Parameter '<tt>KillProcess</tt>' - closes processes by mask before extraction: <tt>WM_CLOSE</tt> with a timeout or <tt>force</tt>; error <tt>9</tt> with <tt>failifmissing</tt></TD></TR>
  <TR>
    <TD class=hist>+</TD>
    <TD class=hist>Help: page "File operations and process shutdown", "New Functions" section, parameter rows and tree entries; RU/EN updated</TD></TR>
  <TR>
    <TD class=hist>*</TD>
    <TD class=hist>Duplicates of '<tt>Move</tt>', '<tt>Copy</tt>' and '<tt>KillProcess</tt>' removed from the parameter table; the parameters are documented in the "New Functions" section only</TD></TR>
  <TR>
    <TD class=hist>#</TD>
    <TD class=hist>CHM and txt help rebuilt for RU/EN; build released with updated loader archives</TD></TR>
<TR>
    <TD class=hist>#</TD>
    <TD class=hist>Build number raised to 1.8.0.4001; version updated in '<tt>version.h</tt>' and '<tt>SfxBuild.txt</tt>'</TD></TR>
'@

Insert-Before (Join-Path $dst "history_b.html") '<TH class=hist colSpan=2><BR>1.8.0 port + NEW FUNCTIONS (Build 4000)' $history4001
Insert-Before (Join-Path $dst "history_b.html") '<TH class=hist colSpan=2><BR>1.8.0 port + NEW FUNCTIONS (Build 4001)' $history190
$historyScreens = (Get-Content (Join-Path $root "en_rows\history_screens.txt") -Raw)
Insert-Before (Join-Path $dst "history_b.html") '<TH class=hist colSpan=2><BR>1.9.0 PORTABLE PROFILE (Build 4100)' $historyScreens

$history4111 = [IO.File]::ReadAllText((Join-Path $root "en_rows\history_b_4111.txt"), [Text.Encoding]::UTF8)
Insert-Before (Join-Path $dst "history_b.html") '<TH class=hist colSpan=2><BR>1.9.0 SCREENS AND UNINSTALLER' $history4111

# build 4112 history entry
$history4112 = [IO.File]::ReadAllText((Join-Path $root "en_rows\history_b_4112.txt"), [Text.Encoding]::UTF8)
Insert-Before (Join-Path $dst "history_b.html") '<TH class=hist colSpan=2><BR>1.9.0 Wizard MODULE' $history4112

# build 4114 history entry
$history4114 = [IO.File]::ReadAllText((Join-Path $root "en_rows\history_b_4114.txt"), [Text.Encoding]::UTF8)
Insert-Before (Join-Path $dst "history_b.html") '<TH class=hist colSpan=2><BR>1.9.0 CONFIGURATION, COMPONENTS AND TESTS' $history4114

# build 4119 history entry
$history4119 = [IO.File]::ReadAllText((Join-Path $root "en_rows\history_b_4119.txt"), [Text.Encoding]::UTF8)
Insert-Before (Join-Path $dst "history_b.html") '<TH class=hist colSpan=2><BR>1.9.0 INSTALL SCOPE, WIZARD AND LIVEMODE' $history4119

$loaderPage = @'
<!DOCTYPE HTML PUBLIC "-//W3C//DTD HTML 4.01 Transitional//EN">
<HTML><HEAD><meta http-equiv="Content-Language" content="en">
<TITLE>Loader Mode</TITLE>
<META http-equiv=Content-Type content="text/html; charset=Windows-1251">
<LINK href="misc/styles.css" type="text/css" rel=stylesheet>
</HEAD>
<BODY>
<H2>Loader Mode (External Archive)</H2>
<P>In loader mode the module does not contain the payload. The 7z archive is stored next to the loader and is passed as an argument, so the same module can be reused with different archives.</P>
<P>Supported forms:</P>
<UL>
<LI><tt>loader.exe payload.7z</tt> - the archive is passed on the command line
<LI>drag &amp; drop of the archive onto <tt>loader.exe</tt>
<LI><tt>Archive=&quot;payload.7z&quot;</tt> in the configuration file (used when no argument is given)
</UL>
<P><B>File name does not matter.</B> The archive is recognized by its content: the first
six bytes must be the 7z signature (<tt>37 7A BC AF 27 1C</tt>). Any name and extension
works - <tt>payload.7z</tt>, <tt>payload.dat</tt>, <tt>payload_bin</tt>, or a multivolume set
starting with <tt>name.001</tt>. A file with a &quot;.7z&quot; name that is not a 7z archive
is not accepted: the loader reports an open error (exit code 2) and, when
<tt>LogFile</tt> is set, writes &quot;[loader] warning: file has no 7z signature&quot;.</P>
<P>The archive argument is removed from the command line before <tt>RunProgram</tt> is executed, so the payload program does not receive it.</P>

<H3>Building</H3>
<P>Concatenate the module and the configuration. The archive itself is not embedded:</P>
<pre class="pre40">copy /b 7zsd_LZMA.sfx + loader.txt loader.exe</pre>
<P>Use a module that supports the compression method of the archive: <tt>7zsd_LZMA.sfx</tt> handles Copy and LZMA, while LZMA2, Deflate and PPMd need the corresponding module or <tt>7zsd_All.sfx</tt>.</P>

<H3>Configuration</H3>
<pre class="pre40">;!@Install@!UTF-8!
Title=&quot;My loader&quot;
Archive=&quot;payload.7z&quot;
;!@InstallEnd@!</pre>
<P>The first line enables UTF-8 and is required for non-ASCII text; the last line terminates the configuration.</P>

<H3>Installation Configuration Inside The Archive</H3>
<P>If the module finds no configuration after its own body, it looks inside the archive for <tt>*.sfx.config</tt> (for example <tt>app.sfx.config.txt</tt>) and applies it as the installation configuration.</P>

<H3>Notes</H3>
<UL>
<LI>The archive is opened by the same 7-Zip core as a regular SFX archive. Encrypted archives ask for a password unless <A href="parameters.html#Password" class="int">Password</A> or <A href="parameters.html#SfxAuthor" class="int">SfxAuthor</A> is set.
<LI>The module exit code 2 means that the archive could not be opened.
</UL>
</BODY></HTML>
'@

[IO.File]::WriteAllText((Join-Path $dst "loader.html"), $loaderPage, $enc)

$fileList = Get-ChildItem $dst -Recurse -File |
    Where-Object { $_.Extension -in @('.html', '.png', '.gif', '.css') } |
    ForEach-Object { $_.FullName.Substring($dst.Length + 1) }

$hhp = @()
$hhp += '[OPTIONS]'
$hhp += 'Compatibility=1.1 or later'
$hhp += 'Compiled file=7zSD_EN_plus.chm'
$hhp += 'Contents file=7zSD_EN.hhc'
$hhp += 'Default topic=intro.html'
$hhp += 'Display compile progress=No'
$hhp += 'Language=0x409 English (United States)'
$hhp += 'Title=Modified 7z SFX Module (1.9.0 develop build 4119)'
$hhp += 'Full-text search=No'
$hhp += ''
$hhp += '[FILES]'
$hhp += $fileList

[IO.File]::WriteAllText((Join-Path $dst "7zSD_EN_plus.hhp"), ($hhp -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)

$hhcExe = Get-SfxHhcPath -ProjectRoot $projRoot
$chm = Join-Path $dst "7zSD_EN_plus.chm"
Remove-Item $chm -Force -ErrorAction SilentlyContinue
Get-Process hh -ErrorAction SilentlyContinue | ForEach-Object { $_.Kill() }
Start-Sleep -Milliseconds 500

Push-Location $dst
$out = & $hhcExe "7zSD_EN_plus.hhp" 2>&1
$code = $LASTEXITCODE
Pop-Location

# --- контроль после сборки: вставки не должны давать дублей ---
$dstDupParams = Get-DuplicateMarkers (Join-Path $dst "parameters.html") '<TR id="[^"]+">'
$dstDupHhc = Get-DuplicateMarkers (Join-Path $dst "7zSD_EN.hhc") '<param name="Name" value="[^"]+">'
foreach ($d in $dstDupParams) { Write-Warning ("после сборки, parameters.html: дубль " + $d) }
foreach ($d in $dstDupHhc) { Write-Warning ("после сборки, 7zSD_EN.hhc: дубль " + $d) }
if ($dstDupParams.Count -eq 0 -and $dstDupHhc.Count -eq 0) { "help-en: дублей в рабочей копии нет" }
"hhc_exit=$code"
$out | Select-Object -Last 15
if (Test-Path $chm) { "chm: $((Get-Item $chm).Length) bytes"
$distEn = Join-Path $projRoot "dist_loader_en"
New-Item -ItemType Directory $distEn -Force | Out-Null
Copy-Item $chm (Join-Path $distEn "7zSD_EN_plus.chm") -Force } else { "CHM NOT CREATED" }
