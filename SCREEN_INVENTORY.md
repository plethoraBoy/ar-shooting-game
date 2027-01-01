# SCREEN INVENTORY — Project Photon

All screens are UMG widgets built in C++ (`PhotonRootWidget`, one root canvas + 14 screen panels).
Every interactive control is bound to a real handler; there are no dead placeholder buttons.

| # | Screen | Purpose | Key elements | Real behavior behind controls |
|---|---|---|---|---|
| 1 | **Splash** | Brand + AR status + safety line | PHOTON wordmark, status text, safety note | Auto-advances after ~1.8s; reports `UARBlueprintLibrary::IsARSupported()` honestly |
| 2 | **Onboarding** | Safety, permissions context, guest name | Safety bullets, name field, PLAY AS GUEST | Saves name + onboarding flag; silent guest login to backend (failsoft) |
| 3 | **Main Menu** | Hub | Profile line (name/level/XP/currency), backend status, Solo/FFA/Teams, Armory/Inventory/Dailies/Leaderboard/Friends/Profile, Claim Daily, Settings | All buttons navigate or call backend; status shows online vs offline |
| 4 | **Lobby** | Room + players + ready/team/start | Room code display, player list (team/ready/score), code entry + JOIN, READY, SWITCH TEAM, HOST START, LEAVE | Create/join via Rust API; ready/team/start calls; 2s room polling; offline bot fill when backend absent |
| 5 | **AR HUD** | Live gameplay | Score/tags, timer or wave, drone count, health/shield/energy bars, center reticle, hit marker, countdown, tracking status, damage vignette, FIRE + pause | FIRE runs validated shot + traces + FX; bars bind to GameMode; pause button |
| 6 | **Pause** | Suspend | Resume, Armory, Settings, End Solo Run, Quit | `SetGamePaused`; armory opens over pause and returns here |
| 7 | **Results** | Outcome + rewards + podium | Victory/defeat, waves/score/tags, top-3 podium (MP), XP/currency gained, level-ups, Play Again, Menu | Rewards computed in GameMode, saved, submitted to backend |
| 8 | **Blaster Armory** | 3D inspection + loadout | Live blaster preview (centered pose), 7 slot cyclers, current loadout text, SAVE, BACK | Cyclers swap modular meshes/colors instantly; save persists + PUT loadout; preview pose toggles |
| 9 | **Inventory** | Owned items | Owned blasters/parts with equipped marker | Reads save game; explains unlocks |
| 10 | **Daily Challenges** | 3 fixed challenges | Progress + claim buttons + reward disclosure | Claims grant fixed currency once/day; counters reset by date |
| 11 | **Leaderboard** | Rankings | Entries list, Refresh, Back | GET /leaderboards; offline fallback shows local record |
| 12 | **Friends** | Social | Friends list, username/code add box, ADD, Back | GET /friends + POST /friends/request; offline message |
| 13 | **Settings** | Safety + data | Haptics toggle, Reduce Flashing toggle, Reset Save (2-tap confirm), Back | Toggles persist and affect FX; reset wipes save and returns to onboarding |
| 14 | **Profile** | Stats | Name, level/XP, currency, matches/wins/tags/best wave/score, equipped blaster | Read-only from save |

## Navigation map
```
Splash -> Onboarding (first run) -> Menu
Menu -> Solo -> HUD -> (Pause) -> Results -> Play Again / Menu
Menu -> FFA/Teams -> Lobby -> HUD -> Results -> Play Again(new lobby) / Menu
Menu -> Armory / Inventory / Dailies / Leaderboard / Friends / Settings / Profile -> Back
HUD -> Pause -> Resume / Armory / Settings / End Solo / Quit
```

## Responsive / safe-area notes
- Layout uses normalized anchors (0..1) with fractional offsets so it scales across phone aspect ratios; primary touch targets are ≥ ~44 dp equivalent at 1080p height.
- **Not yet done:** explicit `UWidget` safe-zone padding for curved/notched devices (recorded in KNOWN_LIMITATIONS); anchor margins keep controls away from extreme edges.
- Touch FIRE button is bottom-right; vitals bottom-left; pause top-right; center reticle.
