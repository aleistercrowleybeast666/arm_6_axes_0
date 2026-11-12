$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
# Generate source only. Never invokes FLASH or sends serial/CAN commands.
python (Join-Path $root 'design-v5/generate_v5.py')
if ($LASTEXITCODE -ne 0) { throw 'Visual generation failed' }
python (Join-Path $root 'design-v5/validate_interactions.py')
if ($LASTEXITCODE -ne 0) { throw 'Interaction validation failed' }
python (Join-Path $root 'design-v5/write_protocol_contract.py')
if ($LASTEXITCODE -ne 0) { throw 'Contract validation failed' }
python (Join-Path $root 'native-v5/sources/build_redesign.py')
if ($LASTEXITCODE -ne 0) { throw 'Native source generation failed; save/close the official project if files are locked' }
Copy-Item -LiteralPath (Join-Path $root 'dist/DWIN_SET/23_Unicode16.bin') -Destination (Join-Path $root 'native-v5/DWIN_SET/23_Unicode16.bin') -Force
python (Join-Path $root 'native-v5/sources/verify_redesign.py')
if ($LASTEXITCODE -ne 0) { throw 'Native source validation failed' }
Write-Host 'Sources generated only. Use the official DGUS and ICL tools, then verify compiled binaries.'
