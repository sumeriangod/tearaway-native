param(
    [Parameter(Mandatory)][string]$SdkRoot,
    [string]$VulkanInclude = "$env:VULKAN_SDK/Include",
    [switch]$BridgeOnly
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path -LiteralPath "$PSScriptRoot/..").Path
$sdk = (Resolve-Path -LiteralPath $SdkRoot).Path
$include = (Resolve-Path -LiteralPath $VulkanInclude).Path
$build = Join-Path $repo 'build/dlss-bridge'
& cmake -S "$repo/gpu/dlss_bridge" -B $build -G 'Visual Studio 17 2022' -A x64 "-DDLSS_SDK_ROOT=$sdk" "-DVULKAN_INCLUDE=$include"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& cmake --build $build --config Release
if ($LASTEXITCODE) { exit $LASTEXITCODE }
if ($BridgeOnly) { return }

$bin = (Resolve-Path -LiteralPath "$repo/build/cmake/clang64/bin").Path
$runtime = (Resolve-Path -LiteralPath "$sdk/lib/Windows_x86_64/rel/nvngx_dlss.dll").Path
$license = (Resolve-Path -LiteralPath "$sdk/LICENSE.txt").Path
Copy-Item -LiteralPath "$build/Release/tearaway_dlss.dll",$runtime -Destination $bin
Copy-Item -LiteralPath $license -Destination "$bin/NVIDIA-DLSS-LICENSE.txt"
