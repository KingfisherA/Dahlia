# Installs Mesa's software renderers for Windows, so Dahlia's OpenGL and Vulkan backends can run
# without a GPU driver (e.g. in a VM):
#
#   llvmpipe   OpenGL 4.5 (opengl32.dll + libgallium_wgl.dll)
#   lavapipe   Vulkan 1.4 (vulkan_lvp.dll + lvp_icd.*.json)
#
# The official mesa-dist-win builds have no ARM64 binaries, so this uses MSYS2's native builds
# (clangarm64 for ARM64, clang64 for x64). It reads the MSYS2 package database, resolves
# mingw-w64-clang-*-mesa and its runtime dependencies, checks each download against the database's
# SHA-256 and copies the DLLs, Vulkan driver manifests and licences to:
#
#   C:\Mesa\<Arch>\bin                    DLLs
#   C:\Mesa\<Arch>\share\vulkan\icd.d     Vulkan driver manifests
#   C:\Mesa\<Arch>\share\licenses         Licences
#   C:\Mesa\<Arch>\packages.txt           Installed package versions
#
# Unless -NoVulkanRegistration is given, lavapipe is registered as a Vulkan driver for the current
# user (the VK_ADD_DRIVER_FILES user environment variable), so every Vulkan application started
# afterwards can find it. No administrator rights are needed.
#
# OpenGL is used by putting Mesa's opengl32.dll next to the executable: configure Dahlia with
# ./cmake.ps1 -S . -B build -DDH_USE_MESA=ON to have DahliaInfo's DLLs copied there.
#
#   .\Scripts\Install-Mesa.ps1                # ARM64
#   .\Scripts\Install-Mesa.ps1 -Arch X64
#   .\Scripts\Install-Mesa.ps1 -Uninstall     # remove the files and the Vulkan registration
param(
    [ValidateSet('ARM64', 'X64')]
    [string]$Arch = 'ARM64',
    [string]$InstallRoot = 'C:\Mesa',
    [switch]$NoVulkanRegistration,
    [switch]$Uninstall
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue' # Invoke-WebRequest is very slow with progress

$repo = @{ ARM64 = 'clangarm64'; X64 = 'clang64' }[$Arch]
$prefix = @{ ARM64 = 'mingw-w64-clang-aarch64'; X64 = 'mingw-w64-clang-x86_64' }[$Arch]
$baseUrl = "https://repo.msys2.org/mingw/$repo"
$dest = Join-Path $InstallRoot $Arch
# The Vulkan loader only reads drivers from HKLM, which needs administrator rights, so lavapipe is
# added through the loader's VK_ADD_DRIVER_FILES variable (';' separated, additive, so other
# drivers are still found), set persistently for the current user.
$driverFilesVar = 'VK_ADD_DRIVER_FILES'

function Get-DriverFiles {
    $value = [Environment]::GetEnvironmentVariable($driverFilesVar, 'User')
    return @(if ($value) { $value -split ';' | Where-Object { $_ } })
}

function Set-DriverFiles([string[]]$files) {
    $value = if ($files.Count) { $files -join ';' } else { $null }
    [Environment]::SetEnvironmentVariable($driverFilesVar, $value, 'User') # Broadcasts the change
    Set-Item "env:$driverFilesVar" $value -ErrorAction SilentlyContinue
}

function Unregister-Lavapipe {
    $files = Get-DriverFiles
    $kept = @($files | Where-Object { -not $_.StartsWith($dest, [StringComparison]::OrdinalIgnoreCase) })
    if ($kept.Count -ne $files.Count) { Set-DriverFiles $kept }
}

if ($Uninstall) {
    Unregister-Lavapipe
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    Write-Host "Removed Mesa ($Arch) from $dest"
    return
}

$cmake = (Get-Command cmake -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1).Source
if (-not $cmake) { throw 'CMake is needed to extract the packages (cmake -E tar).' }

function Expand-Archive7([string]$archive, [string]$to) {
    New-Item -ItemType Directory -Force $to | Out-Null
    Push-Location $to
    try {
        $ErrorActionPreference = 'Continue'
        & $cmake -E tar xf $archive
        if ($LASTEXITCODE -ne 0) { throw "Failed to extract $archive" }
    }
    finally { Pop-Location }
}

$work = Join-Path ([IO.Path]::GetTempPath()) "DahliaMesa-$Arch-$([Guid]::NewGuid().ToString('N').Substring(0, 8))"
New-Item -ItemType Directory -Force $work | Out-Null
try {
    # ---- Package database -------------------------------------------------------------------------
    Write-Host "Reading the MSYS2 $repo package database"
    $db = Join-Path $work "$repo.db"
    Invoke-WebRequest -Uri "$baseUrl/$repo.db" -OutFile $db
    $dbDir = Join-Path $work 'db'
    Expand-Archive7 $db $dbDir

    $packages = @{}  # name -> @{ File; Sha256; Version; Depends }
    $provides = @{}  # provided name -> package name
    foreach ($descFile in Get-ChildItem $dbDir -Recurse -Filter desc) {
        $fields = @{}
        $current = $null
        foreach ($line in [IO.File]::ReadAllLines($descFile.FullName)) {
            if ($line -match '^%(.+)%$') { $current = $Matches[1]; $fields[$current] = @() }
            elseif ($line -ne '' -and $current) { $fields[$current] += $line }
        }
        $name = $fields['NAME'][0]
        $packages[$name] = @{
            File    = $fields['FILENAME'][0]
            Sha256  = $fields['SHA256SUM'][0]
            Version = $fields['VERSION'][0]
            Depends = @($fields['DEPENDS'] | Where-Object { $_ } | ForEach-Object { ($_ -split '[<>=]')[0] })
        }
        foreach ($p in @($fields['PROVIDES'] | Where-Object { $_ })) { $provides[($p -split '[<>=]')[0]] = $name }
    }

    # ---- Dependency closure -----------------------------------------------------------------------
    $wanted = [Collections.Generic.List[string]]::new()
    $queue = [Collections.Generic.Queue[string]]::new()
    $queue.Enqueue("$prefix-mesa")
    while ($queue.Count -gt 0) {
        $name = $queue.Dequeue()
        if (-not $packages.ContainsKey($name)) {
            if ($provides.ContainsKey($name)) { $name = $provides[$name] }
            else { throw "Package $name is not in the $repo database" }
        }
        if ($wanted.Contains($name)) { continue }
        $wanted.Add($name)
        foreach ($dep in $packages[$name].Depends) { $queue.Enqueue($dep) }
    }
    Write-Host "Mesa $($packages["$prefix-mesa"].Version): $($wanted.Count) packages"

    # ---- Download, verify, extract ----------------------------------------------------------------
    $stage = Join-Path $work 'stage'
    foreach ($name in $wanted) {
        $pkg = $packages[$name]
        $file = Join-Path $work $pkg.File
        Write-Host "  $name $($pkg.Version)"
        Invoke-WebRequest -Uri "$baseUrl/$($pkg.File)" -OutFile $file
        $hash = (Get-FileHash -Algorithm SHA256 $file).Hash
        if ($hash -ne $pkg.Sha256.ToUpperInvariant()) {
            throw "SHA-256 mismatch for $($pkg.File): expected $($pkg.Sha256), got $hash"
        }
        Expand-Archive7 $file $stage
        Remove-Item $file
    }

    # ---- Install ----------------------------------------------------------------------------------
    Unregister-Lavapipe
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    $root = Join-Path $stage $repo
    New-Item -ItemType Directory -Force "$dest\bin", "$dest\share\vulkan\icd.d", "$dest\share\licenses" | Out-Null
    Copy-Item "$root\bin\*.dll" "$dest\bin"
    Copy-Item "$root\share\vulkan\icd.d\*.json" "$dest\share\vulkan\icd.d"
    if (Test-Path "$root\share\licenses") { Copy-Item -Recurse "$root\share\licenses\*" "$dest\share\licenses" }
    $wanted | Sort-Object | ForEach-Object { "$_ $($packages[$_].Version)" } |
        Set-Content -Encoding utf8 "$dest\packages.txt"

    # The manifests give library_path relative to share\vulkan\icd.d; point them at bin explicitly
    foreach ($json in Get-ChildItem "$dest\share\vulkan\icd.d" -Filter *.json) {
        $manifest = Get-Content -Raw $json.FullName | ConvertFrom-Json
        $dll = Join-Path "$dest\bin" (Split-Path -Leaf $manifest.ICD.library_path)
        if (-not (Test-Path $dll)) { throw "$($json.Name) refers to a missing driver: $dll" }
        $manifest.ICD.library_path = $dll
        $manifest | ConvertTo-Json -Depth 10 | Set-Content -Encoding ascii $json.FullName
    }

    $lavapipe = Get-ChildItem "$dest\share\vulkan\icd.d" -Filter 'lvp_icd*.json' | Select-Object -First 1
    if (-not $lavapipe) { throw 'The Mesa package has no lavapipe driver manifest (lvp_icd*.json)' }
    if (-not (Test-Path "$dest\bin\opengl32.dll")) { throw 'The Mesa package has no opengl32.dll' }

    if (-not $NoVulkanRegistration) {
        Set-DriverFiles (@(Get-DriverFiles) + $lavapipe.FullName)
        Write-Host "Registered lavapipe for the current user ($driverFilesVar=$($lavapipe.FullName))."
        Write-Host 'Restart open terminals and editors so they see the new environment variable.'
    }
    Write-Host "Mesa ($Arch) installed to $dest"
}
finally {
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
