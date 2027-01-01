# Install the latest packaged APK on a connected ARCore phone and launch it.
# Usage: powershell -ExecutionPolicy Bypass -File Scripts\install_device.ps1
. "$PSScriptRoot\env.ps1"
$Root = Split-Path -Parent $PSScriptRoot
$Apk = Get-ChildItem (Join-Path $Root 'dist') -Recurse -Filter 'Photon-arm64.apk' -ErrorAction SilentlyContinue |
  Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $Apk) { Write-Error 'No APK found under dist/. Run package_android.ps1 first.'; exit 1 }

adb devices
Write-Host "Installing $($Apk.FullName)"
adb install -r $Apk.FullName
# If an OBB exists next to it and data is not embedded, push it too.
$Obb = Get-ChildItem $Apk.DirectoryName -Filter '*.obb' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($Obb) {
  $obbDir = '/sdcard/Android/obb/com.photon.arlasertag'
  adb shell mkdir -p $obbDir
  adb push $Obb.FullName "$obbDir/$($Obb.Name)"
}
adb shell am start -n com.photon.arlasertag/com.epicgames.unreal.GameActivity
adb logcat -c
Write-Host 'Launched. Streaming logcat (Ctrl+C to stop):'
adb logcat | Select-String -Pattern 'Photon|ARCore|Unreal|AndroidRuntime|FATAL'
