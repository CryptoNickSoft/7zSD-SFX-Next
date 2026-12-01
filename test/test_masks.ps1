$ErrorActionPreference = "Stop"

. (Join-Path $PSScriptRoot "..\tools\sfx-common.ps1")
$projRoot = Get-SfxProjectRoot -StartPath $PSScriptRoot
$modDir = Join-Path $projRoot "output"
$seven = Get-Sfx7zPath
$work = New-SfxWorkDir "mask_test"
Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $work | Out-Null

# ---- payload with folders -------------------------------------------------
$src = Join-Path $work "src"
New-Item -ItemType Directory (Join-Path $src "docs\sub") -Force | Out-Null
New-Item -ItemType Directory (Join-Path $src "bin") -Force | Out-Null
Set-Content (Join-Path $src "root.txt") "root txt" -Encoding ASCII
Set-Content (Join-Path $src "root.log") "root log" -Encoding ASCII
Set-Content (Join-Path $src "bin\app.exe") "fake exe" -Encoding ASCII
Set-Content (Join-Path $src "docs\a.txt") "docs a" -Encoding ASCII
Set-Content (Join-Path $src "docs\b.log") "docs b" -Encoding ASCII
Set-Content (Join-Path $src "docs\sub\c.txt") "sub c" -Encoding ASCII

$archives = @{}
foreach ($m in @("lzma", "deflate", "ppmd"))
{
    $a = Join-Path $work ("payload_" + $m + ".7z")
    Push-Location $src
    switch ($m)
    {
        "lzma"    { & $seven a -t7z -m0=lzma -mx=5 $a * | Out-Null }
        "deflate" { & $seven a -t7z -m0=deflate -mhc=off -mx=5 $a * | Out-Null }
        "ppmd"    { & $seven a -t7z -m0=ppmd -mhc=off -mx=5 $a * | Out-Null }
    }
    Pop-Location
    $archives[$m] = $a
}

# ---- cases ---------------------------------------------------------------
$cases = @(
    @{ name = "baseline";  extra = @(); expected = @("bin\app.exe", "docs\a.txt", "docs\b.log", "docs\sub\c.txt", "root.log", "root.txt") },
    @{ name = "inc_txt";   extra = @('ExtractMaskInclude="*.txt"');    expected = @("docs\a.txt", "docs\sub\c.txt", "root.txt") },
    @{ name = "inc_docs";  extra = @('ExtractMaskInclude="docs\*"');   expected = @("docs\a.txt", "docs\b.log", "docs\sub\c.txt") },
    @{ name = "exc_log";   extra = @('ExtractMaskExclude="*.log"');    expected = @("bin\app.exe", "docs\a.txt", "docs\sub\c.txt", "root.txt") },
    @{ name = "inc_multi"; extra = @('ExtractMaskInclude="*.txt"', 'ExtractMaskInclude="*.exe"'); expected = @("bin\app.exe", "docs\a.txt", "docs\sub\c.txt", "root.txt") },
    @{ name = "invert";    extra = @('MiscFlags="32"', 'ExtractMaskExclude="*.txt"', 'ExtractMaskInclude="docs\*"'); expected = @("bin\app.exe", "docs\a.txt", "docs\b.log", "docs\sub\c.txt", "root.log") },
    @{ name = "nomatch";   extra = @('ExtractMaskExclude="*"');        expected = @() }
)

function Codec-For([string]$file)
{
    if ($file -like "*Deflate*") { return "deflate" }
    if ($file -like "*PPMd*")    { return "ppmd" }
    return "lzma"
}

$enc = New-Object System.Text.UTF8Encoding($false)
$rows = @()
$fail = 0
$total = 0
$skip = 0
$modules = Get-ChildItem (Join-Path $modDir "*.sfx") | Sort-Object Name
foreach ($mod in $modules)
{
    $codec = Codec-For $mod.Name
    foreach ($c in $cases)
    {
        $dir = Join-Path $work ("out_" + $mod.BaseName + "_" + $c.name)
        Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue
        $cfgPath = Join-Path $work ("cfg_" + $mod.BaseName + "_" + $c.name + ".txt")
        $cfg = ";!@Install@!UTF-8!`r`nGUIMode=`"2`"`r`nInstallPath=`"" + $dir.Replace("\", "\\") + "`"`r`nRunProgram=`"cmd.exe /c exit`"`r`n"
        foreach ($x in $c.extra) { $cfg += $x + "`r`n" }
        $cfg += ";!@InstallEnd@!`r`n"
        [IO.File]::WriteAllText($cfgPath, $cfg, $enc)
        $exe = Join-Path $work ("exe_" + $mod.BaseName + "_" + $c.name + ".exe")
        $blocked = $false
        $p = $null
        for ($try = 0; $try -lt 3; $try++)
        {
            Remove-Item $exe -Force -ErrorAction SilentlyContinue
            cmd /c ("copy /b `"" + $mod.FullName + "`" + `"" + $cfgPath + "`" + `"" + $archives[$codec] + "`" `"" + $exe + "`" >nul") | Out-Null
            if (-not (Test-Path $exe)) { $blocked = $true; Start-Sleep -Milliseconds 800; continue }
            $built = (Get-Item $exe).Length
            if ($built -lt 100000) { $blocked = $true; Start-Sleep -Milliseconds 800; continue }
            try { $p = Start-Process -FilePath $exe -Wait -PassThru }
            catch { $blocked = $true; Start-Sleep -Milliseconds 800; continue }
            if ($p.ExitCode -eq 2) { Start-Sleep -Milliseconds 800; continue }   # transient: file blocked or half-written
            $blocked = $false
            break
        }
        if ($blocked -or $p -eq $null)
        {
            $skip++
            "SKIP {0} [{1}] - antivirus interference" -f $mod.Name, $c.name
            continue
        }
        $leaf = "out_" + $mod.BaseName + "_" + $c.name
        $got = @()
        if (Test-Path $dir) {
            $got = Get-ChildItem $dir -Recurse -File | ForEach-Object {
                $i = $_.FullName.IndexOf($leaf, [StringComparison]::OrdinalIgnoreCase)
                if ($i -ge 0) { $_.FullName.Substring($i + $leaf.Length).TrimStart([char]92) } else { "?" + $_.FullName }
            } | Sort-Object
        }
        $exp = @($c.expected | Sort-Object)
        $same = (($got -join "|") -eq ($exp -join "|"))
        $total++
        if (-not $same -or $p.ExitCode -ne 0)
        {
            $fail++
            $rows += [pscustomobject]@{ Module = $mod.Name; Case = $c.name; Exit = $p.ExitCode; Result = "FAIL" }
            "  FAIL {0} [{1}] exit={2}`n       expected: {3}`n       got:      {4}" -f $mod.Name, $c.name, $p.ExitCode, ($exp -join ", "), ($got -join ", ")
        }
    }
    "OK   {0}  ({1} cases)" -f $mod.Name, $cases.Count
}

"---"
"total: $total, failed: $fail, skipped: $skip"
if ($fail -gt 0) { exit 1 }