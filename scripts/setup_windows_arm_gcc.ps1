# Arm's native builds are pre-releases. Some weeks only ship cross compilers.
$ErrorActionPreference = 'Stop'
$repo = 'arm/gnu-toolchain-for-windows-on-arm64'
$releases = Invoke-RestMethod "https://api.github.com/repos/$repo/releases"
$asset = $releases | Where-Object { -not $_.draft } | Sort-Object published_at -Descending |
    ForEach-Object { $_.assets } | Where-Object {
        $_.name -match '^aarch64-w64-mingw32-\d{4}\.\d{2}\.\d{2}\.zip$' -and $_.state -eq 'uploaded'
    } | Select-Object -First 1
if ($asset.digest -notmatch '^sha256:[a-f0-9]{64}$') { throw 'No verifiable native Arm GCC archive' }
$zip = Join-Path $env:RUNNER_TEMP $asset.name
Write-Host "Downloading $($asset.name) $($asset.digest)"
Invoke-WebRequest $asset.browser_download_url -OutFile $zip
if ("sha256:$((Get-FileHash $zip -Algorithm SHA256).Hash)" -ne $asset.digest) {
    throw 'Arm GCC checksum mismatch'
}
$prefix = Join-Path $env:RUNNER_TEMP 'arm-gcc'
Expand-Archive -LiteralPath $zip -DestinationPath $prefix
"$prefix\bin" >> $env:GITHUB_PATH
