param(
    [Parameter(Mandatory = $true)][string]$Module,
    [string]$Label = 'x86'
)

$ErrorActionPreference = 'Stop'
$seven = 'C:\Program Files\7-Zip\7z.exe'
$root = Join-Path $env:TEMP ("extractonly_" + $Label)
Remove-Item $root -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $root -Force | Out-Null

$outA = Join-Path $root 'outA'
$outB = Join-Path $root 'outB'
$outC = Join-Path $root 'outC'
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Esc([string]$p) { return $p.Replace('\', '\\') }

$src = Join-Path $root 'src'
New-Item -ItemType Directory "$src\taskA\sub" -Force | Out-Null
New-Item -ItemType Directory "$src\taskB" -Force | Out-Null
New-Item -ItemType Directory "$src\common" -Force | Out-Null

Set-Content "$src\taskA\data.txt" 'A data' -Encoding ASCII
Set-Content "$src\taskA\sub\extra.txt" 'A extra' -Encoding ASCII
Set-Content "$src\taskB\data.txt" 'B data' -Encoding ASCII
Set-Content "$src\common\shared.txt" 'shared' -Encoding ASCII
Set-Content "$src\root.txt" 'root' -Encoding ASCII

$cfgA = ";!@Install@!UTF-8!`r`nTitle=`"Task A`"`r`nGUIMode=`"2`"`r`nInstallPath=`"$(Esc $outA)`"`r`nRunProgram=`"cmd.exe /c copy /y data.txt copied.txt`"`r`n;!@InstallEnd@!`r`n"
$cfgB = ";!@Install@!UTF-8!`r`nTitle=`"Task B`"`r`nGUIMode=`"2`"`r`nInstallPath=`"$(Esc $outB)`"`r`nRunProgram=`"cmd.exe /c copy /y data.txt copied.txt`"`r`n;!@InstallEnd@!`r`n"
[IO.File]::WriteAllText("$src\taskA\app.sfx.config.txt", $cfgA, $utf8)
[IO.File]::WriteAllText("$src\taskB\app.sfx.config.txt", $cfgB, $utf8)

$arc = Join-Path $root 'container.7z'
Push-Location $src
& $seven a $arc '*' -t7z -m0=lzma -mx=1 | Out-Null
Pop-Location

# loader overlay: default InstallPath for folders that bring no scenario config
$loaderCfg = ";!@Install@!UTF-8!`r`nTitle=`"Loader`"`r`nGUIMode=`"2`"`r`nInstallPath=`"$(Esc $outC)`"`r`n;!@InstallEnd@!`r`n"
$loaderCfgPath = Join-Path $root 'loader.txt'
[IO.File]::WriteAllText($loaderCfgPath, $loaderCfg, $utf8)
$loader = Join-Path $root 'loader.exe'
cmd /c "copy /b `"$Module`" + `"$loaderCfgPath`" `"$loader`" >nul"

function Run-Case {
    param([string]$Name, [string[]]$Switches, [int]$ExpectExit, [string[]]$Expect)

    Remove-Item $outA, $outB, $outC -Recurse -Force -ErrorAction SilentlyContinue
    $sw = @($arc, '-y') + $Switches
    $p = Start-Process -FilePath $loader -ArgumentList $sw -PassThru
    if (-not $p.WaitForExit(90000)) { $p.Kill(); return [pscustomobject]@{ Case = $Name; Exit = 'TIMEOUT'; OK = $false; Files = '' } }

    $files = @()
    foreach ($pair in @(@($outA, 'A'), @($outB, 'B'), @($outC, 'C'))) {
        $d = $pair[0]; $tag = $pair[1]
        if (Test-Path $d) {
            $base = (Get-Item $d).FullName
            $files += @(Get-ChildItem $d -Recurse -File | ForEach-Object { $tag + ':' + $_.FullName.Substring($base.Length).TrimStart([char]92) })
        }
    }
    $files = $files | Sort-Object
    $okFiles = (($files -join ',') -eq (($Expect | Sort-Object) -join ','))
    $okExit = ($p.ExitCode -eq $ExpectExit)
    return [pscustomobject]@{ Case = $Name; Exit = $p.ExitCode; OK = ($okFiles -and $okExit); Files = ($files -join ';') }
}

$rows = @()
$rows += Run-Case 'taskA'            @('-ExtractOnly="taskA"') 0 @('A:copied.txt', 'A:data.txt', 'A:sub\extra.txt')
$rows += Run-Case 'taskB'            @('-ExtractOnly="taskB"') 0 @('B:copied.txt', 'B:data.txt')
$rows += Run-Case 'mask_sub'         @('-ExtractOnly="taskA"', '-ExtractMaskInclude="sub\*"') 0 @('A:sub\extra.txt')
$rows += Run-Case 'upper'            @('-ExtractOnly="TASKA"') 0 @('A:copied.txt', 'A:data.txt', 'A:sub\extra.txt')
$rows += Run-Case 'trailing_slash'   @('-ExtractOnly="taskA\"') 0 @('A:copied.txt', 'A:data.txt', 'A:sub\extra.txt')
$rows += Run-Case 'common_no_config' @('-ExtractOnly="common"') 0 @('C:shared.txt')
$rows += Run-Case 'missing'          @('-ExtractOnly="nope"') 8 @()
$rows += Run-Case 'traversal'        @('-ExtractOnly="..\.."') 4 @()
$rows += Run-Case 'inside_traversal' @('-ExtractOnly="taskA\..\taskB"') 4 @()

Write-Output ("--- " + $Label + " ---")
$rows | Select-Object Case, Exit, OK, Files | Format-Table -AutoSize | Out-String -Width 220
"ALL OK: " + (-not ($rows | Where-Object { -not $_.OK }))
