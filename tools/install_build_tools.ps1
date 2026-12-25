param(
    [switch]$SkipPresentMon
)

$ErrorActionPreference = "Stop"

if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
    Write-Host "ERROR: winget was not found. Install App Installer from the Microsoft Store first." -ForegroundColor Red
    exit 1
}

$packages = @(
    @{ Id = "Git.Git"; Name = "Git for Windows"; Cmd = "git" },
    @{ Id = "Kitware.CMake"; Name = "CMake"; Cmd = "cmake" },
    @{ Id = "Ninja-build.Ninja"; Name = "Ninja"; Cmd = "ninja" },
    @{ Id = "KhronosGroup.VulkanSDK"; Name = "Vulkan SDK"; EnvCheck = "VULKAN_SDK" }
)
if (-not $SkipPresentMon) {
    $packages += @{ Id = "Intel.PresentMon.Console"; Name = "Intel PresentMon Console"; Cmd = "presentmon" }
}

foreach ($pkg in $packages) {
    $installed = $false
    if ($pkg.Cmd -and (Get-Command $pkg.Cmd -ErrorAction SilentlyContinue)) {
        $installed = $true
    }
    if ($pkg.EnvCheck -and [Environment]::GetEnvironmentVariable($pkg.EnvCheck, "Machine")) {
        $installed = $true
    }
    if (-not $installed -and $pkg.EnvCheck -and [Environment]::GetEnvironmentVariable($pkg.EnvCheck, "User")) {
        $installed = $true
    }
    if ($installed) {
        Write-Host "[OK] $($pkg.Name) already installed."
        continue
    }
    Write-Host "[INSTALL] $($pkg.Name) ($($pkg.Id))..."
    winget install --id $pkg.Id -e --accept-package-agreements --accept-source-agreements
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$hasVs = $false
if (Test-Path $vswhere) {
    $found = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($found) { $hasVs = $true }
}
if ($hasVs) {
    Write-Host "[OK] Visual Studio C++ Build Tools already installed."
} else {
    Write-Host "[INSTALL] Visual Studio 2022 Build Tools (C++ desktop workload)..."
    winget install --id Microsoft.VisualStudio.2022.BuildTools -e --accept-package-agreements --accept-source-agreements `
        --override "--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
}

Write-Host ""
Write-Host "Done. Open a new terminal before building so PATH and VULKAN_SDK update."
