# Fingerprint the native LLVM/MinGW environment selected by the caller.
param([Parameter(Mandatory)][ValidateSet('x64', 'arm64')][string]$Architecture)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

if ($Architecture -eq 'x64') {
    $packages = msys2 -c 'pacman -Q'
    $clang = @($packages | Where-Object { $_ -like 'mingw-w64-clang-x86_64-*' })
    if (-not ($clang -like 'mingw-w64-clang-x86_64-clang *')) { throw 'Missing CLANG64 Clang package' }
    [Array]::Sort($clang, [StringComparer]::Ordinal)
    $toolchain = $clang -join "`n"
} else {
    $toolchain = $env:LLVM_MINGW_ARCHIVE
    if ($toolchain -notmatch ' sha256:[a-f0-9]{64}$') { throw 'Missing verified llvm-mingw archive identity' }
}

# Track the sysroot/runtime and the installed native libraries, not just the Clang version.
[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData(
    [Text.Encoding]::UTF8.GetBytes($toolchain))).ToLowerInvariant()
