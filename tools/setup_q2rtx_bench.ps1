param(
    [string]$SteamDir = "",
    [string]$OutDir = "",
    [string]$DistDir = "",
    [switch]$KeepBuild
)

$ErrorActionPreference = "Stop"

$toolsDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $toolsDir
$patchFile = Join-Path $toolsDir "q2rtx_warppulse.patch"
$sdkInclude = Join-Path $repoRoot "warppulse\include"

if (-not $OutDir) { $OutDir = Join-Path $repoRoot "q2rtx_bench" }
if (-not $DistDir) { $DistDir = Join-Path $repoRoot "build\out\dist" }

if (-not (Test-Path (Join-Path $DistDir "warppulse.dll")) -or -not (Test-Path (Join-Path $DistDir "shaders"))) {
    Write-Host "ERROR: warppulse.dll or shaders/ not found in $DistDir" -ForegroundColor Red
    Write-Host "Build WarpPulse first:"
    Write-Host "  cmake -S build -B build\out -G Ninja -DCMAKE_BUILD_TYPE=Release"
    Write-Host "  cmake --build build\out --target warppulse_dist"
    exit 1
}

if (-not (Test-Path $patchFile)) {
    Write-Host "ERROR: missing patch file $patchFile" -ForegroundColor Red
    exit 1
}

if (-not $SteamDir) {
    $candidates = @("C:\Program Files (x86)\Steam\steamapps\common\Quake II RTX")
    foreach ($code in 66..90) {
        $drv = [char]$code
        $candidates += "${drv}:\SteamLibrary\steamapps\common\Quake II RTX"
    }
    foreach ($c in $candidates) {
        if (Test-Path (Join-Path $c "baseq2\q2rtx_media.pkz")) {
            $SteamDir = $c
            break
        }
    }
}
if (-not $SteamDir -or -not (Test-Path (Join-Path $SteamDir "baseq2\q2rtx_media.pkz"))) {
    Write-Host "ERROR: Quake II RTX Steam folder not found. Pass -SteamDir <path>." -ForegroundColor Red
    exit 1
}

$vcvars = ""
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere) {
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vsPath) {
        $cand = Join-Path $vsPath "VC\Auxiliary\Build\vcvarsall.bat"
        if (Test-Path $cand) { $vcvars = $cand }
    }
}
if (-not $vcvars) {
    foreach ($ed in @("BuildTools", "Community", "Professional", "Enterprise")) {
        $cand = "C:\Program Files (x86)\Microsoft Visual Studio\2022\$ed\VC\Auxiliary\Build\vcvarsall.bat"
        if (Test-Path $cand) { $vcvars = $cand; break }
        $cand2 = "C:\Program Files\Microsoft Visual Studio\2022\$ed\VC\Auxiliary\Build\vcvarsall.bat"
        if (Test-Path $cand2) { $vcvars = $cand2; break }
    }
}
if (-not $vcvars) {
    Write-Host "ERROR: vcvarsall.bat not found. Run tools\install_build_tools.ps1 first." -ForegroundColor Red
    exit 1
}

foreach ($tool in @("git", "cmake", "ninja")) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        Write-Host "ERROR: '$tool' not found in PATH. Run tools\install_build_tools.ps1 first." -ForegroundColor Red
        exit 1
    }
}

Write-Host "SteamDir : $SteamDir"
Write-Host "OutDir   : $OutDir"
Write-Host "DistDir  : $DistDir"
Write-Host "vcvarsall: $vcvars"

New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
$baseDir = Join-Path $OutDir "baseq2"
New-Item -ItemType Directory -Path $baseDir -Force | Out-Null

$srcDir = Join-Path $OutDir "_src"
$bldDir = Join-Path $OutDir "_build"
if (-not (Test-Path $srcDir)) {
    Write-Host "=== Cloning NVIDIA/Q2RTX v1.8.1 ==="
    git clone --branch v1.8.1 --depth 1 --recurse-submodules --shallow-submodules https://github.com/NVIDIA/Q2RTX.git $srcDir
}

Write-Host "=== Building stock q2rtx_nowarp.exe ==="
cmd /c "call `"$vcvars`" x64 >nul && cmake -S `"$srcDir`" -B `"$bldDir`" -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build `"$bldDir`" --target q2rtx.exe"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Copy-Item (Join-Path $srcDir "q2rtx.exe") (Join-Path $OutDir "q2rtx_nowarp.exe") -Force

Write-Host "=== Patching Q2RTX with WarpPulse SDK ==="
git -C $srcDir apply --check $patchFile
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
git -C $srcDir apply $patchFile
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$sdkIncForward = $sdkInclude -replace '\\', '/'
Write-Host "=== Building q2rtx_fullwarp.exe ==="
cmd /c "call `"$vcvars`" x64 >nul && cmake -S `"$srcDir`" -B `"$bldDir`" -DCMAKE_C_FLAGS=`"/DWARPPULSE_FULL_WARP_ONLY /I$sdkIncForward`" && cmake --build `"$bldDir`" --target q2rtx.exe"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Copy-Item (Join-Path $srcDir "q2rtx.exe") (Join-Path $OutDir "q2rtx_fullwarp.exe") -Force

Write-Host "=== Staging game data and WarpPulse runtime ==="
foreach ($f in @("blue_noise.pkz", "q2rtx_media.pkz", "gamex86_64.dll")) {
    Copy-Item (Join-Path $SteamDir "baseq2\$f") (Join-Path $baseDir $f) -Force
}
if (Test-Path (Join-Path $SteamDir "baseq2\pak0.pak")) {
    Copy-Item (Join-Path $SteamDir "baseq2\pak0.pak") (Join-Path $baseDir "pak0.pak") -Force
} elseif (Test-Path (Join-Path $SteamDir "setup\Quake2RTX-Steam-Setup.exe")) {
    Write-Host "Extracting free Quake II demo pak0.pak from Steam setup..."
    $setupProc = Start-Process -FilePath (Join-Path $SteamDir "setup\Quake2RTX-Steam-Setup.exe") -ArgumentList "/S", "/D=$OutDir" -Wait -PassThru
    if (-not (Test-Path (Join-Path $baseDir "pak0.pak"))) {
        Write-Host "ERROR: pak0.pak was not extracted (setup exit code $($setupProc.ExitCode)). Launch Quake II RTX once in Steam first." -ForegroundColor Red
        exit 1
    }
} else {
    Write-Host "ERROR: baseq2\pak0.pak not found in $SteamDir. Launch Quake II RTX once in Steam first." -ForegroundColor Red
    exit 1
}

foreach ($item in @("shader_vkpt", "materials", "maps", "pics", "q2rtx.cfg", "q2rtx.menu", "prefetch.txt", "pt_toggles.cfg")) {
    $srcItem = Join-Path $srcDir "baseq2\$item"
    if (Test-Path $srcItem) {
        Copy-Item $srcItem (Join-Path $baseDir $item) -Recurse -Force
    }
}

Copy-Item (Join-Path $DistDir "warppulse.dll") (Join-Path $OutDir "warppulse.dll") -Force
Copy-Item (Join-Path $DistDir "shaders") (Join-Path $OutDir "shaders") -Recurse -Force

$runner = @'
param(
    [int]$DurationSec = 60
)

$ErrorActionPreference = "Stop"
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    Start-Process powershell.exe -Verb RunAs -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -DurationSec $DurationSec"
    exit 0
}

$dir = Split-Path -Parent $MyInvocation.MyCommand.Path
$exeNoWarp = Join-Path $dir "q2rtx_nowarp.exe"
$exeFullWarp = Join-Path $dir "q2rtx_fullwarp.exe"

$pm = (Get-Command presentmon.exe -ErrorAction SilentlyContinue).Source
if (-not $pm) {
    $pm = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\Intel.PresentMon.Console_*" -Recurse -Filter "presentmon.exe" -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $pm) {
    Write-Host "ERROR: presentmon.exe not found. Run tools\install_build_tools.ps1." -ForegroundColor Red
    exit 1
}

$dataRoot = Join-Path $dir "data"
if (-not (Test-Path $dataRoot)) { New-Item -ItemType Directory -Path $dataRoot | Out-Null }
$maxNum = 0
Get-ChildItem -Path $dataRoot -Directory -Filter "run_*" -ErrorAction SilentlyContinue | ForEach-Object {
    if ($_.Name -match '^run_(\d+)_') {
        $n = [int]$Matches[1]
        if ($n -gt $maxNum) { $maxNum = $n }
    }
}
$runName = ("run_{0:D3}_{1}" -f ($maxNum + 1), (Get-Date -Format "yyyy-MM-dd_HH-mm-ss"))
$runDir = Join-Path $dataRoot $runName
New-Item -ItemType Directory -Path $runDir | Out-Null
$report = Join-Path $runDir "SUMMARY.txt"
$lines = New-Object System.Collections.Generic.List[string]
function Log($msg) {
    $ts = Get-Date -Format "HH:mm:ss"
    $line = "[$ts] $msg"
    Write-Host $line
    $lines.Add($line)
}

Log "Run folder: $runDir"
Log "PresentMon: $pm"

function Run-Variant($label, $exePath, $csvPath) {
    Log "=== $label : launching for ${DurationSec}s ==="
    $proc = Start-Process -FilePath $exePath -WorkingDirectory $dir -ArgumentList "+set","vid_vsync","0","+map","demo1" -PassThru
    Start-Sleep -Seconds 15
    if ($proc.HasExited) {
        Log "ERROR: $label exited early (code $($proc.ExitCode))"
        return $null
    }
    Log "$label capturing PresentMon ETW (pid $($proc.Id)) -> $csvPath"
    Start-Process -FilePath $pm -NoNewWindow -Wait -ArgumentList @(
        "--process_id", $proc.Id,
        "--timed", $DurationSec,
        "--output_file", $csvPath,
        "--terminate_after_timed"
    )
    if (-not $proc.HasExited) {
        $proc.Kill()
        $proc.WaitForExit(3000) | Out-Null
    }
    Start-Sleep -Seconds 2
    if (-not (Test-Path $csvPath)) { return $null }
    return Import-Csv $csvPath
}

function Parse-Col($rows, $colName) {
    $vals = New-Object System.Collections.Generic.List[double]
    foreach ($r in $rows) {
        $raw = $r.$colName
        $d = 0.0
        if ($raw -and [double]::TryParse($raw, [System.Globalization.NumberStyles]::Float, [System.Globalization.CultureInfo]::InvariantCulture, [ref]$d)) {
            if ($d -gt 0 -and -not [double]::IsNaN($d) -and -not [double]::IsInfinity($d)) {
                $vals.Add($d)
            }
        }
    }
    return $vals.ToArray()
}

function Percentile($sorted, $p) {
    if ($sorted.Count -eq 0) { return 0.0 }
    $idx = [int][Math]::Floor($p * ($sorted.Count - 1))
    return $sorted[$idx]
}

function Summarize($label, $rows) {
    if (-not $rows -or $rows.Count -eq 0) { Log "$label : no data"; return $null }
    $ftCol = if ($rows[0].PSObject.Properties.Name -contains "MsBetweenPresents") { "MsBetweenPresents" } else { "FrameTime" }
    $cpuCol = if ($rows[0].PSObject.Properties.Name -contains "MsCPUBusy") { "MsCPUBusy" } else { "CPUBusy" }
    $gpuCol = if ($rows[0].PSObject.Properties.Name -contains "MsGPUBusy") { "MsGPUBusy" } else { "GPUBusy" }
    $latCol = "MsAllInputToPhotonLatency"
    $ft = Parse-Col $rows $ftCol; [Array]::Sort($ft)
    $cpu = Parse-Col $rows $cpuCol; [Array]::Sort($cpu)
    $gpu = Parse-Col $rows $gpuCol; [Array]::Sort($gpu)
    $lat = Parse-Col $rows $latCol; [Array]::Sort($lat)
    $sumFt = 0.0; foreach ($v in $ft) { $sumFt += $v }
    $avgFps = if ($sumFt -gt 0) { (1000.0 * $ft.Count) / $sumFt } else { 0.0 }
    $p99Ft = Percentile $ft 0.99
    $oneLow = if ($p99Ft -gt 0) { 1000.0 / $p99Ft } else { 0.0 }
    $medFt = Percentile $ft 0.50
    $p95Ft = Percentile $ft 0.95
    $medCpu = Percentile $cpu 0.50
    $medGpu = Percentile $gpu 0.50
    $medLat = Percentile $lat 0.50
    Log ("{0,-10}: n={1} frames  AvgFPS={2:N1}  1%Low={3:N1}  FT(med/p95/p99)={4:N3}/{5:N3}/{6:N3} ms  CPUBusy(med)={7:N3} ms  GPUBusy(med)={8:N3} ms  {9}(med)={10:N3} ms" -f $label, $ft.Count, $avgFps, $oneLow, $medFt, $p95Ft, $p99Ft, $medCpu, $medGpu, $latCol, $medLat)
    return @{ AvgFps = $avgFps; MedFt = $medFt }
}

$rowsNo = Run-Variant "NO-WARP (Q2RTX)" $exeNoWarp (Join-Path $runDir "nowarp.csv")
$rowsFu = Run-Variant "FULL-WARP (Q2RTX)" $exeFullWarp (Join-Path $runDir "fullwarp.csv")

Log "=== SUMMARY ==="
$sNo = Summarize "NO-WARP" $rowsNo
$sFu = Summarize "FULL-WARP" $rowsFu
if ($sNo -and $sFu) {
    Log ("DELTA (FULL-WARP - NO-WARP): AvgFPS={0:+0.0;-0.0;0.0}  MedianFT={1:+0.000;-0.000;0.000} ms" -f ($sFu.AvgFps - $sNo.AvgFps), ($sFu.MedFt - $sNo.MedFt))
}
Log "Report saved to: $report"
$lines | Set-Content -Path $report -Encoding UTF8
@($runName, "") + $lines | Set-Content -Path (Join-Path $dataRoot "LATEST.txt") -Encoding UTF8
'@

$runner | Set-Content -Path (Join-Path $OutDir "run_ab_presentmon.ps1") -Encoding UTF8
"@echo off`r`npowershell.exe -NoProfile -ExecutionPolicy Bypass -File `"%~dp0run_ab_presentmon.ps1`"`r`n" | Set-Content -Path (Join-Path $OutDir "run_ab_presentmon_admin.bat") -Encoding ASCII

if (-not $KeepBuild) {
    Remove-Item -Recurse -Force $srcDir, $bldDir -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "Ready. Run: $OutDir\run_ab_presentmon_admin.bat"
