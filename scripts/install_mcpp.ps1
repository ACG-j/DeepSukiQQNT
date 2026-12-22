# Install the official portable mcpp bundle for the current Windows host.
# The openkal bundle contains the native Windows x64 and ARM64 runners; mcpp.exe
# selects the runner and image that match this machine.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

$base = 'https://github.com/mcpp-community/mcpp/releases/latest/download'
$archive = Join-Path $env:RUNNER_TEMP 'mcpp-openkal-bundle.tar.gz'
$checksumFile = "$archive.sha256"
Invoke-WebRequest "$base/mcpp-openkal-bundle.tar.gz" -OutFile $archive -MaximumRetryCount 3
Invoke-WebRequest "$base/mcpp-openkal-bundle.tar.gz.sha256" -OutFile $checksumFile -MaximumRetryCount 3
$expected = (Get-Content $checksumFile -Raw).Trim().Split()[0]
$actual = (Get-FileHash $archive -Algorithm SHA256).Hash.ToLowerInvariant()
if ($expected -notmatch '^[a-f0-9]{64}$' -or $actual -ne $expected) {
  throw "mcpp bundle SHA-256 mismatch: expected $expected, got $actual"
}

$destination = Join-Path $env:RUNNER_TEMP 'mcpp-openkal'
New-Item -ItemType Directory -Force -Path $destination | Out-Null
& tar.exe -xzf $archive -C $destination --strip-components=1
if ($LASTEXITCODE -ne 0) { throw 'Unable to extract the mcpp openkal bundle' }
$mcpp = Join-Path $destination 'bin/mcpp.exe'
if (-not (Test-Path -LiteralPath $mcpp -PathType Leaf)) { throw "Missing mcpp launcher: $mcpp" }
(Join-Path $destination 'bin') >> $env:GITHUB_PATH
"MCPP_ROOT=$destination" >> $env:GITHUB_ENV
"MCPP_ID=$actual" >> $env:GITHUB_ENV
if ($env:GITHUB_OUTPUT) { "id=$actual" >> $env:GITHUB_OUTPUT }
& $mcpp --version
& $mcpp self config --mirror GLOBAL
