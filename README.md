<p align="left">
  <img src="docs/images/kinext-logo.png" width="640" alt="Ataby Kinext logo">
</p>

**Kinect Sports-style motion games with an ordinary webcam. No Kinect required.**

Kinext tracks your whole body with a webcam (or your phone's camera), turns it into a Kinect-style skeleton and lets you play 3D motion games as a mascot. It runs on PC today; native Xbox and a Raspberry Pi 5 console are on the roadmap.

> Kinext is not affiliated with Microsoft. "Kinect" and "Xbox" are trademarks of Microsoft Corporation.

<p align="center">
  <img src="docs/images/archery.png" width="49%" alt="Archery">
  <img src="docs/images/golf.png" width="49%" alt="Golf">
  <img src="docs/images/bowling.png" width="49%" alt="Bowling">
  <img src="docs/images/tabletennis.png" width="49%" alt="Table Tennis">
  <img src="docs/images/tabletennis_2p.png" width="49%" alt="Two-player Table Tennis">
  <img src="docs/images/players.png" width="49%" alt="Choosing 1 or 2 players and the bot difficulty">
  <img src="docs/images/balloon.png" width="49%" alt="Balloon Pop">
  <img src="docs/images/dodge.png" width="49%" alt="Dodge">
  <img src="docs/images/home.png" width="49%" alt="Kinext Dashboard">
  <img src="docs/images/avatar.png" width="49%" alt="Mascot selection with a custom character">
</p>

<sub>Screenshots are taken from the program itself using simulated player data instead of a camera; they contain no real camera footage.</sub>

## Download

Get **Kinext-1.4.8-Setup.exe** from the [Releases](https://github.com/shast76/Ataby-Kinext/releases) page and run it.
The installer includes everything: the pose models, all libraries and the Visual C++ runtime.
Updating from an earlier version keeps your settings and high scores.

> **1.4.8 is a Demo Release.** It is a preview of the new features; expect rough edges, especially in the new Archery and Golf games and in two-player mode.

### Debian / Ubuntu (beta)

Download **kinext_1.4.8_amd64.deb** from the same Releases page and install it:

```
sudo apt install ./kinext_1.4.8_amd64.deb
```

Then start **Kinext** from the applications menu, or run `kinext` in a terminal. Works on Debian 12/13 and Ubuntu 24.04+ (64-bit, X11 or XWayland). Pose tracking runs on the CPU, and voice commands are Windows-only for now.

### Windows

Place the camera on top of the TV or at chest height and stand 2–3 m back so your whole body is visible. Raise your hand to get the cursor.

## System requirements

| | Minimum | Recommended |
|---|---|---|
| **OS** | Windows 10 64-bit · Debian 12 / Ubuntu 24.04 64-bit | Windows 11 64-bit |
| **CPU** | 2 cores / 4 threads (Intel Core i3 6th gen / AMD Ryzen 3) | 4 cores (Intel Core i5 8th gen / AMD Ryzen 5) |
| **Memory** | 4 GB RAM | 8 GB RAM |
| **Graphics** | DirectX 12 integrated graphics (Intel HD 520 or similar) | NVIDIA GTX 1050 / AMD RX 560 / Intel Iris Xe or better |
| **Camera** | 720p webcam at 30 fps, or a phone over Wi-Fi | 1080p webcam at 30 fps, good room lighting |
| **Space** | 500 MB free disk space · 2 m of room in front of the camera | 2.5–3 m of room in front of the camera |

On Windows, body tracking runs on the GPU through DirectML. Older PCs without DirectX 12 still work, but tracking then runs on the CPU and needs a faster processor. On Linux, tracking always runs on the CPU. In a dim room most webcams drop to 15 fps, so turn the lights on for smoother tracking.

## What's new in 1.4.8 (Demo Release)

- **Archery**, a new game in a sunny Frutiger Aero meadow with a cheering crowd: hold the bow arm out, pull the other hand back to your chest and let go. Three ends of four arrows at 12, 17 and 22 m, with wind and bonus balloons.
- **Golf**, three holes with fairways, bunkers and water: bring your hands together, swing back and swing through. A bigger backswing hits the ball further.
- **Better body tracking with RTMPose:** Kinext now uses the RTMPose-m model, which follows arms and hands much more closely than before. MoveNet is still used to find you in the picture.
- **Controller support** in the menus: move with the D-pad or left stick, select with A, go back with B.
- **Loading screen** with a progress bar while a 3D game prepares its scenery.
- **Smoother Balloon Pop and Dodge:** fewer draw calls for the trees and plants, so they run faster on slower GPUs.

## What's new in 1.4.5 (Demo Release)

- **Spread your arms to join:** a game starts once you hold your arms out to the sides for a moment.
- **Split-screen Table Tennis** for two players, each seen from behind their own character.
- The paddle and the bowling ball now stay in your character's hand.

## What's new in 1.4 (Demo Release)

- **Table Tennis**, a new game in a bright Frutiger Aero arena with a cheering crowd. Hold the paddle in your hand, swing to hit, smash from above.
- **Two-player mode** for Table Tennis and Bowling: two people in front of one camera. Table Tennis is played head to head from a side camera, Bowling is played in turns with a two-row scoreboard.
- **KayKit 3D characters** (CC0) with a character editor: character, headgear, cape and height
- **New Bowling hall** with furniture, a smoother ball and pins, and an easier throw
- **Upper body only** setting: the games ignore your legs when the camera can't see them
- **Faster 3D**: lighting is cached for objects that don't move, so the games run smoother
- **Goalkeeper** and the *Strike a Pose* placeholder were removed

## Games

| | |
|---|---|
| 🏹 **Archery** | Turn sideways to the camera, hold your bow arm out towards the target, pull your other hand back to your chest and open it to shoot. Three ends of four arrows at 12, 17 and 22 m. Watch the wind flag, and hit the floating balloons for bonus points. The camera follows the arrow to the target. |
| ⛳ **Golf** | Bring your hands together in front of you to grip the club, swing back and then through the ball. The higher your backswing, the further the ball flies. Three holes (par 3 and 4) with rough, bunkers and water; fewest strokes wins. |
| 🎳 **Bowling** | 1 or 2 players. Choose your bowling hand, reach out to the side to pick up the ball, step left or right to aim, then swing your arm back and forward to bowl. Swing speed sets the ball speed, and moving your hand sideways adds angle and hook. Features a real 18.3 m lane, colliding pins and real 10-pin scoring (strike and spare bonuses, extra rolls in the last frame) over 5 frames. The camera follows the ball down the lane. |
| 🏓 **Table Tennis** | Your paddle follows the hand you play with. Put it in front of the ball to return it; swing harder for a faster shot, swing sideways to aim for the corners, hit downwards from above for a smash. Step left and right to move along the table. Serve changes every 2 points, first to 7 wins (by 2). In two-player mode, player 1 stands on the left and player 2 on the right. |
| 🎈 **Balloon Pop** | Pop as many balloons as you can in 60 seconds in a sunny park. The camera faces you like a mirror. |
| 🧱 **Dodge** | Lean left and right to dodge blocks rushing at you on a neon night road. You have 3 lives. |

<p align="center">
  <img src="docs/images/bowling_hit.png" width="49%" alt="Bowling: after a strike, the pins crossing the zebra crossing go flying">
  <img src="docs/images/games.png" width="49%" alt="Games tab">
</p>

## Features

- **Xbox One (2013–2015) style dashboard** with Home, Games, Store and Settings tabs, Metro tiles and a selectable accent color
- **Hand control:** raise your hand and hold the translucent hand cursor over a tile until the ring fills. The mouse works too.
- **Calibration:** tell Kinext how far you can comfortably reach so the cursor covers the whole screen
- **Mascots:** in games you appear as **Robo**, **Pofi**, **Astro** or your own character, never as the camera image
- **Phone camera:** use your phone as the camera over Wi-Fi (e.g. the IP Webcam app)
- **Voice commands** (Windows speech recognition, fully offline, audio is never recorded or sent anywhere)
- **Two-player mode:** pick *1 Player* or *2 Players* when you start Table Tennis or Bowling. Two players stand side by side, a bit further back from the camera.
- **Turkish and English** interface
- **Control hand** setting (automatic / left / right), camera selection, full screen and settings reset

### Voice commands

Turn them on in **Settings → Voice**, then say:

`Kinext, play bowling` · `Kinext, play table tennis` · `Kinext, play balloon pop` · `Kinext, play dodge` · `Kinext, home` · `Kinext, games` · `Kinext, store` · `Kinext, settings` · `Kinext, back` · `Kinext, play again` · `Kinext, full screen` · `Kinext, calibrate`

Commands are in English. If a Turkish speech recognizer is installed, Turkish commands such as `Kinext, bowling oyna` work too. If nothing is heard, check *Windows Settings → Privacy → Microphone* and *Time & language → Speech*.

## Create your own character

<img src="docs/images/avatar.png" width="420" align="right" alt="Custom character Kiki in the mascot list">

1. In the mascot screen, select **Your own character**. This opens the template folder.
2. Copy the folder and draw over the 8 PNG parts: `head`, `torso`, `upper_arm`, `lower_arm`, `hand`, `upper_leg`, `lower_leg` and `foot`. Keep the background transparent. The red dashed lines mark the joints, at 10% from the top and 10% from the bottom of each image.
3. Write the name and description in `character.txt`.
4. **Drag and drop the folder onto the Kinext window.** Your character is added to the mascot list and plays in every game.

Notes on the parts:

- Arm and leg images are for the right side; the left side is mirrored automatically. Add `_left` files (for example `upper_arm_left.png`) if you want a different left side.
- Optionally add `head_back.png` and `torso_back.png`, which are used when a 3D game shows you from behind.
- The example character **Kiki** is included. The template's `OKU_BENI.txt` explains everything in Turkish and English.

<br clear="right">

## How it works

**Kinext Core** (`kinext_core`) takes the webcam image and runs the RTMPose-m pose model on it (ONNX Runtime, with GPU acceleration through DirectML on Windows). MoveNet Lightning finds the player when tracking starts or is lost, then RTMPose follows them frame by frame. The result is converted into a **20-joint skeleton in Kinect v1 format**, which drives gesture detection.

- Joint names and order follow Kinect SDK 1.8 (`HipCenter` … `FootRight`)
- Person-focused cropping makes the model zoom in on the player every frame, giving much better leg and foot tracking
- A One Euro filter removes jitter without adding lag to fast movements
- Camera and pose tracking run on a background thread

**3D:** the games use a small 3D layer on top of [raylib](https://www.raylib.com/). Lighting is computed per vertex on the CPU, so the games look the same on every GPU and no shader support is needed. A webcam cannot measure depth, so the 2D skeleton is placed on a vertical plane in the 3D world, and touch checks are more forgiving in depth.

<p align="center"><img src="docs/images/skeleton.png" width="60%" alt="Kinect-style 20-joint skeleton"></p>

## Building from source (Windows)

### Requirements

1. **Visual Studio 2022+** with the "Desktop development with C++" workload. Make sure *C++ CMake tools* and *vcpkg package manager* are selected.
2. **ONNX Runtime (DirectML)**: download the **Microsoft.ML.OnnxRuntime.DirectML** package from nuget.org. A `.nupkg` is just a zip file: rename it to `.zip` and extract it into `third_party/onnxruntime/`.
3. **Model**: download `onnx/model.onnx` from the `Xenova/movenet-singlepose-lightning` repository on Hugging Face and save it as `models/movenet_lightning.onnx`.
   Recommended, for the best tracking: download the **RTMPose-m** ONNX SDK zip (`rtmpose-m_simcc-body7_pt-body7_420e-256x192`) from the [RTMPose page](https://github.com/open-mmlab/mmpose/tree/main/projects/rtmpose) and save its `end2end.onnx` as `models/rtmpose_m.onnx`. It is used automatically if present.
   Optional, for more accurate tracking: `Xenova/movenet-singlepose-thunder` → `models/movenet_thunder.onnx`. It is used automatically if present.
   For **two-player mode**, also download the MoveNet **MultiPose Lightning** ONNX model (its output shape is `[1, 6, 56]`) from Hugging Face and save it as `models/movenet_multipose.onnx`. Without it, Kinext runs in single-player mode only.

You don't need to install OpenCV or raylib yourself. Thanks to `vcpkg.json`, Visual Studio downloads and builds them the first time you open the project, which can take 15–40 minutes.

### Build and run

1. Visual Studio → **Open a local folder** → select this folder
2. Select the **Kinext - Windows x64** configuration and wait for CMake and vcpkg to finish
3. Choose **kinext_dashboard.exe** as the startup item
4. Build with **Ctrl+Shift+B**, run with ▶

### Building on Linux

The Debian package is built automatically by GitHub Actions (`.github/workflows/debian.yml`): it builds OpenCV and raylib as static libraries inside Debian 12, downloads ONNX Runtime and the pose models, and runs `packaging/linux/make_deb.sh`. Run it from the **Actions** tab, or publish a release and the `.deb` is attached to it.

To build by hand, install OpenCV (core, imgproc, imgcodecs, highgui, videoio) and raylib 6.2, extract the `onnxruntime-linux-x64` release into `third_party/onnxruntime`, put the models into `models/`, then:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target kinext_dashboard
cd build && ./kinext_dashboard
```

### Building the installer

1. Install [Inno Setup](https://jrsoftware.org/isdl.php) 6 or 7
2. Build `kinext_dashboard.exe` in Release
3. Run `installer\build_installer.bat`. The result is `installer\Output\Kinext-1.4.8-Setup.exe`.

### Keys

| Key | Action |
|---|---|
| `ESC` | Leave a game / go back |
| `F11` | Full screen |
| `Space` | Bowling: pick up and throw the ball (for testing) |
| `L` / `R` | Bowling: choose left / right hand |
| `Space` / `Enter` | Table Tennis: hit as player 1 / player 2 (for testing) |
| `1` / `2` | Choose 1 or 2 players |

Settings, high scores and your characters are stored in `%APPDATA%\Kinext\`.

## Project structure

```
src/
  skeleton.hpp      Kinect-format skeleton + One Euro filter
  pose.hpp/.cpp     MoveNet pose estimation (ONNX Runtime + DirectML), person-focused crop;
                    MultiPose model for two-player mode
  tracker.*         Runs camera + pose tracking in the background
  camera*.*, mjpeg.*  Cameras and the phone camera (MJPEG over Wi-Fi)
  voice.*           Voice commands (Windows SAPI, offline)
  dash/             Dashboard and games (raylib)
    dashboard_main.cpp  Scenes: first-run setup, tabs, calibration, phone, games
    r3d.hpp         Small 3D layer: CPU lighting (with caching), shapes, shadows, .km3 models
    character3d.hpp KayKit 3D characters: loading, posing from the skeleton, skinning
    avatar.hpp      2D mascots, avatar3d.hpp: 3D mascots
    characters.hpp  Custom PNG characters (loading, drag and drop, drawing)
    game_*.hpp      Archery, Golf, Bowling, Table Tennis, Balloon Pop, Dodge
    ui.hpp, lang.hpp, settings.hpp  Theme, hand cursor, Turkish/English, settings
assets/             Logo, icon, character template, example character,
                    3D characters (characters3d/) and 3D models (models3d/, see CREDITS.txt)
installer/          Inno Setup script and wizard images
tools/              Generator for the character template
```

## Roadmap

1. ✅ Webcam skeleton tracking + gestures
2. ✅ Xbox One style dashboard, store and mascots
3. ✅ Calibration, phone camera, Turkish/English, installer (1.0)
4. ✅ 3D games, new Bowling, custom characters, voice commands (1.1)
5. ✅ Table Tennis, two-player mode, KayKit characters (1.4 Demo)
6. More games (boxing, athletics…) and two-player Balloon Pop and Dodge
7. Real Kinect support (SDK 1.8 / libfreenect)
8. Native Xbox version (GDK, USB webcam + DirectML)
9. Game console version: a standalone Kinext console with a Raspberry Pi 5 + webcam that plugs into your TV

## Credits

- 3D characters and animations: [KayKit Adventurers & Character Animations](https://kaylousberg.itch.io/) by Kay Lousberg (CC0)
- Bowling hall furniture: [Furniture Kit](https://kenney.nl/assets/furniture-kit) by Kenney (CC0)
- Trees, flowers and plants in Archery, Golf, Balloon Pop and Dodge: [Stylized Nature MegaKit](https://quaternius.com/) by Quaternius (CC0)
- Bowling ball and pins: [Bowling Ball and Pins](https://deplorablemountaineer.itch.io/bowling-ball-and-pins) by DeplorableMountaineer (CC0)
- Table tennis table, paddle and ball: [Game Ready Table Tennis Asset Pack](https://oxygen3d.itch.io/game-ready-table-tennis-asset-pack) by oxygen3d
- Crowd: [Frutiger Aero Avatar](https://sketchfab.com/3d-models/frutiger-aero-avatar-8fb3dc4524094fb5b49afc4bc0eb8f70) by NeoStraatos, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Simplified, recolored and animated for Kinext.
- Pose models: [RTMPose](https://github.com/open-mmlab/mmpose/tree/main/projects/rtmpose) by OpenMMLab (Apache 2.0) and [MoveNet](https://www.kaggle.com/models/google/movenet) by Google (Apache 2.0)

See `assets/models3d/CREDITS.txt` and `installer/THIRD_PARTY_NOTICES.txt` for details.

---

> [!NOTE]
> **Credits:** Idea, product & interaction design and branding by **Yiğit Bilge Atalar (ataby)**. The code was developed with AI tools (Claude).
>
> **Not:** Fikir, ürün ve etkileşim tasarımı ve marka **Yiğit Bilge Atalar (ataby)**'ya aittir. Kod, yapay zekâ araçlarıyla (Claude) geliştirilmiştir.
>
> 🌐 [ataby.info](https://ataby.info) · [GitHub](https://github.com/shast76)
