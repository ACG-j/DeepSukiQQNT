# Download and verify the latest native mstorsjo/llvm-mingw UCRT toolchain (Clang + libc++ + lld).
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

$arch = if ($env:RUNNER_ARCH -eq 'ARM64') { 'aarch64' } elseif ($env:RUNNER_ARCH -eq 'X64') { 'x86_64' } else {
    throw "Unsupported RUNNER_ARCH for llvm-mingw: $env:RUNNER_ARCH"
}
$repo = 'mstorsjo/llvm-mingw'
$release = Invoke-RestMethod "https://api.github.com/repos/$repo/releases/latest"
$pattern = "^llvm-mingw-\d{8}-ucrt-$arch\.zip$"
$asset = $release.assets | Where-Object {
    $_.name -match $pattern -and $_.state -eq 'uploaded'
} | Select-Object -First 1

if (-not $asset) {
    throw "No uploaded native llvm-mingw UCRT archive matching $pattern in $($release.tag_name)"
}
if ($asset.digest -notmatch '^sha256:[a-f0-9]{64}$') {
    throw "Missing verifiable SHA-256 digest for $($asset.name)"
}

$zip = Join-Path $env:RUNNER_TEMP $asset.name
Write-Host "Downloading $($asset.name) $($asset.digest)"
Invoke-WebRequest $asset.browser_download_url -OutFile $zip -MaximumRetryCount 3
$actualDigest = "sha256:$((Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant())"
if ($actualDigest -ne $asset.digest.ToLowerInvariant()) {
    throw "llvm-mingw checksum mismatch: expected $($asset.digest), got $actualDigest"
}

$extractRoot = Join-Path $env:RUNNER_TEMP "llvm-mingw-$($asset.id)"
Expand-Archive -LiteralPath $zip -DestinationPath $extractRoot -Force
$found = @(Get-Item "$extractRoot/*/bin/clang++.exe")
if ($found.Count -ne 1) {
    throw "Expected one clang++.exe under $extractRoot, found $($found.Count)"
}
$prefix = $found[0].Directory.Parent.FullName
$bin = $found[0].Directory.FullName
$clangpp = $found[0].FullName

$machine = (& $clangpp -dumpmachine).Trim()
$allowedMachines = @("$arch-w64-windows-gnu", "$arch-w64-mingw32")
if ($machine -notin $allowedMachines) {
    throw "Unexpected llvm-mingw target: expected one of $($allowedMachines -join ', '), got $machine"
}
& $clangpp --version

$bin >> $env:GITHUB_PATH
"LLVM_MINGW_PREFIX=$($prefix.Replace('\', '/'))" >> $env:GITHUB_ENV
"LLVM_MINGW_ARCHIVE=$($asset.name) $($asset.digest.ToLowerInvariant())" >> $env:GITHUB_ENV
"CC=clang" >> $env:GITHUB_ENV
"CXX=clang++" >> $env:GITHUB_ENV
