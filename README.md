# IPSC VR — Native C++ Quest 3 Shooting Game

A full IPSC/USPSA competition shooting game for Meta Quest 3.
Built on OpenXR + Meta XR SDK, native C++ (no engine).

---

## Architecture Overview

```
ipsc_vr/
├── app/src/main/cpp/
│   ├── main.cpp                  ← android_main, game loop
│   ├── core/
│   │   ├── Types.h               ← Shared types, math, logging
│   │   ├── XRContext.h/cpp       ← OpenXR: instance, session, swapchains
│   │   └── InputSystem.h/cpp     ← Touch Pro controllers, haptics
│   ├── game/
│   │   ├── GameManager.h/cpp     ← Stage flow, beeper, state machine
│   │   └── IPSCScoring.h/cpp     ← Full IPSC rulebook scoring engine
│   ├── weapons/
│   │   └── WeaponSystem.h/cpp    ← Pistol simulation, recoil, reload
│   ├── stages/
│   │   └── StageDefinition.h/cpp ← 9 IPSC stages (standard/classifier/speed/VC)
│   ├── rendering/
│   │   └── Renderer.h/cpp        ← OpenGL ES 3.0 stereo PBR renderer
│   ├── audio/
│   │   └── AudioSystem.h/cpp     ← Spatial audio via OpenAL
│   ├── ui/
│   │   └── VRHUD.h/cpp           ← World-space VR HUD
│   └── physics/
│       └── PhysicsSystem.h       ← Brass casings, steel popper physics
└── app/src/main/
    ├── AndroidManifest.xml
    └── assets/                   ← Textures, sounds (you supply)
```

---

## Prerequisites

### 1. Meta Developer Account
- Go to https://developer.oculus.com
- Create a free developer account
- Enable developer mode on your Quest 3

### 2. Android Studio
- Download from https://developer.android.com/studio
- Install NDK version **25.2.9519653** via SDK Manager:
  `SDK Manager → SDK Tools → NDK (Side by Side)`

### 3. Meta XR SDK (OpenXR)
```bash
# Download from:
# https://developer.oculus.com/downloads/native-android/
# Extract to a known path, e.g.:
export OCULUS_SDK_ROOT=~/oculus-openxr-mobile-sdk
```

### 4. Third-party headers (header-only)
```bash
mkdir -p third_party
# GLM (math)
git clone https://github.com/g-truc/glm.git third_party/glm
# stb (image loading)
git clone https://github.com/nothings/stb.git third_party/stb
```

---

## Build Instructions

### Option A — Android Studio (recommended)

1. Open Android Studio → **Open Project** → select `ipsc_vr/`
2. In `local.properties`, add:
   ```
   OCULUS_SDK_ROOT=/path/to/oculus-openxr-mobile-sdk
   ```
3. Connect Quest 3 via USB, enable developer mode
4. Click **Run** (▶)

### Option B — Command line
```bash
export OCULUS_SDK_ROOT=~/oculus-openxr-mobile-sdk
export ANDROID_HOME=~/Android/Sdk

cd ipsc_vr
./gradlew assembleDebug

# Install to Quest 3
adb install app/build/outputs/apk/debug/app-debug.apk
```

---

## Sideloading to Quest 3

```bash
# Enable developer mode on headset via companion app, then:
adb devices                          # should list your Quest 3
adb install -r app-debug.apk        # install / reinstall

# Or use Meta Quest Developer Hub (GUI tool):
# https://developer.oculus.com/downloads/unity/
```

---

## Assets Required (not included — you supply)

All loaded from `app/src/main/assets/`:

### Textures (PNG, power-of-2)
| File | Description |
|------|-------------|
| `ipsc_target.png`   | IPSC paper target face with A/C/D zones |
| `noshoot_target.png`| White no-shoot target |
| `concrete_floor.png`| Range floor texture |
| `range_wall.png`    | Backstop / wall texture |
| `muzzle_flash.png`  | Muzzle flash sprite (additive blend) |
| `hit_alpha.png`     | Alpha zone hit decal |
| `hit_charlie.png`   | Charlie zone hit decal |
| `hit_delta.png`     | Delta zone hit decal |
| `hit_miss.png`      | Miss decal |

### Sounds (WAV, 44100Hz, 16-bit)
| File | Description |
|------|-------------|
| `sounds/gunshot_9mm.wav`   | 9mm gunshot (recommend dry fire + suppressor layer) |
| `sounds/dry_fire.wav`      | Click on empty chamber |
| `sounds/brass_eject.wav`   | Brass casing tink |
| `sounds/mag_out.wav`       | Magazine extraction |
| `sounds/mag_in.wav`        | Magazine insertion |
| `sounds/slide_release.wav` | Slide snap forward |
| `sounds/steel_hit.wav`     | Steel plate impact |
| `sounds/steel_fall.wav`    | Popper hitting ground |
| `sounds/paper_hit.wav`     | Paper target hit |
| `sounds/beeper.wav`        | IPSC start beep |
| `sounds/par_time.wav`      | Par time warning beep |
| `sounds/range_hot.wav`     | "Range is hot" voice |
| `sounds/range_cold.wav`    | "Range is cold" voice |

> Free CC0 gunshot sounds: https://freesound.org (search "9mm gunshot")
> IPSC target PDF: https://www.ipsc.org → Targets

---

## Implemented IPSC Stages

| ID | Name | Type | Rounds |
|----|------|------|--------|
| `std_bay1` | Steel & Paper Mix | Standard | ~18 |
| `std_bay2` | The Funnel | Standard + Mover | ~16 |
| `cm9907` | CM99-07 Steel Curtain | Classifier | 6 |
| `cm1301` | CM13-01 Front Sight | Classifier | 6 |
| `cm0502` | CM05-02 Five to Go | Classifier | 10 |
| `speed_basic` | Speed Shoot Basic | Speed Shoot | 12 |
| `speed_advanced` | Speed Shoot Advanced | Speed Shoot | ~16 |
| `vc12` | Virginia Count 12 | Virginia Count | 12 |
| `vc18` | Virginia Count 18 | Virginia Count | 18 |

---

## IPSC Scoring Rules Implemented

Per IPSC Rulebook 2023:
- **Hit factor** = Total points ÷ Final time (Rule 9.3)
- **A-zone** = 5 pts, **C-zone** = 3 pts, **D-zone** = 1 pt
- **Miss** = 10s penalty per required hit not taken (Rule 9.5)
- **No-Shoot** = −10 pts + 10s per hit (Rule 9.1.3)
- **Procedural** = 3s per infraction (Rule 10.2.5)
- **Failure to Neutralize** = 30s per target (Rule 9.7)
- **Virginia Count** = fixed round count, unused = miss

---

## Controller Mapping (Touch Pro)

| Input | Action |
|-------|--------|
| Right trigger | Fire |
| A button | Reload |
| B button | Start stage countdown |
| Left grip + thumbstick down | Reload (gesture) |
| Left menu button | Abort stage |

---

## Extending the Game

### Add a new stage
```cpp
// In StageDefinition.cpp, add to RegisterAll():
m_stages.push_back(MakeMyNewStage());

// Implement:
StageDef StageLibrary::MakeMyNewStage() {
    StageDef s;
    s.id   = "my_stage";
    s.name = "My Custom Stage";
    s.type = StageType::Standard;
    s.targets = {
        PaperTarget(0, {-1.f, 0.9f, 8.f}),
        PaperTarget(1, { 1.f, 0.9f, 8.f}),
        SteelPopper(2, { 0.f, 0.f, 12.f}),
    };
    // ... shootingBoxes, etc.
    return s;
}
```

### Add a new weapon
```cpp
// In WeaponSystem.cpp, add case to MakeStats():
case WeaponType::Pistol_Open:
    s.name             = "My Competition Gun";
    s.magazineCapacity = 21;
    s.hasDotSight      = true;
    s.hasCompensator   = true;
    // ...
```

---

## Known Limitations / TODO

- [ ] 3D pistol model (currently geometric primitives)
- [ ] SDF font rendering for in-world text (VRHUD stub)
- [ ] Holster / draw animation
- [ ] Procedural violation detection (foot faults, unsafe direction)
- [ ] Match scoring across multiple stages
- [ ] Online leaderboard
- [ ] Stage editor
- [ ] Hand tracking input mode (alternative to controllers)
- [ ] Passthrough mixed-reality range overlay

---

## License

MIT License. IPSC® is a registered trademark of the International Practical Shooting Confederation.
This software is not affiliated with or endorsed by IPSC.
