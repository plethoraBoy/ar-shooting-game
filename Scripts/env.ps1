# Source this in a PowerShell session before building/packaging/running adb:
#   . .\Scripts\env.ps1
$Root = Split-Path -Parent $PSScriptRoot
$env:JAVA_HOME = Join-Path $Root 'tools\jdk21\jdk-21.0.13.1+2'
$env:ANDROID_HOME = Join-Path $env:LOCALAPPDATA 'Android\Sdk'
$env:ANDROID_SDK_ROOT = $env:ANDROID_HOME
$env:NDKROOT = Join-Path $env:ANDROID_HOME 'ndk\27.2.12479018'
$env:PATH = "$env:JAVA_HOME\bin;$env:ANDROID_HOME\platform-tools;$env:ANDROID_HOME\cmdline-tools\latest\bin;$env:PATH"
Write-Host "JAVA_HOME=$env:JAVA_HOME"
Write-Host "ANDROID_HOME=$env:ANDROID_HOME"
Write-Host "NDKROOT=$env:NDKROOT"
java -version
adb version | Select-Object -First 1
