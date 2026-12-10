# CMake wrapper for Windows. Runs cmake inside the Visual Studio ARM64 developer environment with
# Dahlia's Windows dependencies set up; every argument is passed through to cmake.
#
#   ./cmake.ps1 -S . -B build                          # configure (Debug)
#   ./cmake.ps1 -S . -B build "-DCMAKE_BUILD_TYPE=Release"
#   ./cmake.ps1 --build ./build                        # build
#   ./cmake.ps1 --install ./build                      # install to ./install
#
# Before running cmake it:
#   - enters the VS developer environment for ARM64 (clang-cl, lld-link, ninja on PATH)
#   - sets VULKAN_SDK to the LunarG SDK (install it with Scripts/Install-VulkanSDK.ps1) and puts
#     its Bin (glslc) on PATH
#   - sets DH_MESA_DIR to Mesa's software renderers (Scripts/Install-Mesa.ps1) for -DDH_USE_MESA=ON
#   - fetches the git submodules and bootstraps vcpkg (Libraries/vcpkg) if needed
#   - when configuring, adds -G Ninja, clang-cl as the compiler and the vcpkg toolchain/triplets
#     (cmake/triplets/arm64-windows-clangcl.cmake) unless they were given
#
# The calling shell's environment is restored afterwards.
#
# Quote -D arguments whose values contain '.' or ',' ("-DFOO=a.b"); PowerShell splits them
# otherwise. PowerShell also removes a bare --, so quote it to pass arguments to the build tool:
#   ./cmake.ps1 --build ./build '--' -k 0

$ErrorActionPreference = 'Stop'

# Only ARM64 for now. x64 will use x64 / x64-windows-static-md / the -X64 Vulkan SDK.
$Arch = 'arm64'
# Everything is compiled with clang-cl (Visual Studio's "C++ Clang Compiler for Windows" component):
# Dahlia itself and, through the arm64-windows-clangcl triplet in cmake/triplets (static libraries,
# the DLL C runtime), its vcpkg dependencies.
$VcpkgTriplet = 'arm64-windows-clangcl'
$VcpkgHostTriplet = 'arm64-windows-clangcl'
$VulkanSdkArch = 'ARM64'

$Root = $PSScriptRoot
$CMakeArgs = @($args)

# Use the CMake on PATH now, before the VS environment prepends its own bundled copy, so configure
# and build always run the same CMake.
$CMakeExe = (Get-Command cmake -CommandType Application -ErrorAction SilentlyContinue |
    Select-Object -First 1).Source

$savedEnv = @{}
Get-ChildItem env: | ForEach-Object { $savedEnv[$_.Name] = $_.Value }
$savedLocation = Get-Location

function Restore-Environment {
    foreach ($name in @(Get-ChildItem env: | ForEach-Object Name)) {
        if (-not $savedEnv.ContainsKey($name)) {
            Remove-Item "env:$name" -ErrorAction SilentlyContinue
        }
    }
    foreach ($entry in $savedEnv.GetEnumerator()) {
        Set-Item "env:$($entry.Key)" $entry.Value
    }
}

# Runs a native command. With 'Stop', Windows PowerShell 5.1 turns a native command's stderr output
# into a terminating error when the caller redirects it (2>&1), e.g. on the first CMake warning.
function Invoke-Native([string]$exe, [object[]]$arguments) {
    $ErrorActionPreference = 'Continue'
    & $exe @arguments
}

function Enter-DevShell {
    if ($env:VSCMD_ARG_TGT_ARCH -eq $Arch -and (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
        return # Already in an ARM64 developer environment
    }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) {
        throw 'Visual Studio is not installed (vswhere.exe not found).'
    }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.ARM64 `
        -format json | ConvertFrom-Json | Select-Object -First 1
    if (-not $vs) {
        throw 'No Visual Studio installation with the MSVC ARM64 build tools ' +
              '(Microsoft.VisualStudio.Component.VC.Tools.ARM64) was found.'
    }
    # VsDevCmd's own scripts call vswhere.exe from PATH
    $env:PATH = "$(Split-Path $vswhere);$env:PATH"
    Import-Module (Join-Path $vs.installationPath 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstanceId $vs.instanceId -SkipAutomaticLocation `
        -DevCmdArguments "-arch=$Arch -host_arch=$Arch -no_logo" | Out-Null
}

function Test-ConfigureCommand {
    if ($CMakeArgs.Count -eq 0) { return $false }
    $first = [string]$CMakeArgs[0]
    $modes = @('--build', '--install', '--open', '-E', '-P', '--help', '-h', '/?', '--version',
               '--find-package', '--workflow', '--list-presets')
    return -not ($modes | Where-Object { $first -eq $_ -or $first.StartsWith("$_=") })
}

function Test-HasArg([string]$pattern) {
    return [bool]($CMakeArgs | Where-Object { [string]$_ -match $pattern })
}

try {
    # ---- Submodules and vcpkg ---------------------------------------------------------------------
    $vcpkgRoot = Join-Path $Root 'Libraries\vcpkg'
    if (-not (Test-Path (Join-Path $Root 'Libraries\ImGui\imgui.h')) -or
        -not (Test-Path (Join-Path $vcpkgRoot 'bootstrap-vcpkg.bat'))) {
        Write-Host '-- cmake.ps1: fetching git submodules'
        Invoke-Native git @('-C', $Root, 'submodule', 'update', '--init', '--recursive')
        if ($LASTEXITCODE -ne 0) { throw 'git submodule update failed' }
    }
    if (-not (Test-Path (Join-Path $vcpkgRoot 'vcpkg.exe'))) {
        Write-Host '-- cmake.ps1: bootstrapping vcpkg'
        Invoke-Native (Join-Path $vcpkgRoot 'bootstrap-vcpkg.bat') @('-disableMetrics')
        if ($LASTEXITCODE -ne 0) { throw 'bootstrap-vcpkg.bat failed' }
    }

    # ---- Visual Studio developer environment ------------------------------------------------------
    Enter-DevShell
    if (-not $CMakeExe) {
        $CMakeExe = (Get-Command cmake -CommandType Application | Select-Object -First 1).Source
    }

    # ---- Windows specific environment -------------------------------------------------------------
    $vulkanVersion = (Get-Content -Raw (Join-Path $Root 'Scripts\VulkanSDKVersion.txt')).Trim()
    $vulkanSdk = "C:\VulkanSDK\$vulkanVersion-$VulkanSdkArch"
    if (-not (Test-Path (Join-Path $vulkanSdk 'Bin\glslc.exe'))) {
        throw "Vulkan SDK $vulkanVersion ($VulkanSdkArch) not found in $vulkanSdk. " +
              'Install it from an elevated PowerShell with .\Scripts\Install-VulkanSDK.ps1'
    }
    $env:VULKAN_SDK = $vulkanSdk
    $env:PATH = "$vulkanSdk\Bin;$env:PATH"

    $env:VCPKG_ROOT = $vcpkgRoot
    $env:VCPKG_DEFAULT_TRIPLET = $VcpkgTriplet
    $env:VCPKG_DEFAULT_HOST_TRIPLET = $VcpkgHostTriplet
    $env:VCPKG_DISABLE_METRICS = '1'

    # Mesa software rendering (Scripts/Install-Mesa.ps1), used with -DDH_USE_MESA=ON
    $env:DH_MESA_DIR = "C:\Mesa\$VulkanSdkArch"

    # ---- Configure defaults -----------------------------------------------------------------------
    if (Test-ConfigureCommand) {
        $extra = @()
        if (-not (Test-HasArg '^-G')) { $extra += '-G', 'Ninja' }
        if (-not (Test-HasArg '^-DCMAKE_TOOLCHAIN_FILE[:=]')) {
            $extra += "-DCMAKE_TOOLCHAIN_FILE=$vcpkgRoot\scripts\buildsystems\vcpkg.cmake"
        }
        if (-not (Test-HasArg '^-DVCPKG_TARGET_TRIPLET[:=]')) { $extra += "-DVCPKG_TARGET_TRIPLET=$VcpkgTriplet" }
        if (-not (Test-HasArg '^-DVCPKG_HOST_TRIPLET[:=]')) { $extra += "-DVCPKG_HOST_TRIPLET=$VcpkgHostTriplet" }
        if (-not (Test-HasArg '^-DVCPKG_OVERLAY_TRIPLETS[:=]')) { $extra += "-DVCPKG_OVERLAY_TRIPLETS=$Root\cmake\triplets" }
        if (-not (Test-HasArg '^-DCMAKE_C_COMPILER[:=]')) { $extra += '-DCMAKE_C_COMPILER=clang-cl' }
        if (-not (Test-HasArg '^-DCMAKE_CXX_COMPILER[:=]')) { $extra += '-DCMAKE_CXX_COMPILER=clang-cl' }
        $CMakeArgs = $extra + $CMakeArgs
    }

    Set-Location $savedLocation
    Invoke-Native $CMakeExe $CMakeArgs
    $exitCode = $LASTEXITCODE
}
catch {
    Write-Host "cmake.ps1: $_" -ForegroundColor Red
    $exitCode = 1
}
finally {
    Restore-Environment
    Set-Location $savedLocation
}
exit $exitCode
