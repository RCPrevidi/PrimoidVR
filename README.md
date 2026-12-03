# Primoid VR 1.0

**By Nishirasu. Built on [PrimedGun 2.0](https://github.com/iChris4/MetroidPrimePortVR) by Nobbie and iChris4.**

Primoid VR is a fork of PrimedGun 2.0.0-beta.8, the native PC VR port of Metroid Prime (GameCube), built from the
[PrimeDecomp](https://github.com/PrimeDecomp/prime) decompilation. PrimedGun gives the game room-scale OpenXR VR with a
tracked arm cannon. Primoid VR adds a first-person body, a left hand that grabs, climbs and throws, melee and movement
skills, a 3D helmet with its own HUD, and a set of rendering fixes for the Remastered models in VR.

> This independent fan project is not affiliated with or endorsed by Nintendo, Retro Studios, PrimeDecomp or the
> PrimedGun authors. Please report Primoid VR problems here, not to those projects.

**No game content is included.** You need your own copy of the game: the port reads it from your own disc image.
The Remastered models and the first-person body are imported on your PC from your own Metroid Prime Remastered and
Metroid Dread files. Nothing from those games is in this repository or in any release built from it.

**Recommended: the full package.** Both imports are optional, but Primoid VR was built and tested around them: the
body is Metroid Dread's Samus, and most of the VR rendering fixes are for the Remastered models. Import both for the
ultimate Samus experience. (The standalone Quest test build is meant for the Metroid Dread body only.)

The original PrimedGun README is kept as [README.PrimedGun.md](README.PrimedGun.md) (building, saves, disc images,
randomizer, credits).

## Playing it (Windows, PC VR)

1. Download the release zip, extract the whole folder, and start **`Primoid VR.cmd`** (it opens the launcher,
   `PrimedGun.exe`, with the settings folder next to it).
2. **Setup** tab: pick your Metroid Prime disc image (USA 1.00 / 1.01 / 1.02; PAL experimental). For the full
   package (recommended), also pick your Metroid Prime Remastered and Metroid Dread files and your own `prod.keys`,
   then press the import buttons. The imports are written to `user\mods` and stay on your PC.
3. Start your OpenXR runtime (developed on Meta Quest 3 through Virtual Desktop; SteamVR works too), then **Play**.
4. The **Tutorials** tab shows every move with its controls. **Layout** lists the bindings, **Nish's VR settings**
   lists every tuning key.

Tested on a Ryzen 7 5800X3D + RTX 3090 with a Quest 3 over Virtual Desktop.

**Standalone Meta Quest (test build):** the APK and its install kit are in the pre-release
[v1.0.1-quest-test](https://github.com/RCPrevidi/PrimoidVR/releases/tag/v1.0.1-quest-test). It has not run on a
headset yet; the Metroid Dread body is made once on a PC (see `README-Quest.txt` in the kit).

## Skills you unlock

The new skills are locked at the start, like the rest of Samus's kit: each one opens when you pick up a Chozo item.
The Metroid DNA (the drain and the Metroid transformation) is yours from the start.

| Pick up | It opens |
|---|---|
| Morph Ball Boost | **Dash** and orbit dash, and the homing dash of the kick |
| Grapple Beam | **Left-hand grapple**: catch an enemy and drag it to you |
| Morph Ball Bomb | The **bomb blast on a stomp** |
| Wave Beam | The **charged Wave Beam blast on a kick** |
| Space Jump Boots | The **wall kick chain**: grab a wall, kick off it, double jump forward, grab again, up a wall without end |
| Charge Beam | The **melee mace**: swing a full charge through enemies |
| From the start | **Metroid DNA**: drain enemies with the left hand, fill the DNA bar, turn into Metroid Samus |

`skill_locks=0` in `user\vr_hand_tune.txt` opens every skill at once (for testing or a new-game-plus feel). Without
the item, the move itself stays where it makes sense: a stomp still stomps (no bomb), a kick still kicks (no Wave
blast), the dash chord is a normal jump.

## What Primoid VR adds

### Body and hands
- **First-person body (VRIK).** Samus's full body from your imported Metroid Dread model, driven by the headset and
  both controllers: arms, a run cycle on the legs, kick and stomp animations. It uses PrimedGun's Dread import (one
  body per suit, see [docs/DREAD_SAMUS.md](docs/DREAD_SAMUS.md)).
- **Animated left hand.** Fist, open hand and grabs. The fingers wrap the cannon and stop on its surface when you hold
  it with both hands.
- **Grab, climb, hang, throw.** Squeeze the left grip on scenery to hang and climb, on an enemy to hold it, then throw
  it with a swing.

### Cannon and shooting
- **Two hands on the cannon.** A bigger charged shot, and autofire 1.3 times faster on every beam.
- **The Shoot trigger reads how far you pull it.** A light pull fires one shot, a deeper pull ramps from slow to full
  autofire, a full pull charges the Charge Beam (let go to fire).
- **Missiles** on a chord, and cowl flaps that open on the cannon while it fires.
- **Charge-ball mace** (Charge Beam): a full charge becomes a mace; swing it through enemies and boxes.
- **Ground smash:** point the cannon down in the air and slam it into the ground.

### Left hand and movement
- **Lasso / grapple drag** (Grapple Beam): catch an enemy at range and reel it in; keep squeezing and it goes straight
  into a grab and a drain.
- **The drain:** a grabbed enemy loses health, Samus gains energy, and the Metroid DNA bar fills.
- **Shields:** grab held away from the cannon raises an energy panel; a grab at the floor while standing raises a
  bubble round Samus.
- **Kick** (right stick up by default): a forward kick that follows your head's pitch; a Wave Beam blast where the
  foot lands (Wave Beam); with an enemy locked and out of reach, a homing dash into the kick (Morph Ball Boost).
- **Stomp:** a Morph Ball bomb under the foot (Morph Ball Bomb); bigger the further you fell.
- **Dash and orbit dash** (Morph Ball Boost): a quick dash the way you move; locked on and dashing sideways swings you
  half a circle round the target.
- **Wall kick** (Space Jump Boots): hang on a wall, kick it, and launch away at 45 degrees; the double jump stays open
  for the flight, so you can chain wall, kick, jump, wall again.

### The Metroid form
- Drain enemies to fill the **Metroid DNA** bar (shown on the helmet's energy bar), then toggle the form with a short
  left stick click. The HUD turns blood red, the Power Beam becomes the Phazon Beam, and the body wears a Phazon aura.
- **Plasma swords** in the form: with the Plasma Beam, a light pull gives a small blade, a deep pull the big magenta
  3D blade with charged shots behind it. The big blade reaches to the nearest wall or shut door and flings what it
  touches.
- **Ragdolls:** an enemy killed by a fling (sword, mace, homing kick) goes limp and tumbles; living ones keep the
  game's own knockback.

### Helmet and visors
- **3D helmet** around your view, with its own HUD: energy, missiles, a radar, and a **threat bar** with one pip per
  living enemy in the room (or the heat / lava danger, whichever is higher).
- Edge glow and hit pulses, **visor cracks** that grow as your health drops, thermal heat look on the cannon, lock-on
  rings.

### Smaller things
- **Laser pointer and flashlight:** hold Lock with nothing locked for a laser along the shot's aim and a spotlight at
  the cannon's tip; on a lock the laser hides and the tracking ring takes over.
- **Punch:** swing the left hand or the cannon into an enemy fast and it is shoved; a hard swing hits like a shot.
  Walking into an enemy does not count.
- **Stagger:** a beam hit freezes a small or medium enemy for a split second, so you can grab it.
- **Wall ricochet:** some energy shots, yours and the enemies', bounce once off the first wall they hit.
- **Cannon glow:** the body cannon's glow strips take the equipped beam's colour and brighten as you fire.
- **Collisions:** the drawn cannon and left hand stop at walls, enemies, each other and the legs; fingers close
  only until they touch.

### Launcher
- **Tutorials** tab (27 pages: every move, its controls, its unlock item), **Nish's VR settings** tab (every tuning
  key of the game, written safely to `user\vr_hand_tune.txt`, which the game re-reads twice a second), a Layout tab
  that shows the bindings in use, background music and art, Remastered and Dread imports on the Setup tab.

### Fixes over PrimedGun 2.0.0-beta.8 (PC)
- Remastered models invisible with multiview on, and the Remastered cannon stuck to the neck (the PBR uniform size
  was 128 bytes short; it now counts all four HDR light rows).
- Remastered effects drawn in both eyes; Remastered water drew nothing in the headset (retail water is used when
  there is no HDR scene).
- Black Remastered rooms (vertex de-indexing off for room geometry kept on the GPU) and black canopies (merged room
  copies keep their lightmap lookups); room lighting no longer flips at doors.
- Per-eye cameras for custom draws, and the PBR view vector from each eye (specular, fresnel, reflections).
- Actor shadow decals and ice / silhouette shells projected per eye instead of through the mono camera.
- Room models load asynchronously (no hitch at each new room); particle pipelines no longer stall the frame;
  load freezes and the quit crash (room-model reads in flight at teardown) fixed.

## Tuning

Every move has an on / off key and its numbers in `user\vr_hand_tune.txt` (`key=value`, live: save the file and the
game picks it up). The launcher's **Nish's VR settings** tab edits the same file. The game also keeps its own
built-in values, so a key missing from the file still works.

The game log is `user\primoid_vr.log` (`[vr]` lines name each move as it happens, for example
`[vr] skill: dash locked (Boost Ball)`).

## Building (Windows)

As PrimedGun (see [README.PrimedGun.md](README.PrimedGun.md#building)): an MSVC developer shell, CMake 3.25+, Ninja,
clang-cl, Qt 6.5+ for the launcher.

```bat
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo ^
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl ^
  -DMP_ENABLE_OPENXR=ON -DMP_BUILD_LAUNCHER=ON ^
  -DCMAKE_PREFIX_PATH=C:/path/to/Qt/6.8.3/msvc2022_64
cmake --build build-win --parallel
```

The release renames `metroid_prime_port.exe` to `primoid_vr.exe`; the game names its log and crash dump after the
exe it runs as, and the launcher starts whichever of the two it finds.

Standalone Meta Quest: a test build is on the branch `primoid-vr-quest` (app id `org.primoidvr.quest`, installs
beside PrimedGun; not yet tested on a headset), with the APK and the install kit in the pre-release
[v1.0.1-quest-test](https://github.com/RCPrevidi/PrimoidVR/releases/tag/v1.0.1-quest-test). On the Quest, only the Metroid Dread body import is recommended; the
Remastered imports are left out there. It builds as PrimedGun's Quest version does (`quest\Build-Quest.ps1`,
see [README.PrimedGun.md](README.PrimedGun.md)). The body has to be imported on a PC with ASTC textures
(`MP_REMASTERED_TEXTURE_FORMAT=astc`) and copied to the app's `mods` folder; the helmet, sword, laser and cannon_fx
art folders go in the app's user folder (`Android/data/org.primoidvr.quest/files`).

## Licence

The decompilation is CC0 (`LICENSE`). PrimedGun's and Primoid VR's own files are GPL-3.0-or-later, as marked in each
file. Release folders carry the third-party notices in `licenses\`.

## Credits

- **Primoid VR:** Nishirasu.
- **PrimedGun 2.0:** Nobbie and iChris4, and everyone credited in [README.PrimedGun.md](README.PrimedGun.md#credits).
- **Native port and rendering:** Odran's MetroidPrimePort, Aurora, PrimeDecomp.
- Launcher music: "The Swordman Cage" by Nishirasu.
