# Install the verified Windows x64 host tool for subsequent Actions steps.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$archive = 'mcpp-windows-x86_64.zip'
$base = 'https://github.com/mcpp-community/mcpp/releases/latest/download'
$zip = Join-Path $env:RUNNER_TEMP $archive
Invoke-WebRequest "$base/$archive" -OutFile $zip -MaximumRetryCount 3
Invoke-WebRequest "$base/$archive.sha256" -OutFile "$zip.sha256" -MaximumRetryCount 3
$checksum = (Get-Content "$zip.sha256" -Raw).Trim()
if ($checksum -notmatch '^([a-f0-9]{64})\s+\*?mcpp-windows-x86_64\.zip$' -or
    (Get-FileHash $zip -Algorithm SHA256).Hash -ne $Matches[1]) {
  throw 'mcpp archive SHA-256 mismatch or invalid checksum file'
}
$destination = Join-Path $env:RUNNER_TEMP 'mcpp-win'
Expand-Archive -LiteralPath $zip -DestinationPath $destination
$mcpp = @(Get-Item "$destination/*/bin/mcpp.exe")
if ($mcpp.Count -ne 1) { throw 'Expected one official mcpp executable' }
$mcpp[0].DirectoryName >> $env:GITHUB_PATH
& $mcpp[0].FullName --version
& $mcpp[0].FullName self config --mirror GLOBAL
"MCPP_ROOT=$($mcpp[0].Directory.Parent.FullName)" >> $env:GITHUB_ENV
"MCPP_ID=$((Get-FileHash $zip -Algorithm SHA256).Hash)" >> $env:GITHUB_ENV
