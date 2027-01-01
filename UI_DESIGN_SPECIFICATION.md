# UI DESIGN SPECIFICATION — Project Photon

Original visual system. The reference game's *category* (neon AR laser tag) informs the
direction; all layout, copy, and styling here are original and implemented in C++ UMG.

## 1. Design pillars
1. **Readable over the camera** — high-contrast text with dark scrims; the AR camera is the background during play.
2. **Thumb-first** — FIRE bottom-right, vitals bottom-left, pause top-right; center reticle.
3. **Honest state** — connection, AR tracking, and offline mode are always visible in plain language.
4. **Safe by default** — safety text in onboarding/splash; flashing reduction toggle; no fake rewards.

## 2. Color tokens (as implemented in `PhotonRootWidget.cpp`)
| Token | RGBA (0..1) | Use |
|---|---|---|
| Background `C_BG` | 0.03, 0.05, 0.10, 0.97 | Full-screen menu scrim (near-black navy) |
| Accent cyan `C_Accent` | 0.00, 0.80, 1.00, 1 | Primary brand, Alpha team, reticle |
| Accent orange `C_Accent2` | 1.00, 0.45, 0.15, 1 | FIRE, Bravo team, energy |
| Good green `C_Good` | 0.20, 0.90, 0.40, 1 | Health, READY, success |
| Bad red `C_Bad` | 1.00, 0.25, 0.30, 1 | Damage, destructive |
| Text `C_Text` | 0.95, 0.97, 1.00, 1 | Primary labels |
| Dim `C_Dim` | 0.62, 0.68, 0.78, 1 | Secondary/help text |
| Button primary | 0.00, 0.38, 0.55, 1 | Main actions |
| Button secondary | 0.12, 0.16, 0.24, 1 | Secondary actions |
| Button team/warm | 0.55, 0.22, 0.05, 1 | FIRE / Teams / destructive-adjacent |

Team accents: Alpha = cyan, Bravo = orange; the same color drives the blaster `AccentEmissive` tint.

## 3. Typography
- Engine default font (Roboto fallback in UE) at explicit sizes:
  - Display/wordmark 72 (splash), screen titles 32–40, section/body 18–22, HUD numbers 22–26, captions 14–16.
- Center justification for titles/numbers; left for lists/body; auto-wrap on body text.
- **Not yet done:** bundling a custom display font (recorded as polish item).

## 4. Layout grid
- All panels are full-screen Canvas Panels; every widget uses normalized anchors + offsets.
- Menu primary actions: x 0.14–0.86, vertical rhythm 0.065–0.085.
- Two-column secondary grid: left x 0.06–0.49, right x 0.51–0.94.
- HUD zones: top bar y 0.02–0.13; center reticle y 0.42–0.52; bottom vitals y 0.74–0.96 left x 0.03–0.38; FIRE x 0.74–0.97, y 0.78–0.94.

## 5. Components
- **Buttons:** UButton + centered TextBlock child; background color set via `SetBackgroundColor`; min heights ~6–10% of screen.
- **Bars:** UProgressBar for health/shield/energy with semantic fill colors.
- **Lists:** multiline TextBlocks built from data (lobby, results podium, inventory, challenges, leaderboard, friends).
- **Inputs:** UEditableTextBox for display name, room code, friend code.
- **Feedback:** hit-marker "X", center "+" reticle, countdown numeral, damage vignette Border whose alpha is animated from GameMode timers.

## 6. Screen-by-screen layout notes
- **Splash:** centered wordmark upper-third, status mid, safety card bottom.
- **Onboarding:** scroll-free single column: title, safety/instructions block (y .15–.52), name field, guest CTA, offline note.
- **Menu:** compact profile header (two lines), three full-width mode CTAs, 2×3 secondary grid, daily reward, settings, footer hint.
- **Lobby:** title, live player card text block, status, code row (input + JOIN), READY/TEAM row, START, LEAVE.
- **HUD:** see grid above; tracking line bottom-center; aim hint above FIRE zone.
- **Armory:** left 60% text/preview area (3D blaster centered by moving the pawn's blaster to a preview pose), right 36% seven cycler buttons, bottom save/back.
- **Results:** scroll-free summary block y .14–.62, two CTAs.

## 7. Motion / feedback
- Blaster recoil kick + spring recovery; beam stretch; muzzle flash scale/light decay; impact expansion; drone hit scale pulse + explosion; damage vignette fade; countdown.
- All motion is code-driven and frame-rate independent (interp/delta time).
- Reduced-flashing mode removes the brightest flashes.

## 8. Accessibility (current state)
- High contrast dark scrim + bright text; large touch targets; reduced-flash toggle; no audio-dependent information (all cues visual/text).
- **Gaps:** no screen-reader labels (UMG accessibility labels not yet set), no font scaling option, no explicit safe-zone widget, haptics not yet calling device APIs. Tracked in KNOWN_LIMITATIONS.
