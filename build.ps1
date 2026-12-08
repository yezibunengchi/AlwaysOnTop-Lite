$ErrorActionPreference = "Stop"

$projectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$toolsDir = Join-Path $projectRoot "tools"
$srcDir = Join-Path $projectRoot "src"
$buildDir = Join-Path $projectRoot "build"
$distDir = Join-Path $projectRoot "dist"

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
New-Item -ItemType Directory -Force -Path $distDir | Out-Null

# Locate llvm-mingw / clang++ or g++
function Find-CompilerBin {
    $candidates = @()
    if (Test-Path $toolsDir) {
        $found = Get-ChildItem -Path $toolsDir -Recurse -Filter "clang++.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { return $found.DirectoryName }
        $found = Get-ChildItem -Path $toolsDir -Recurse -Filter "g++.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { return $found.DirectoryName }
    }
    $cmd = Get-Command clang++ -ErrorAction SilentlyContinue
    if ($cmd) { return Split-Path -Parent $cmd.Source }
    $cmd = Get-Command g++ -ErrorAction SilentlyContinue
    if ($cmd) { return Split-Path -Parent $cmd.Source }
    return $null
}

$binDir = Find-CompilerBin
if (-not $binDir) {
    Write-Error "Compiler not found! Please place llvm-mingw-*-ucrt-x86_64.zip in '$toolsDir' and extract it."
    exit 1
}

$cxx = Join-Path $binDir "x86_64-w64-mingw32-clang++.exe"
if (-not (Test-Path $cxx)) { $cxx = Join-Path $binDir "clang++.exe" }
if (-not (Test-Path $cxx)) { $cxx = Join-Path $binDir "g++.exe" }

$windres = Join-Path $binDir "x86_64-w64-mingw32-windres.exe"
if (-not (Test-Path $windres)) { $windres = Join-Path $binDir "llvm-windres.exe" }
if (-not (Test-Path $windres)) { $windres = Join-Path $binDir "windres.exe" }

Write-Host "Using compiler: $cxx"
Write-Host "Using windres : $windres"

$resObj = Join-Path $buildDir "AlwaysOnTopLite.res.o"
$rcFile = Join-Path $srcDir "AlwaysOnTopLite.rc"

& $windres -I $srcDir -i $rcFile -o $resObj -O coff
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$sources = @(
    "main.cpp",
    "AlwaysOnTop.cpp",
    "FrameDrawer.cpp",
    "WindowBorder.cpp",
    "Settings.cpp",
    "SettingsDialog.cpp",
    "ScalingUtils.cpp",
    "WindowCornersUtil.cpp",
    "VirtualDesktopUtils.cpp",
    "WinHookEventIDs.cpp"
) | ForEach-Object { Join-Path $srcDir $_ }

$outExe = Join-Path $distDir "AlwaysOnTopLite.exe"

$args = @(
    "-std=c++20",
    "-Os",
    "-DNDEBUG",
    "-ffunction-sections",
    "-fdata-sections",
    "-Wl,--gc-sections",
    "-municode",
    "-mwindows",
    "-static",
    "-s",
    "-Wall",
    "-Wno-unknown-pragmas",
    "-I$srcDir"
) + $sources + @(
    $resObj,
    "-o", $outExe,
    "-ld2d1",
    "-ldwmapi",
    "-lshcore",
    "-lshlwapi",
    "-lwinmm",
    "-lcomctl32",
    "-lcomdlg32",
    "-lshell32",
    "-lole32",
    "-luuid",
    "-lgdi32",
    "-luser32",
    "-ladvapi32"
)

Write-Host "Compiling AlwaysOnTopLite.exe..."
& $cxx @args
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$info = Get-Item $outExe
Write-Host "SUCCESS: $outExe ($([Math]::Round($info.Length / 1KB, 1)) KB)"
