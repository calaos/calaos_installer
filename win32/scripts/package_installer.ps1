# Package calaos_installer for Windows using windeployqt and Inno Setup
# Prerequisites: Build completed (build_installer.ps1), KArchive available, Inno Setup installed

$ErrorActionPreference = "Stop"

$ROOT_DIR = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path))
$BUILD_DIR = Join-Path $ROOT_DIR "build_win"
$BUILD_MC_DIR = Join-Path $BUILD_DIR "mc"
$STAGING_DIR = "C:\calaos_installer_build"
$PKG_DIR = Join-Path $ROOT_DIR "packages"

# The publish workflow builds before the tag exists and passes the version in RELEASE_VERSION.
Set-Location $ROOT_DIR
if ($env:RELEASE_VERSION) {
    $VERSION = $env:RELEASE_VERSION
} else {
    $VERSION = git describe --tags --abbrev=0
    if ($LASTEXITCODE -ne 0 -or -not $VERSION) {
        Write-Warning "No git tag found, falling back to git describe"
        $VERSION = git describe --long --tags --always
    }
}
$VERSION = $VERSION.Trim()
$FILENAME = "calaos_installer_setup_$VERSION"

Write-Host "=== Packaging Calaos Installer ===" -ForegroundColor Cyan
Write-Host "Version: $VERSION"
Write-Host "Staging dir: $STAGING_DIR"
Write-Host "Output: $PKG_DIR/$FILENAME.exe"

# --- Prepare staging directory ---
if (Test-Path $STAGING_DIR) { Remove-Item -Recurse -Force $STAGING_DIR }
New-Item -ItemType Directory -Force -Path $STAGING_DIR | Out-Null
New-Item -ItemType Directory -Force -Path $PKG_DIR | Out-Null

# --- Find compiled executables ---
# MinGW release builds output to release/ subdirectory
$INSTALLER_EXE = $null
$MC_EXE = $null
foreach ($subdir in @("release", ".")) {
    $candidate = Join-Path $BUILD_DIR "$subdir/calaos_installer.exe"
    if (Test-Path $candidate) { $INSTALLER_EXE = $candidate; break }
}
foreach ($subdir in @("release", ".")) {
    $candidate = Join-Path $BUILD_MC_DIR "$subdir/calaos_machinecreator.exe"
    if (Test-Path $candidate) { $MC_EXE = $candidate; break }
}
if (-not $INSTALLER_EXE) { Write-Error "calaos_installer.exe not found in $BUILD_DIR"; exit 1 }
if (-not $MC_EXE) { Write-Error "calaos_machinecreator.exe not found in $BUILD_MC_DIR"; exit 1 }

Write-Host "Found: $INSTALLER_EXE"
Write-Host "Found: $MC_EXE"

# --- Copy executables to staging ---
Copy-Item $INSTALLER_EXE -Destination $STAGING_DIR
Copy-Item $MC_EXE -Destination $STAGING_DIR

# --- Run windeployqt on main executable ---
Write-Host "`n=== Running windeployqt ===" -ForegroundColor Cyan
$QML_DIR = Join-Path $ROOT_DIR "qml"

windeployqt6 `
    --dir $STAGING_DIR `
    --qmldir $QML_DIR `
    --no-translations `
    (Join-Path $STAGING_DIR "calaos_installer.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Also deploy for machine_creator (may pull additional plugins)
windeployqt6 `
    --dir $STAGING_DIR `
    --no-translations `
    (Join-Path $STAGING_DIR "calaos_machinecreator.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# --- Copy KArchive DLL ---
Write-Host "`n=== Copying KArchive DLL ===" -ForegroundColor Cyan
$KARCHIVE_PREFIX = "C:/karchive"
# Try common MinGW naming patterns
$karchiveDll = $null
foreach ($name in @("libKF6Archive.dll", "KF6Archive.dll")) {
    $candidate = Join-Path $KARCHIVE_PREFIX "bin/$name"
    if (Test-Path $candidate) { $karchiveDll = $candidate; break }
}
if (-not $karchiveDll) {
    # Fallback: search recursively
    $karchiveDll = Get-ChildItem -Recurse $KARCHIVE_PREFIX -Filter "*KArchive*.dll" | Select-Object -First 1
    if ($karchiveDll) { $karchiveDll = $karchiveDll.FullName }
}
if (-not $karchiveDll) { Write-Error "KArchive DLL not found in $KARCHIVE_PREFIX"; exit 1 }
Write-Host "KArchive DLL: $karchiveDll"
Copy-Item $karchiveDll -Destination $STAGING_DIR

# --- Bundle the real import closure of every shipped binary ---
# A fixed DLL list drifts as MSYS2 updates (zlib's DLL became libz-1.dll and shipped missing).
Write-Host "`n=== Resolving DLL dependencies ===" -ForegroundColor Cyan
$MSYS2_BIN = "C:/msys64/mingw64/bin"
# binutils comes with the Qt MinGW toolchain on PATH; MSYS2 does not install it here.
$objdumpCmd = Get-Command objdump.exe -ErrorAction SilentlyContinue | Select-Object -First 1
$OBJDUMP = if ($objdumpCmd) { $objdumpCmd.Source } else { Join-Path $MSYS2_BIN "objdump.exe" }
if (-not (Test-Path $OBJDUMP)) { Write-Error "objdump not found (PATH or $MSYS2_BIN)"; exit 1 }

# Qt's MinGW runtime DLLs normally come from windeployqt; its bin dir is a last-resort source.
$searchDirs = @($MSYS2_BIN, (Join-Path $KARCHIVE_PREFIX "bin")) +
    @($env:PATH -split ";" | Where-Object { $_ -match "mingw" -and (Test-Path $_) })
$sysDir = Join-Path $env:WINDIR "System32"

function Get-DllImport([string]$file) {
    $out = & $OBJDUMP -p $file
    if ($LASTEXITCODE) { throw "objdump failed on $file" }
    $out | ForEach-Object {
        if ($_ -match "^\s*DLL Name:\s*(\S+)") { $Matches[1] }
    }
}

# Windows resolves system DLLs itself; api-ms-win-* and ext-ms-* are virtual and have no file.
# "System" means present in this runner's System32, which a clean PC may lack: log each one.
$systemSeen = @{}
function Test-SystemDll([string]$name) {
    if ($name -match "^(api|ext)-ms-") { return $true }
    if (-not (Test-Path (Join-Path $sysDir $name))) { return $false }
    if (-not $systemSeen.ContainsKey($name)) {
        $systemSeen[$name] = $true
        Write-Host "Not bundled, found in runner System32: $name"
    }
    $true
}

$scanned = @{}
$missing = @{}
do {
    $pending = @(Get-ChildItem -Path $STAGING_DIR -Recurse -File |
        Where-Object { $_.Extension -in ".exe", ".dll" -and -not $scanned.ContainsKey($_.FullName) })
    foreach ($bin in $pending) {
        $scanned[$bin.FullName] = $true
        foreach ($dep in (Get-DllImport $bin.FullName | Sort-Object -Unique)) {
            if (Test-Path (Join-Path $STAGING_DIR $dep)) { continue }
            if (Test-SystemDll $dep) { continue }
            $src = $searchDirs | ForEach-Object { Join-Path $_ $dep } | Where-Object { Test-Path $_ } | Select-Object -First 1
            if ($src) {
                Write-Host "Copying $dep (needed by $($bin.Name))"
                Copy-Item $src -Destination $STAGING_DIR
            } else {
                $missing["$dep"] = $bin.Name
            }
        }
    }
} while ($pending.Count -gt 0)
if ($missing.Count -gt 0) {
    $list = ($missing.GetEnumerator() | ForEach-Object { "$($_.Key) (needed by $($_.Value))" }) -join ", "
    Write-Error "Required DLL(s) not found: $list"
    exit 1
}

# --- Smoke launch with a PATH free of MSYS2/Qt ---
# A missing import makes the loader exit at once with an NTSTATUS (0xC0000135...); a healthy GUI
# keeps running, and an ordinary early exit (config, QML) is not a packaging failure.
Write-Host "`n=== Smoke launch ===" -ForegroundColor Cyan

# ExitCode is a signed Int32: NTSTATUS errors 0xC0000000-0xFFFFFFFF are -1073741824..-1. An
# unknown ($null) code is a failure, not a pass.
function Test-LoaderFailure($exitCode) {
    $null -eq $exitCode -or ($exitCode -ge -1073741824 -and $exitCode -lt 0)
}

# Qt paths from install-qt-action would let a plugin missed by windeployqt load from the Qt install.
$launchEnv = "PATH", "QT_QPA_PLATFORM", "QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH",
    "QML2_IMPORT_PATH", "QML_IMPORT_PATH"
$savedEnv = @{}
foreach ($name in $launchEnv) { $savedEnv[$name] = [Environment]::GetEnvironmentVariable($name) }
try {
    foreach ($name in $launchEnv) { [Environment]::SetEnvironmentVariable($name, $null) }
    $env:QT_QPA_PLATFORM = "offscreen"
    $env:PATH = "$sysDir;$env:WINDIR"
    foreach ($exe in @("calaos_installer.exe", "calaos_machinecreator.exe")) {
        $proc = Start-Process -FilePath (Join-Path $STAGING_DIR $exe) -WorkingDirectory $STAGING_DIR -PassThru
        # Without an open handle, ExitCode stays $null once a fast-failing process is gone.
        $null = $proc.Handle
        if ($proc.WaitForExit(8000)) {
            if (Test-LoaderFailure $proc.ExitCode) {
                Write-Error ("{0} failed to load, exit code {1}" -f $exe,
                    $(if ($null -eq $proc.ExitCode) { "unknown" } else { '0x{0:X8}' -f $proc.ExitCode }))
                exit 1
            }
        } else {
            Stop-Process -Id $proc.Id -Force
        }
        Write-Host "$exe starts"
    }
} finally {
    foreach ($name in $launchEnv) { [Environment]::SetEnvironmentVariable($name, $savedEnv[$name]) }
}

# --- Build Inno Setup installer ---
Write-Host "`n=== Building Inno Setup installer ===" -ForegroundColor Cyan
$ISS_DIR = Join-Path $ROOT_DIR "win32"
$BUILD_ISS = Join-Path $ISS_DIR "build.iss"

# Generate build.iss with version define prepended
$issContent = "#define MyAppVersion `"$VERSION`"`r`n" + (Get-Content -Raw (Join-Path $ISS_DIR "installer.iss"))
Set-Content -Path $BUILD_ISS -Value $issContent -Encoding UTF8

# Run Inno Setup Compiler
iscc $BUILD_ISS
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Move the output installer to packages/
$builtInstaller = Join-Path $ISS_DIR "build/$FILENAME.exe"
if (-not (Test-Path $builtInstaller)) {
    Write-Error "Inno Setup output not found: $builtInstaller"
    exit 1
}
Move-Item $builtInstaller -Destination $PKG_DIR -Force

Write-Host "`n=== Packaging complete ===" -ForegroundColor Green
Write-Host "Installer: $PKG_DIR/$FILENAME.exe"
