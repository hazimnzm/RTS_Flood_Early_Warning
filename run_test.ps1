# Builds and simulates the workload test.
# Usage: .\run_test.ps1 [Normal|Stress]
param(
  [ValidateSet('Normal', 'Stress')]
  [string]$Mode = 'Normal'
)

Set-Location $PSScriptRoot

$cli = "$HOME\.wokwi\bin\wokwi-cli.exe"
if (-not (Test-Path $cli)) { throw "wokwi-cli not found at $cli" }
if (-not $env:WOKWI_CLI_TOKEN) {
  $env:WOKWI_CLI_TOKEN = [Environment]::GetEnvironmentVariable('WOKWI_CLI_TOKEN', 'User')
}
if (-not $env:WOKWI_CLI_TOKEN) {
  throw 'WOKWI_CLI_TOKEN is not set. Create a token at https://wokwi.com/dashboard/ci, then run: setx WOKWI_CLI_TOKEN "wok_MtdmCm7DcAgooK5R3q77y7pouZ5yWc2o0b3ffe9c"'
}

$previousFlags = $env:PLATFORMIO_BUILD_FLAGS
try {
  if ($Mode -eq 'Stress') { $env:PLATFORMIO_BUILD_FLAGS = '-DWORKLOAD_STRESS' }
  else { $env:PLATFORMIO_BUILD_FLAGS = $null }
  pio run -c platformio_test.ini -e workload_test
  if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
}
finally {
  $env:PLATFORMIO_BUILD_FLAGS = $previousFlags
}

$log = "results_$($Mode.ToLower()).csv"
if (Test-Path $log) { Remove-Item $log }

# The test lasts 10 s; 15 s of simulation leaves room for boot and the summary.
& $cli test_workload --timeout 15000 --timeout-exit-code 0 --serial-log-file $log
if ($LASTEXITCODE -ne 0) { throw "Simulation failed (exit code $LASTEXITCODE)" }
if (-not (Select-String -Path $log -Pattern '# TEST_COMPLETE' -Quiet)) {
  throw "Test did not finish: no '# TEST_COMPLETE' line in $log"
}
Write-Host "Saved $Mode results to $log"
