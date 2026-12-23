# Run from the repository root after setting up LLVM/Clang and bootstrapping vcpkg.
param(
    [Parameter(Mandatory)]
    [ValidateSet('x64-mingw-static-release', 'arm64-mingw-static-release')]
    [string]$Triplet,
    [switch]$Tests
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

$arch = $Triplet.Split('-')[0]
$allowedTargets = if ($arch -eq 'x64') {
    @('x86_64-w64-windows-gnu', 'x86_64-w64-mingw32')
} else {
    @('aarch64-w64-windows-gnu', 'aarch64-w64-mingw32')
}
$fingerprint = & "$PSScriptRoot/mingw_abi.ps1" -Architecture $arch
$env:DEEPSUKI_MINGW_ABI = $fingerprint

# PATH stays ABI-tracked. Exclude setup-msys2's per-run wrapper directory and unrelated runner tools.
$clang = (Get-Command clang.exe -CommandType Application | Select-Object -First 1).Source
$compilerBin = Split-Path $clang
$machine = (& $clang -dumpmachine).Trim()
if ($machine -notin $allowedTargets) { throw "Expected Clang targeting $($allowedTargets -join ' or '), got $machine" }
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
