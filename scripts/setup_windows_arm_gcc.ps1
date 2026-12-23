# Arm's native builds are pre-releases. Some weeks only ship cross compilers.
$ErrorActionPreference = 'Stop'
$repo = 'arm/gnu-toolchain-for-windows-on-arm64'
$releases = Invoke-RestMethod "https://api.github.com/repos/$repo/releases"
$assets = $releases | Where-Object { -not $_.draft } | Sort-Object published_at -Descending |
    ForEach-Object { $_.assets } | Where-Object {
        $_.name -match '^aarch64-w64-mingw32-\d{4}\.\d{2}\.\d{2}\.zip$' -and $_.state -eq 'uploaded'
    } | Select-Object -First 2

# Try the preceding native snapshot only on a compiler failure, never on a bad download.
function Test-ModuleConsumer($prefix) {
    $PSNativeCommandUseErrorActionPreference = $false
    $compiler = Join-Path $prefix 'bin/g++.exe'
    $probe = Join-Path $PSScriptRoot 'module_probe'
    # Each compiler must create and consume its own BMI cache.
    Push-Location $prefix
    try {
        foreach ($unit in 'containers.cppm', 'containers_consumer.cpp') {
            & $compiler -std=c++26 -fmodules -O3 -DNDEBUG -c (Join-Path $probe $unit)
            if ($LASTEXITCODE -ne 0) { return $false }
        }
        return $true
    } finally {
        Pop-Location
    }
}

foreach ($asset in $assets) {
    if ($asset.digest -notmatch '^sha256:[a-f0-9]{64}$') { throw 'No verifiable native Arm GCC archive' }
    $zip = Join-Path $env:RUNNER_TEMP $asset.name
    Write-Host "Downloading $($asset.name) $($asset.digest)"
    Invoke-WebRequest $asset.browser_download_url -OutFile $zip
    if ("sha256:$((Get-FileHash $zip -Algorithm SHA256).Hash)" -ne $asset.digest) {
        throw 'Arm GCC checksum mismatch'
    }
    $prefix = Join-Path $env:RUNNER_TEMP "arm-gcc-$($asset.id)"
    Expand-Archive -LiteralPath $zip -DestinationPath $prefix
    if (Test-ModuleConsumer $prefix) {
        Write-Host "Selected $($asset.name)"
        "$prefix\bin" >> $env:GITHUB_PATH
        "ARM_GCC_ARCHIVE=$($asset.name) $($asset.digest)" >> $env:GITHUB_ENV
        exit 0
    }
    Write-Warning "$($asset.name) failed the C++26 header/module consumer probe"
}
throw 'No compatible native Arm GCC snapshot found'
