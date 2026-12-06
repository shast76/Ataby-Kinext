<p align="left">
  <img src="docs/images/kinext-logo.png" width="640" alt="Ataby Kinext logo">
</p>

**Kinect Sports-style motion games with an ordinary webcam. No Kinect required.**

**Ataby Kinext** tracks your whole body with a webcam, turns it into a Kinect-style skeleton and lets you play 3D motion games as a mascot. It runs on Windows and Linux today; a native Xbox version is on the roadmap.

> Ataby Kinext is not affiliated with Microsoft. "Kinect" and "Xbox" are trademarks of Microsoft Corporation.

<p align="center">
  <img src="docs/images/home.png" width="49%" alt="Ataby Kinext home screen">
  <img src="docs/images/aeroroad.png" width="49%" alt="Aero Road">
  <img src="docs/images/archery.png" width="49%" alt="Archery">
  <img src="docs/images/bowling.png" width="49%" alt="Bowling">
  <img src="docs/images/tabletennis_2p.png" width="49%" alt="Two-player Table Tennis">
  <img src="docs/images/games.png" width="49%" alt="Games tab">
</p>

<sub>Screenshots are taken from the program itself with simulated player data; they contain no real camera footage.</sub>

## Download

Get **Ataby-Kinext-1.5.2-Setup.exe** from the [Releases](https://github.com/shast76/Ataby-Kinext/releases) page and run it. The installer includes everything you need, and updating keeps your settings and high scores.

Place the camera on top of the TV or at chest height and stand 2–3 m back (or turn on **Seated mode**). Raise your hand to get the cursor.

**Debian / Ubuntu (beta):** download `kinext_1.5.2_amd64.deb` from the same page and run `sudo apt install ./kinext_1.5.2_amd64.deb`.

## What's new

### 1.5.2
- **6 languages** and steadier body tracking that no longer loses you up close or seated.
- Table Tennis gets a real serve: toss the ball with your free hand, then hit it.
- Two-player Bowling takes turns with one camera. Aero Road gets gradual gas, crashes and finer steering.
- Runs on older graphics cards (OpenGL 2.1). Voice commands were removed.

### 1.5.0 — First Stable Release
- **Aero Road**, a new driving game: steer an imaginary wheel, race three opponents and finish every level with parallel parking. Drive in Aero City, Beach, Woods or Desert.
- **Seated mode** for playing from a chair.
- **Games tab with pages**, browsed with round arrow buttons, Page Up / Page Down, the mouse wheel or LB / RB.
- **Kinext Camera** for Android is *coming soon*: body tracking on your phone, paired with a 6-digit code.

## Games

| | |
|---|---|
| 🚗 **Aero Road** | Hold your hands like a steering wheel and turn them to steer. Lower them to brake, raise both for a boost. After the finish line, parallel park: raise your right hand alone to switch between Drive and Reverse. |
| 🏹 **Archery** | Hold your bow arm out, pull the other hand back to your chest and open it to shoot. Watch the wind and hit the balloons for bonus points. |
| 🎳 **Bowling** | 1 or 2 players. Pick up the ball, step to aim and swing your arm to bowl. Real 10-pin scoring. |
| 🏓 **Table Tennis** | 1 or 2 players. Your paddle follows your hand; swing harder for faster shots, hit down for a smash. |
| 🎈 **Balloon Pop** | Pop as many balloons as you can in 60 seconds. |
| 🧱 **Dodge** | Lean left and right to dodge the blocks. You have 3 lives. |

## Features

- **Xbox One style dashboard** with Metro tiles and a selectable accent color
- **Hand control:** hold the hand cursor over a tile until the ring fills. Mouse and controller work too.
- **Mascots:** you appear as a mascot, never as the camera image. You can also [draw your own character](docs/CHARACTERS.md).
- **Seated mode**, **two-player mode**, **calibration**
- **6 languages:** English, Turkish, German, French, Spanish and Russian

## System requirements

| | Minimum | Recommended |
|---|---|---|
| **OS** | Windows 10 64-bit · Debian 12 / Ubuntu 24.04 | Windows 11 64-bit |
| **CPU** | Intel Core i3 6th gen / AMD Ryzen 3 | Intel Core i5 8th gen / AMD Ryzen 5 |
| **Memory** | 4 GB RAM | 8 GB RAM |
| **Graphics** | DirectX 12 integrated (Intel HD 520) | GTX 1050 / RX 560 / Iris Xe |
| **Camera** | 720p webcam, 30 fps | 1080p webcam, good lighting |

## Building from source

See [docs/BUILDING.md](docs/BUILDING.md).

## Roadmap

- ✅ 1.5 Stable: six games, RTMPose tracking, seated mode
- Kinext Camera for Android (in development)
- More games: boxing, athletics
- Real Kinect support
- Native Xbox version

## Credits

- 3D characters and animations: [KayKit Adventurers & Character Animations](https://kaylousberg.itch.io/) by Kay Lousberg (CC0)
- Bowling hall furniture: [Furniture Kit](https://kenney.nl/assets/furniture-kit) by Kenney (CC0)
- Cars, city buildings and race track props in Aero Road: [Car Kit](https://kenney.nl/assets/car-kit), [City Kit (Industrial)](https://kenney.nl/assets/city-kit-industrial) and [Racing Kit](https://kenney.nl/assets/racing-kit) by Kenney (CC0)
- Trees, flowers and plants in Archery, Aero Road, Balloon Pop and Dodge: [Stylized Nature MegaKit](https://quaternius.com/) by Quaternius (CC0)
- Bowling ball and pins: [Bowling Ball and Pins](https://deplorablemountaineer.itch.io/bowling-ball-and-pins) by DeplorableMountaineer (CC0)
- Table tennis table, paddle and ball: [Game Ready Table Tennis Asset Pack](https://oxygen3d.itch.io/game-ready-table-tennis-asset-pack) by oxygen3d
- Crowd: [Frutiger Aero Avatar](https://sketchfab.com/3d-models/frutiger-aero-avatar-8fb3dc4524094fb5b49afc4bc0eb8f70) by NeoStraatos, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Simplified, recolored and animated for Kinext.
- Aero City billboard lettering: [Poppins](https://fonts.google.com/specimen/Poppins) by Indian Type Foundry ([SIL Open Font License 1.1](https://openfontlicense.org))
- Pose models: [RTMPose](https://github.com/open-mmlab/mmpose/tree/main/projects/rtmpose) by OpenMMLab (Apache 2.0) and [MoveNet](https://www.kaggle.com/models/google/movenet) by Google (Apache 2.0)

See `assets/models3d/CREDITS.txt` and `installer/THIRD_PARTY_NOTICES.txt` for details.

---

> [!NOTE]
> **Credits:** Idea, product & interaction design and branding by **Yiğit Bilge Atalar (ataby)**. The code was developed with AI tools (Claude).
>
> **Not:** Fikir, ürün ve etkileşim tasarımı ve marka **Yiğit Bilge Atalar (ataby)**'ya aittir. Kod, yapay zekâ araçlarıyla (Claude) geliştirilmiştir.
>
> 🌐 [ataby.info](https://ataby.info) · [GitHub](https://github.com/shast76)
