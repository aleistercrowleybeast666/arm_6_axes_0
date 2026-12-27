param(
    [Parameter(Mandatory=$true)][string]$Runtime,
    [string]$RuntimeExe='electron.exe'
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$runtimePath=(Resolve-Path -LiteralPath $Runtime).Path
if ((Get-Content -LiteralPath "$runtimePath\version" -Raw).Trim() -ne '45.4.1') {
    throw 'Use a Windows x64 Electron 45.4.1 runtime.'
}
if (!(Test-Path -LiteralPath "$runtimePath\$RuntimeExe" -PathType Leaf)) {throw 'Missing Electron executable.'}
$out=Join-Path $root 'build\arm-ble\windows'
$target=Join-Path $out 'LinqiaoArmBLE'
$source=Join-Path $target 'resources\app'
New-Item -ItemType Directory -Path $source -Force | Out-Null
if (Test-Path "$target\resources\app.asar") { throw 'Conflicting app.asar in build folder.' }
# Only redistribute the runtime and its licence files. Do not copy another app's resources.
Get-ChildItem -LiteralPath $runtimePath -File | Where-Object { $_.Extension -ne '.exe' } |
    Copy-Item -Destination $target -Force
Copy-Item -LiteralPath "$runtimePath\$RuntimeExe" -Destination "$target\LinqiaoArmBLE.exe" -Force
Copy-Item -LiteralPath "$runtimePath\locales" -Destination $target -Recurse -Force
Get-ChildItem -LiteralPath "$PSScriptRoot\desktop" -File | Copy-Item -Destination $source -Force
Copy-Item -LiteralPath "$PSScriptRoot\web" -Destination $source -Recurse -Force
python.exe "$PSScriptRoot\build_mesh.py" "$source\web\mesh.js"
if ($LASTEXITCODE -ne 0) {throw 'Model build failed.'}
$smoke=Start-Process -FilePath "$target\LinqiaoArmBLE.exe" -ArgumentList '--offline-smoke' -PassThru -WindowStyle Hidden
if (!$smoke.WaitForExit(30000)) { $smoke.Kill(); throw 'App smoke test timed out.' }
if ($smoke.ExitCode -ne 0) {throw "App smoke test failed ($($smoke.ExitCode))."}
$zip=Join-Path $out 'LinqiaoArmBLE-win-x64.zip'
$pending=Join-Path $out ('pending-'+[Guid]::NewGuid().ToString('N')+'.zip')
tar.exe -a -cf $pending -C $out 'LinqiaoArmBLE'
if ($LASTEXITCODE -ne 0) {throw 'Archive creation failed.'}
python.exe -c "from zipfile import ZipFile; import sys; sys.exit(1 if ZipFile(sys.argv[1]).testzip() else 0)" $pending
if ($LASTEXITCODE -ne 0) {throw 'Archive verification failed.'}
Move-Item -LiteralPath $pending -Destination $zip -Force
Write-Output $zip
