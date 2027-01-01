# GAMEPLAY SPECIFICATION — Project Photon

Original design for an AR phone-as-blaster laser-tag party game. Numbers below are the
**implemented tuning values** in C++ (`PhotonGameMode`, `PhotonDrone`, `PhotonBlaster`).

## 1. Core loop
1. Onboarding + safety + guest identity.
2. Choose Solo / FFA / Teams.
3. Solo drops drones into the tracked room; MP enters a code room/lobby.
4. Aim with phone orientation (AR camera), tap FIRE / click.
5. Shots are ray traces from the camera center; hits apply damage to drones (Solo) or are
   submitted to the server for player hits (MP).
6. Survive waves / outscore opponents; results, rewards, progression.

## 2. Shooting model
- Fire rate limit: **0.12 s** between shots client-side (server enforces **250 ms** per shot event).
- Energy: **100 max**, **−2 per shot**, regen **+14/s**; a shot requires ≥2 energy.
- Damage per hit: **34** (tuned so Scout 30 HP = 1 shot, Striker 70+10 shield ≈ 3, Bulwark 160+70 ≈ 7, Warden 450+120 ≈ 17).
- Trace: camera viewpoint → 4000 cm along view forward, `ECC_Visibility`, complex collision off.
- Feedback: pooled-style beam cylinder (0.09 s), muzzle flash + point light (0.06 s), impact sphere (0.22 s), hit-marker text (0.22 s), controller haptics hook (setting persisted; device haptics call is a documented follow-up).
- Reduce-Flashing setting suppresses muzzle flash/light.

## 3. Solo — drone survival
### Drone types
| Type | HP | Shield | Score | XP | Attack damage | Preferred range |
|---|---|---|---|---|---|---|
| Scout | 30 | 0 | 100 | 10 | 5 | 340 cm |
| Striker | 70 | 10 | 200 | 22 | 8 | 300 cm |
| Bulwark | 160 | 70 | 350 | 40 | 10 | 260 cm |
| Warden (boss) | 450 | 120 | 1000 | 150 | 14 | 380 cm |

- Drones hover around an AR-plane anchor (or camera-forward fallback point), strafe/bob,
  face the player, take knockback, flash on hit, explode (scaled sphere + light) on death.
- Enemy attacks are timer-based (Scout ~2–3.2 s; Warden ~1.1–2.3 s) and damage the player.

### Waves
- Wave N drone count = `4 + 2N` (before boss additions).
- Composition: Scouts always; Strikers from wave 2 (45% roll); Bulwarks from wave 3 (18% roll, plus extra at wave ≥4).
- **Boss wave every 5th wave**: 1 Warden + half-count Strikers.
- Difficulty scale = `1 + 0.18*(N-1)` multiplies HP/shield.
- Spawn cadence 0.9 s; wave starts after 0.5 s; on clear: +`250*N` score, shield refill to 50, 3 s breather.
- Player: 100 HP, 50 shield (regen +12/s after 4 s without damage), **3 lives**; 3 downs ends the run.
- "End Solo Run" ends early and still grants earned rewards.

## 4. Free-For-All (2–4 players target; lobby fills to 4 with bots offline)
- Max 4; room code 4 letters (server alphabet excludes ambiguous chars).
- 3-minute match timer; highest score wins.
- Offline practice: 3 named bots (Nova/Echo/Pixel/Rogue/Sable) simulate score/tags and can tag the local player.
- Online: server room state + validated shot events; client score is local feedback only.

## 5. Teams (3v3, max 6)
- Alpha (cyan accent) vs Bravo (orange accent); host/player can switch; auto-balance moves a bot.
- Combined team score decides the winner; tie favors the local player's team in the offline sim.
- Team color drives the blaster accent color.

## 6. Lobby / match flow
`Menu → Create/Join → Lobby (ready/team) → Host Start → Countdown 3..2..1 → Playing (180 s MP) → Results → Play Again/Menu`.

## 7. Progression & economy (implemented)
- XP curve: level L requires `100*L² + 100*L` XP for the next level (cumulative total XP stored).
- Rewards: Solo `XP = tags*12 + score/20 + wave*25 (+100 if wave≥3)`; MP `tags*12 + score/20`; win +150 XP/+120 currency; base currency `60 + tags*8`; Solo `+wave*15`.
- **Deterministic unlocks** (no loot boxes): L2 red-dot + angled grip; L3 long emitter + compact blaster; L4 XL cell + crimson skin; L5 long blaster + arctic skin + bolt charm; L7 gold skin + star charm.
- Daily challenges: play 1 match (+100), tag 10 (+150), reach Solo wave 3 (+200); date-keyed reset; claim once/day.
- Currency is soft ("L-Bucks" style), earned by play. No purchases are implemented in this build; the backend has a shop catalog but no payment flow.

## 8. AR behavior
- Session starts automatically if `UARBlueprintLibrary::IsARSupported()`; config loads the template `D_ARSessionConfig` if present, otherwise a fresh `UARSessionConfig` (constructor defaults: gravity world alignment, horizontal plane detection, camera overlay/tracking, autofocus on).
- Drone anchors use `LineTraceTrackedObjects3D` against ground planes; fallback = camera-forward point.
- Tracking quality is surfaced in the HUD status line (good / limited / poor) — never claims tracking when unavailable.
- Desktop/editor: AR unsupported → touch-drag/RMB mouse look fallback so gameplay and UI are testable without a device.

## 9. What is intentionally NOT in this slice
- Real player-vs-player ray hit detection across devices (requires shared spatial alignment + player actor replication). The server validates shot events and scores; the client currently renders drones and local FX. See KNOWN_LIMITATIONS for the exact MP gap and the planned replication/Cloud Anchors path.
- Nearby/Bluetooth discovery, no-play-zone maps, rewarded ads, IAP, season pass UI, Tag Cards, replay system.
