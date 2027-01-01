# REFERENCE ANALYSIS — Light Wars AR: Laser Tag Party

Reference product (studied from public store listings and the developer/fan documentation
indexed by search; **the proprietary APK was not downloaded, decompiled, or extracted**):

- Google Play: `com.lasertag.lightwars` — "Light Wars AR: Laser Tag Party", Sunbird Creative Labs LLC, 5M+ downloads, rated Everyone 10+ (store text also notes an 18+ Terms clause).
- App Store: id6508168951 (iOS 18+); companion "Light Wars AR: Paintball" id6850826004.
- Public web references used: Play Store listing text, App Store listing text, lightwarsar.wiki guides, lightwarsar.org, lightwarsar.app, lightwarsarguide.site (all accessed 2027-01-01 via web search).

Everything below is separated into **Confirmed by public sources** vs **Our design interpretation**.
No hidden screen or internal mechanic is claimed as inspected.

## Confirmed by public sources

### Premise / hardware model
- The phone itself is the blaster: no vest, sensor, or external hardware. Camera + motion sensors drive the AR view; the player points the phone like a blaster.
- Play is designed for people **in the same physical space** (face-to-face), even though matches use online private server rooms for synchronization. Store wording "join friends instantly from anywhere" conflicts with the game's own FAQ that squad matches are same-room; we follow the FAQ.
- Safety guidance: play only in a private indoor space or enclosed private yard that is open, well-lit, and clear of obstacles; pivot in place rather than walking while looking at the screen; flashing-lights/seizure warning; optional haptics and "hide bright flashes" safety setting (v8.0.2).

### Modes and player counts
- **Free For All**: up to 4 players; last one standing / highest score wins.
- **Teams**: up to 6 players, 3v3; combined team score.
- **Solo**: one player vs escalating drone waves; named bosses include **Warden, Barrage, Grenadier, Hydra, Twins, Shade** and others (sources list ~11 boss names; exact roster/order not fully verifiable).
- A **Practice** mode is mentioned in guides.

### Match flow / social
- Nearby squad discovery **or** a **4-letter room code**.
- Host configures "Armory Rules"; players ready up; countdown; live scoreboard; after match a **podium (top 3)** and **Tag Cards** showing who tagged you.
- Online private server room per match.

### Progression / economy / customization
- **Armory/Gunsmith**: finishes, charms, beams, Tag Cards; weapon parts (optics, emitters, grips, energy cells) and skins.
- Currency named in guides as **L-Bucks**; **Shaka Pass** (season/battle-pass-style XP); Solo Standings.
- **Supply Drops** are earned by playing (not bought); store sells Founder's Kits and fixed cosmetic packs; optional rewarded ads. Sources explicitly note Supply Drops are gameplay-earned.
- Achievements examples from reviews: 50/100/1000 drone kills, 5/10 kills without dying.

### Technical
- Android requires AR services (ARCore-capable device); iOS 18+.
- App size ~545 MB on iOS.
- Uses location for nearby discovery / no-play-zone features (OpenStreetMap-based no-play zones near schools/hospitals/roads; "TOO FAST" vehicle lock) per guide sites. We treat these as reference features, not requirements for our first shippable slice.

## Our design interpretation (original implementation)

Project Photon is an **original** game inspired by the same category and confirmed feature shape.
Names, code, models, UI, and copy are original; we do not copy Light Wars assets, branding, or text.

Mapping of reference pillars to Photon:

| Reference pillar | Photon implementation |
|---|---|
| Phone-as-blaster AR view | UE Handheld AR / ARCore session, camera background, AR plane trace for drone anchors, camera-attached 3D blaster |
| FFA up to 4 | Room code + lobby, max 4, server-validated shots/scores, offline bot fill for practice |
| Teams 3v3 up to 6 | Alpha/Bravo assignment + balancing, team-colored accents, combined score |
| Solo drones + bosses | Wave director, 3 drone classes + Warden boss every 5 waves, 3 lives, escalating scale |
| 4-letter rooms / nearby | Backend room codes (server-generated 4-char); nearby discovery deferred (requires platform networking) — code join works |
| Tag Cards / podium | Results screen with sorted podium + your stats; tag feed is a documented follow-up |
| Armory parts/skins/charms | 7-slot loadout (blaster, optic, emitter, grip, cell, skin/accent, charm), modular meshes, persisted locally + backend |
| L-Bucks / Shaka Pass / dailies | Soft currency + XP levels with deterministic unlocks + 3 daily challenges; season pass UI/data deferred to backend season table |
| Safety settings | Haptics toggle, Reduce Flashing toggle, safety text in onboarding/splash |

## Explicitly NOT verified / not copied
- Exact weapon stats, exact XP/currency numbers, exact boss attack patterns, exact UI layout, icons, sounds, or story.
- No proprietary assets, APK internals, or copyrighted artwork were used.
- "Nearby" peer discovery and map-based no-play zones are not implemented in this slice (see KNOWN_LIMITATIONS).
