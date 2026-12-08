# Installs the LunarG Vulkan SDK (headers, import library, glslc, validation layers) for Windows.
# Both the ARM64 and x64 SDKs are installed side by side, so either architecture can be built:
#
#   C:\VulkanSDK\<version>-ARM64
#   C:\VulkanSDK\<version>-X64
#
# The version is pinned in Scripts/VulkanSDKVersion.txt, which cmake.ps1 also reads. Must be run
# from an elevated PowerShell, because the installers register the validation layers machine-wide.
#
#   .\Scripts\Install-VulkanSDK.ps1                 # both architectures
#   .\Scripts\Install-VulkanSDK.ps1 -Arch ARM64     # just one
param(
    [ValidateSet('ARM64', 'X64')]
    [string[]]$Arch = @('X64', 'ARM64'),
    [string]$InstallRoot = 'C:\VulkanSDK'
)
$ErrorActionPreference = 'Stop'

$version = (Get-Content -Raw "$PSScriptRoot/VulkanSDKVersion.txt").Trim()

$principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Install-VulkanSDK.ps1 must be run from an elevated (administrator) PowerShell.'
}

$downloadDir = Join-Path ([IO.Path]::GetTempPath()) "DahliaVulkanSDK-$version"
New-Item -ItemType Directory -Force $downloadDir | Out-Null

# x64 first, so the ARM64 install (the native one on ARM64 machines) is the last to set the
# machine-wide VULKAN_SDK variable. cmake.ps1 sets VULKAN_SDK itself, so this only matters
# outside the wrapper.
foreach ($a in @('X64', 'ARM64') | Where-Object { $Arch -contains $_ }) {
    $root = Join-Path $InstallRoot "$version-$a"
    if (Test-Path (Join-Path $root 'Bin\glslc.exe')) {
        Write-Host "Vulkan SDK $version ($a) already installed in $root"
        continue
    }

    $platform = if ($a -eq 'ARM64') { 'warm' } else { 'windows' }
    $file = "vulkansdk-windows-$a-$version.exe"
    $installer = Join-Path $downloadDir $file
    if (-not (Test-Path $installer)) {
        $url = "https://sdk.lunarg.com/sdk/download/$version/$platform/$file"
        Write-Host "Downloading $url"
        $ProgressPreference = 'SilentlyContinue' # Invoke-WebRequest is very slow with progress
        Invoke-WebRequest -Uri $url -OutFile $installer
    }

    Write-Host "Installing Vulkan SDK $version ($a) to $root"
    $proc = Start-Process -FilePath $installer -Wait -PassThru -ArgumentList @(
        '--root', "`"$root`"", '--accept-licenses', '--default-answer', '--confirm-command', 'install')
    if ($proc.ExitCode -ne 0) {
        throw "Vulkan SDK $a installer failed with exit code $($proc.ExitCode)"
    }
    if (-not (Test-Path (Join-Path $root 'Bin\glslc.exe'))) {
        throw "Vulkan SDK $a installed, but $root\Bin\glslc.exe is missing"
    }
}
Write-Host 'Vulkan SDK installation complete.'
