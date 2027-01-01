# Photon backend smoke test (PowerShell). Requires the stack on http://localhost:18080.
# Usage: docker compose up -d --build ; ./smoke_test.ps1
$ErrorActionPreference = "Stop"
$Base = "http://localhost:18080"

function CurlJson([string]$Method, [string]$Path, $BodyObj, [string]$Token) {
    $argsList = @("-s", "-X", $Method, "$Base$Path", "-H", "Content-Type: application/json")
    if ($Token) { $argsList += @("-H", "Authorization: Bearer $Token") }
    $tmp = $null
    if ($null -ne $BodyObj) {
        # Body via temp file: PowerShell mangles inline JSON quotes for native exes.
        $tmp = Join-Path $env:TEMP ("photon_smoke_" + [guid]::NewGuid().ToString("N") + ".json")
        ($BodyObj | ConvertTo-Json -Compress) | Set-Content -NoNewline -LiteralPath $tmp
        $argsList += @("--data-binary", "@$tmp")
    }
    $raw = & curl.exe @argsList
    if ($tmp) { Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue }
    if ($LASTEXITCODE -ne 0) { throw "curl failed: $Method $Path" }
    Write-Host ">>> $Method $Path"
    Write-Host $raw
    return ($raw | ConvertFrom-Json)
}

$Suffix = "{0:HHmmss}" -f (Get-Date)
$u1 = "smoke1_$Suffix"; $u2 = "smoke2_$Suffix"

Write-Host "== /health =="
& curl.exe -s "$Base/health"; Write-Host ""

$a = CurlJson "POST" "/api/v1/auth/register" @{ username=$u1; email="$u1@example.com"; password="password123" } $null
$b = CurlJson "POST" "/api/v1/auth/register" @{ username=$u2; email="$u2@example.com"; password="password123" } $null
$ta = $a.access_token; $tb = $b.access_token
$ida = $a.user.id; $idb = $b.user.id

Write-Host "== /me =="
CurlJson "GET" "/api/v1/me" $null $ta | Out-Null
Write-Host "== create room (FreeForAll) =="
$room = CurlJson "POST" "/api/v1/rooms" @{ mode="FreeForAll" } $ta
$code = $room.code
Write-Host "room_code=$code host=$ida"
Write-Host "== join room =="
CurlJson "POST" "/api/v1/rooms/join" @{ code=$code } $tb | Out-Null
Write-Host "== ready + start =="
CurlJson "POST" "/api/v1/rooms/$code/ready" @{ ready=$true } $tb | Out-Null
CurlJson "POST" "/api/v1/rooms/$code/start" $null $ta | Out-Null
Write-Host "== waiting 4s for countdown (3s) then room should be InProgress =="
Start-Sleep -Seconds 4
$roomNow = CurlJson "GET" "/api/v1/rooms/$code" $null $ta
Write-Host "status=$($roomNow.status)"
Write-Host "== REST shot a->b (validated) =="
CurlJson "POST" "/api/v1/rooms/$code/shots" @{ target_id=$idb; weapon="blaster_basic" } $ta | Out-Null
Write-Host "== REST shot a->b immediately (expected rate_limited) =="
CurlJson "POST" "/api/v1/rooms/$code/shots" @{ target_id=$idb; weapon="blaster_basic" } $ta | Out-Null
Write-Host "== inventory / loadout / stats =="
CurlJson "GET" "/api/v1/me/inventory" $null $ta | Out-Null
CurlJson "PUT" "/api/v1/me/loadout" @{ slot=1; primary_item="blaster_basic"; secondary_item="blaster_sidearm"; color_hex="#ff0055" } $ta | Out-Null
CurlJson "GET" "/api/v1/me/stats" $null $ta | Out-Null
Write-Host "== leaderboard / achievements / challenges / friends =="
CurlJson "GET" "/api/v1/leaderboard?metric=xp&limit=5" $null $null | Out-Null
CurlJson "GET" "/api/v1/achievements" $null $ta | Out-Null
CurlJson "GET" "/api/v1/challenges" $null $ta | Out-Null
CurlJson "POST" "/api/v1/friends" @{ user_id=$idb } $ta | Out-Null
$acc = CurlJson "POST" "/api/v1/friends/$ida/accept" $null $tb
if ($acc.code) { throw "friend accept failed: $($acc | ConvertTo-Json -Compress)" }
if ($acc.status -ne "Accepted") { throw "friend accept expected Accepted, got $($acc.status)" }
Write-Host "friend_accept_status=$($acc.status)"
CurlJson "GET" "/api/v1/friends" $null $tb | Out-Null
CurlJson "GET" "/api/v1/notifications" $null $tb | Out-Null
Write-Host "== login + refresh rotation + guest (idempotent by device) + matchmaking =="
$login = CurlJson "POST" "/api/v1/auth/login" @{ username=$u1; password="password123" } $null
if ($login.code) { throw "login failed" }
$refreshed = CurlJson "POST" "/api/v1/auth/refresh" @{ refresh_token=$login.refresh_token } $null
if ($refreshed.code) { throw "refresh failed" }
Write-Host "refresh_rotated_new_access_present=$([bool]$refreshed.access_token)"
$g1 = CurlJson "POST" "/api/v1/auth/guest" @{ device_id="smoke-device-$Suffix"; display_name="Smoky" } $null
$g2 = CurlJson "POST" "/api/v1/auth/guest" @{ device_id="smoke-device-$Suffix" } $null
Write-Host "guest_same_user=$($g1.user.id -eq $g2.user.id) guest_id=$($g1.user.id)"
if ($g1.user.id -ne $g2.user.id) { throw "guest device login not idempotent" }
$mm = CurlJson "POST" "/api/v1/matchmaking" @{ mode="Teams" } $ta
Write-Host "matchmaking_mode=$($mm.mode) code=$($mm.code) matched=$($mm.matched)"
Write-Host "== openapi (first 200 chars) =="
$spec = & curl.exe -s "$Base/openapi.json"
Write-Host $spec.Substring(0, [Math]::Min(200, $spec.Length))
Write-Host "SMOKE_OK"
