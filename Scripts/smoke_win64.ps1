# Win64 runtime smoke: launch the game standalone (-game, editor binaries),
# let the splash -> menu auto-transition run and all C++ UMG screens construct,
# then scan the log for fatal/error lines. Does NOT click through gameplay.
# Usage: powershell -ExecutionPolicy Bypass -File Scripts\smoke_win64.ps1
$Root = Split-Path -Parent $PSScriptRoot
$Editor = 'E:\Unreal\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe'
$UProject = Join-Path $Root 'Photon\Photon.uproject'
$LogDir = Join-Path $Root 'Photon\Saved\Logs'
$Before = @{}
if (Test-Path $LogDir) {
  Get-ChildItem $LogDir -Filter '*.log' | ForEach-Object { $Before[$_.Name] = $_.LastWriteTime }
}

# Launch and kill after the observation window so the splash timer + menu
# construction are exercised (an immediate quit would skip them).
$GameArgs = @("`"$UProject`"", '-game', '-windowed', '-ResX=540', '-ResY=960', '-nosplash')

Write-Host "Launching standalone game for 35s smoke..."
$P = Start-Process -FilePath $Editor -ArgumentList $GameArgs -PassThru
Start-Sleep -Seconds 35

$Exited = $P.HasExited
if (-not $Exited) {
  Write-Host "Game still running after 35s (good - no startup crash). Stopping..."
  try { $P.CloseMainWindow() | Out-Null; Start-Sleep 6 } catch {}
  if (-not $P.HasExited) { Stop-Process -Id $P.Id -Force -ErrorAction SilentlyContinue }
} else {
  Write-Host "PROCESS EXITED EARLY with code $($P.ExitCode) (possible crash)."
}

Start-Sleep -Seconds 2
$Newest = Get-ChildItem $LogDir -Filter 'Photon*.log' -ErrorAction SilentlyContinue |
  Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $Newest) { $Newest = Get-ChildItem $LogDir -Filter '*.log' | Sort-Object LastWriteTime -Descending | Select-Object -First 1 }
Write-Host "Log: $($Newest.FullName)"
if ($Newest) {
  $Bad = Select-String -Path $Newest.FullName -Pattern 'Fatal error|Unhandled Exception|Assertion failed|Ensure condition failed|LogOutputDevice: Error|=== Critical error' |
    Where-Object { $_.Line -notmatch 'Error loading|Failed to find' }
  if ($Bad) {
    Write-Host "POTENTIAL RUNTIME ERRORS:" -ForegroundColor Red
    $Bad | Select-Object -First 30 | ForEach-Object { $_.Line.Trim() }
  } else {
    Write-Host "No fatal/assert markers found." -ForegroundColor Green
  }
  Write-Host "--- last 25 log lines ---"
  Get-Content $Newest.FullName -Tail 25
}
