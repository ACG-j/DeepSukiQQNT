# Fingerprint the native MinGW environment selected by the caller.
param([Parameter(Mandatory)][ValidateSet('x64', 'arm64')][string]$Architecture)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

if ($Architecture -eq 'x64') {
    $packages = msys2 -c 'pacman -Q'
    $ucrt = @($packages | Where-Object { $_ -like 'mingw-w64-ucrt-x86_64-*' })
    if (-not ($ucrt -like 'mingw-w64-ucrt-x86_64-gcc *')) { throw 'Missing UCRT64 GCC package' }
    [Array]::Sort($ucrt, [StringComparer]::Ordinal)
    $toolchain = $ucrt -join "`n"
} else {
    $toolchain = $env:ARM_GCC_ARCHIVE
    if ($toolchain -notmatch ' sha256:[a-f0-9]{64}$') { throw 'Missing verified Arm GCC archive identity' }
}

# Track the sysroot/runtime and the installed native libraries, not just the GCC version.
[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData(
    [Text.Encoding]::UTF8.GetBytes($toolchain))).ToLowerInvariant()
