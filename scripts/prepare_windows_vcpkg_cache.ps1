# Run from the repository root after setting up GCC and bootstrapping vcpkg.
param(
    [Parameter(Mandatory)]
    [ValidateSet('x64-mingw-static-release', 'arm64-mingw-static-release')]
    [string]$Triplet,
    [switch]$Tests
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

if ($Triplet -eq 'x64-mingw-static-release') {
    $target = 'x86_64-w64-mingw32'
    $packages = msys2 -c 'pacman -Q'
    $ucrt = @($packages | Where-Object { $_ -like 'mingw-w64-ucrt-x86_64-*' })
    if (-not ($ucrt -like 'mingw-w64-ucrt-x86_64-gcc *')) { throw 'Missing UCRT64 GCC package' }
    [Array]::Sort($ucrt, [StringComparer]::Ordinal)
    $toolchain = $ucrt -join "`n"
} else {
    $target = 'aarch64-w64-mingw32'
    $toolchain = $env:ARM_GCC_ARCHIVE
    if ($toolchain -notmatch ' sha256:[a-f0-9]{64}$') { throw 'Missing verified Arm GCC archive identity' }
}

# Track the sysroot/runtime as well as vcpkg's own compiler checks.
$fingerprint = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData(
    [Text.Encoding]::UTF8.GetBytes($toolchain))).ToLowerInvariant()
$env:DEEPSUKI_MINGW_ABI = $fingerprint

# PATH stays ABI-tracked. Exclude setup-msys2's per-run wrapper directory and unrelated runner tools.
$gcc = (Get-Command gcc.exe -CommandType Application | Select-Object -First 1).Source
$compilerBin = Split-Path $gcc
if ((& $gcc -dumpmachine) -ne $target) { throw "Expected GCC targeting $target" }
$gitBin = Split-Path (Get-Command git.exe -CommandType Application | Select-Object -First 1).Source
$env:Path = @($compilerBin, $gitBin, $PSHOME, "$env:SystemRoot\System32", $env:SystemRoot) -join ';'

# The dry-run emits vcpkg's actual package ABI hashes without building dependencies.
# Installation must use this same PATH, triplets, tool-version flag and feature selection.
$plan = 'build/windows-vcpkg-packages.config'
$vcpkgArgs = @('install', '--triplet', $Triplet, '--host-triplet', $Triplet,
    '--x-abi-tools-use-exact-versions', '--dry-run', "--x-write-nuget-packages-config=$plan")
if ($Tests) { $vcpkgArgs += '--x-feature=tests' }
& "$env:VCPKG_ROOT/vcpkg.exe" @vcpkgArgs
$planXml = [xml](Get-Content -Raw -LiteralPath $plan)
if (-not $planXml.packages.package) { throw 'Empty vcpkg dependency ABI plan' }
foreach ($package in $planXml.packages.package) {
    if ($package.version -notmatch '-vcpkg[a-f0-9]{64}$') { throw "Missing ABI for $($package.id)" }
}

"DEEPSUKI_VCPKG_PATH=$env:Path" >> $env:GITHUB_ENV
"DEEPSUKI_MINGW_ABI=$fingerprint" >> $env:GITHUB_ENV
"toolchain=$fingerprint" >> $env:GITHUB_OUTPUT
"plan=$((Get-FileHash -LiteralPath $plan -Algorithm SHA256).Hash.ToLowerInvariant())" >> $env:GITHUB_OUTPUT
