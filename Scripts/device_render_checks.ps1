# Project Photon — on-device rendering acceptance capture (requirements 1-12).
#
# This script NEVER fabricates frames or measurements. It requires a connected,
# authorized ARCore Android device. For each requirement it asks the operator to
# frame the shot on the phone, then captures a real screencap named req_XX_*.png
# into artifacts/device_captures/<timestamp>/ and records gfxinfo frame stats.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File Scripts\device_render_checks.ps1
#   (optional) -ApkPath dist\Android_ASTC\Photon-arm64.apk -Install
param(
  [string]$ApkPath = "",
  [switch]$Install,
  [string]$Package = "com.photon.arlasertag"
)
. "$PSScriptRoot\env.ps1"

$devices = (adb devices | Select-String -Pattern '\bdevice\b' | Where-Object { $_ -notmatch 'List of devices' })
if (-not $devices) {
  Write-Host "NO DEVICE: connect an ARCore phone with USB debugging authorized." -ForegroundColor Red
  Write-Host "No req_*.png or on-device numbers were generated. This is a hard blocker, not a pass." -ForegroundColor Yellow
  exit 2
}

$Stamp = Get-Date -Format "yyyyMMdd_HHmmss"
$OutDir = Join-Path $PSScriptRoot "..\artifacts\device_captures\$Stamp"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path

if ($Install -and $ApkPath -and (Test-Path $ApkPath)) {
  adb install -r $ApkPath
  $Obb = Get-ChildItem (Split-Path $ApkPath) -Filter '*.obb' -ErrorAction SilentlyContinue | Select-Object -First 1
  if ($Obb) { adb shell mkdir -p /sdcard/Android/obb/$Package; adb push $Obb.FullName /sdcard/Android/obb/$Package/$($Obb.Name) }
}

adb shell pm grant $Package android.permission.CAMERA 2>$null
adb shell am start -n "$Package/com.epicgames.unreal.GameActivity" | Out-Null
Start-Sleep -Seconds 6

# name, instruction. Operator positions the scene; Enter captures.
$shots = @(
  @{ f="req_01_noise_wide.png";    t="REQ 1/12 NOISE (wide): frame the whole AR floor from standing height, then press Enter." },
  @{ f="req_01_noise_close.png";   t="REQ 1 NOISE (30cm): move phone ~30cm above the floor and fill frame with it, then Enter." },
  @{ f="req_02_normal_blaster.png";t="REQ 2 NORMAL: aim blaster at a raking virtual light / rotate view so seams catch light, then Enter." },
  @{ f="req_03_roughness.png";     t="REQ 3 ROUGHNESS: show blaster metal + polymer + cell in one frame, then Enter." },
  @{ f="req_04_ao.png";            t="REQ 4 AO: close on blaster panel gaps/vents, then Enter." },
  @{ f="req_05_sun_shadow.png";    t="REQ 5 SUN/SHADOW: frame a drone casting a shadow on the floor next to a real shadow, then Enter." },
  @{ f="req_06_lods.png";          t="REQ 6 LOD: capture a drone close, then (after it moves away) far, to show LOD switch. Press Enter for current frame." },
  @{ f="req_07_clearcoat.png";     t="REQ 7 CLEAR COAT: open BLASTER ARMORY (offline viewer) and frame the paint highlight, then Enter." },
  @{ f="req_08_reflections.png";   t="REQ 8 REFLECTION: frame blaster so environment reflection is visible, then Enter." },
  @{ f="req_09_depth.png";         t="REQ 9 DEPTH: frame a far drone (desaturated/faded) and the near blaster, then Enter." },
  @{ f="req_10_motionblur.png";    t="REQ 10 MOTION BLUR: rotate the phone at normal play speed and capture (virtual content should stay sharp), Enter." },
  @{ f="req_11_bloom.png";         t="REQ 11 BLOOM: fire at a drone so laser/muzzle/emissive bloom is visible over the camera, then Enter." },
  @{ f="req_12_aces.png";          t="REQ 12 ACES: frame a bright virtual emissive next to a bright real-world area, then Enter." },
  @{ f="camera_ref.png";           t="REFERENCE: cover/remove virtual objects if possible and capture the raw camera view for color-delta, then Enter." }
)

foreach ($s in $shots) {
  Write-Host ""
  Write-Host $s.t -ForegroundColor Cyan
  Read-Host "    Press Enter to capture $($s.f) (or type s to skip)" | Out-Null
  $path = Join-Path $OutDir $s.f
  adb exec-out screencap -p > $path
  if ((Get-Item $path -ErrorAction SilentlyContinue).Length -lt 1000) {
    Write-Host "    capture failed/empty" -ForegroundColor Red
  } else {
    Write-Host "    saved $path ($([math]::Round((Get-Item $path).Length/1KB)) KB)" -ForegroundColor Green
  }
}

# Frame timing: gfxinfo aggregate + UE frame markers from logcat.
adb shell dumpsys gfxinfo $Package > (Join-Path $OutDir "gfxinfo.txt")
adb logcat -d > (Join-Path $OutDir "logcat.txt")
Write-Host ""
Write-Host "Captures + gfxinfo + logcat in: $OutDir" -ForegroundColor Green
Write-Host "Next: python Scripts/analyze_render_captures.py `"$OutDir`""
