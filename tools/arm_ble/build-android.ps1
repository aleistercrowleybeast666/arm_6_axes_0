param([string]$SdkRoot=$env:ANDROID_SDK_ROOT, [string]$SigningKey, [string]$KeyAlias='linqiao-ble-dev')
$ErrorActionPreference='Stop'
if (!$SdkRoot) { throw 'Pass -SdkRoot with Android Platform 35 and Build Tools 35.0.0.' }
$tools=Join-Path $SdkRoot 'build-tools\35.0.0'
$platform=Join-Path $SdkRoot 'platforms\android-35\android.jar'
$env:JAVA_HOME=Split-Path (Split-Path (Get-Command javac.exe).Source)
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$dist=Join-Path $root 'build\arm-ble\android'
$work=Join-Path $dist ([Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path "$work\classes","$work\dex" -Force | Out-Null
function Invoke-ArmBuild([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) {throw "$Program failed ($LASTEXITCODE)."}
}
$src=Join-Path $PSScriptRoot 'android'
Invoke-ArmBuild python.exe @("$PSScriptRoot\build_mesh.py","$work\mesh.js")
Invoke-ArmBuild "$tools\aapt2.exe" @('compile','--dir',"$src\res",'-o',"$work\res.zip")
Invoke-ArmBuild "$tools\aapt2.exe" @('link','-I',$platform,'--manifest',"$src\AndroidManifest.xml",
    '-o',"$work\unsigned.apk","$work\res.zip")
Invoke-ArmBuild javac.exe @('--release','11','-encoding','UTF-8','-classpath',$platform,'-d',"$work\classes","$src\MainActivity.java")
Invoke-ArmBuild jar.exe @('cf',"$work\app.jar",'-C',"$work\classes",'.')
Invoke-ArmBuild "$tools\d8.bat" @('--lib',$platform,'--min-api','29','--output',"$work\dex","$work\app.jar")
Add-Type -AssemblyName 'System.IO.Compression'
Add-Type -AssemblyName 'System.IO.Compression.FileSystem'
$zip=[IO.Compression.ZipFile]::Open("$work\unsigned.apk",[IO.Compression.ZipArchiveMode]::Update)
try {
    # aapt2 on Windows emits backslashes for nested assets. AssetManager uses POSIX paths.
    Get-ChildItem -LiteralPath "$PSScriptRoot\web" -File | ForEach-Object {
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,$_.FullName,('assets/web/' + $_.Name)) | Out-Null
    }
    [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$work\mesh.js",'assets/web/mesh.js') | Out-Null
    [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$work\dex\classes.dex",'classes.dex') | Out-Null
} finally { $zip.Dispose() }
Invoke-ArmBuild "$tools\zipalign.exe" @('-f','-p','4',"$work\unsigned.apk","$work\aligned.apk")
$prior=$env:ARM_BLE_KEY_PASSWORD
try {
    if (!$SigningKey) {
        $local=Join-Path $env:LOCALAPPDATA 'LinqiaoArmBLE\dev'
        New-Item -ItemType Directory -Path $local -Force | Out-Null
        $SigningKey=Join-Path $local 'debug.jks'
        $env:ARM_BLE_KEY_PASSWORD='android'
        if (!(Test-Path -LiteralPath $SigningKey)) {
            Invoke-ArmBuild keytool.exe @('-genkeypair','-keystore',$SigningKey,'-storepass:env','ARM_BLE_KEY_PASSWORD',
                '-keypass:env','ARM_BLE_KEY_PASSWORD','-alias',$KeyAlias,'-dname','CN=Linqiao Arm BLE Development',
                '-keyalg','RSA','-keysize','2048','-validity','10000','-storetype','JKS')
        }
    } elseif (!$env:ARM_BLE_KEY_PASSWORD) { throw 'Set ARM_BLE_KEY_PASSWORD when supplying a signing key.' }
    $apk=Join-Path $dist 'LinqiaoArmBLE-android.apk'
    $pending=Join-Path $work 'signed.apk'
    Invoke-ArmBuild "$tools\apksigner.bat" @('sign','--ks',$SigningKey,'--ks-key-alias',$KeyAlias,
        '--ks-pass','env:ARM_BLE_KEY_PASSWORD','--key-pass','env:ARM_BLE_KEY_PASSWORD','--out',$pending,"$work\aligned.apk")
    Invoke-ArmBuild "$tools\apksigner.bat" @('verify','--verbose','--print-certs',$pending)
    Invoke-ArmBuild "$tools\zipalign.exe" @('-c','-p','4',$pending)
    Move-Item -LiteralPath $pending -Destination $apk -Force
    Write-Output $apk
} finally { $env:ARM_BLE_KEY_PASSWORD=$prior }
