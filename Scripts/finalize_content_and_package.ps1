# Final content pipeline + Android package for Project Photon.
# Runs AFTER the C++ editor module is built (Build.bat PhotonEditor ...).
#   1) imports PBR textures + builds M_Photon* materials + LODs (editor commandlet)
#   2) creates Photon Blueprint subclasses (editor commandlet)
#   3) BuildCookRun package #3 (Android ASTC, data embedded)
#
# Usage: powershell -ExecutionPolicy Bypass -File Scripts\finalize_content_and_package.ps1
param([switch]$SkipPackage)

. "$PSScriptRoot\env.ps1"
$Root = Split-Path -Parent $PSScriptRoot
$EditorCmd = 'E:\Unreal\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$UProject = Join-Path $Root 'Photon\Photon.uproject'

# Use FORWARD SLASHES in -script paths: UE's command-line parser treats "\t"
# in "\tools" as a tab and fails to load the script.
$MatScript = (Join-Path $Root 'tools\build_render_materials.py') -replace '\\','/'
$BpScript  = (Join-Path $Root 'tools\create_blueprints.py') -replace '\\','/'
$UProjFwd  = $UProject -replace '\\','/'

Write-Host "=== [1/3] Materials + textures + LODs ===" -ForegroundColor Cyan
& $EditorCmd $UProject -run=PythonScript "-script=$MatScript" -unattended -nullrhi -nosplash -log="$Root\materials_build.log"
Write-Host "materials exit=$LASTEXITCODE (see materials_build.log; PHOTON_MAT_DONE marks success)"

Write-Host "=== [2/3] Blueprint assets ===" -ForegroundColor Cyan
& $EditorCmd $UProject -run=PythonScript "-script=$BpScript" -unattended -nullrhi -nosplash -log="$Root\blueprints_build.log"
Write-Host "blueprints exit=$LASTEXITCODE (PHOTON_BP_DONE marks success)"

if ($SkipPackage) { Write-Host "SkipPackage set; done."; exit 0 }

Write-Host "=== [3/3] Package Android APK ===" -ForegroundColor Cyan
& (Join-Path $PSScriptRoot 'package_android.ps1')
