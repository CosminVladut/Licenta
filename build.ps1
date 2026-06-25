# build.ps1 [debug]    build gbemu on Windows (SDL3 and Dear ImGui are fetched by CMake)
param([string]$Config = "Release")
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot
if ($Config -eq "debug") { $Config = "Debug" }

function Have($name) { return [bool](Get-Command $name -ErrorAction SilentlyContinue) }

function Confirm-Install($what) {
    $ans = Read-Host "Install $what now via winget? [y/N]"
    return ($ans -match '^(y|yes)$')
}

if (-not (Have cmake)) {
    Write-Host "CMake not found."
    if ((Have winget) -and (Confirm-Install "CMake")) {
        Write-Host ">> Installing CMake via winget..."
        winget install -e --id Kitware.CMake --accept-source-agreements --accept-package-agreements
        $env:Path = [Environment]::GetEnvironmentVariable("Path","Machine") + ";" +
                    [Environment]::GetEnvironmentVariable("Path","User")
    } else {
        Write-Host "Install CMake from https://cmake.org/download/ and re-run."
        exit 1
    }
}

# MSVC: CMake finds it on its own once the Build Tools are installed.
$hasMsvc = Test-Path "${env:ProgramFiles(x86)}\Microsoft Visual Studio\*\*\VC\Tools\MSVC" -ErrorAction SilentlyContinue
$hasMsvc = $hasMsvc -or (Test-Path "${env:ProgramFiles}\Microsoft Visual Studio\*\*\VC\Tools\MSVC" -ErrorAction SilentlyContinue)
if (-not $hasMsvc) {
    Write-Host "Visual C++ Build Tools not found."
    if ((Have winget) -and (Confirm-Install "Visual Studio 2022 Build Tools (large, several GB)")) {
        Write-Host ">> Installing Visual Studio 2022 Build Tools via winget..."
        winget install -e --id Microsoft.VisualStudio.2022.BuildTools `
            --override "--quiet --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended" `
            --accept-source-agreements --accept-package-agreements
    } else {
        Write-Host "Install 'Desktop development with C++' from the Visual Studio installer and re-run."
        exit 1
    }
}

Write-Host ">> Configuring ($Config)..."
cmake -S . -B build

Write-Host ">> Building..."
cmake --build build --config $Config -j

Write-Host ""
Write-Host "Done. Run it with:  .\build\$Config\gbemu.exe <rom.gb>"
