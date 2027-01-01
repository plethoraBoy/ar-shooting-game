# Build + cook + package Photon for Android arm64 (ASTC), data embedded in APK.
# Usage: powershell -ExecutionPolicy Bypass -File Scripts\package_android.ps1
. "$PSScriptRoot\env.ps1"
$Root = Split-Path -Parent $PSScriptRoot
$UAT = 'E:\Unreal\UE_5.9\Engine\Build\BatchFiles\RunUAT.bat'
$UProject = Join-Path $Root 'Photon\Photon.uproject'
$Dist = Join-Path $Root 'dist'
New-Item -ItemType Directory -Force -Path $Dist | Out-Null

& $UAT BuildCookRun `
  -project="$UProject" -noP4 -platform=Android -cookflavor=ASTC `
  -clientconfig=Development -cook -build -stage -pak -package `
  -archive -archivedirectory="$Dist" -nodebuginfo -utf8output

Write-Host "UAT_EXIT=$LASTEXITCODE"
Get-ChildItem (Join-Path $Dist 'Android_ASTC') -Filter '*.apk' -ErrorAction SilentlyContinue |
  ForEach-Object { Write-Host "APK: $($_.FullName) $([math]::Round($_.Length/1MB,1)) MB" }
