param(
    [switch]$Clean,
    [string]$Ndk = "C:\Users\hunter\AppData\Local\Temp\opencode\ndk\android-ndk-r27c",
    [string]$SdkCmake = "C:\Users\hunter\AppData\Local\Android\Sdk\cmake\3.22.1\bin\cmake.exe",
    [string]$Ninja = "C:\Users\hunter\AppData\Local\Android\Sdk\cmake\3.22.1\bin\ninja.exe"
)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$Build = Join-Path $Root "build"
$Toolchain = Join-Path $Ndk "build\cmake\android.toolchain.cmake"
$Strip = Join-Path $Ndk "toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe"

if ($Clean -and (Test-Path $Build)) { Remove-Item -Recurse -Force $Build }
New-Item -ItemType Directory -Force -Path $Build | Out-Null

& $SdkCmake -S $Root -B $Build -G Ninja `
    "-DCMAKE_TOOLCHAIN_FILE=$Toolchain" `
    "-DCMAKE_MAKE_PROGRAM=$Ninja" `
    "-DANDROID_ABI=arm64-v8a" `
    "-DANDROID_PLATFORM=android-27" `
    "-DCMAKE_BUILD_TYPE=Release"
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed ($LASTEXITCODE)" }

& $SdkCmake --build $Build --target IIPavlovMenu
if ($LASTEXITCODE -ne 0) { throw "cmake build failed ($LASTEXITCODE)" }

$Lib = Join-Path $Build "libIIPavlovMenu.so"
$Stripped = Join-Path $Build "libIIPavlovMenu.stripped.so"
Copy-Item -Force $Lib $Stripped
& $Strip --strip-unneeded $Stripped
if ($LASTEXITCODE -ne 0) { throw "strip failed ($LASTEXITCODE)" }

$Hash = Get-FileHash -Algorithm MD5 $Stripped
$Len = (Get-Item $Stripped).Length
Write-Output "BUILT $Stripped"
Write-Output "SIZE  $Len"
Write-Output "MD5   $($Hash.Hash.ToLower())"
