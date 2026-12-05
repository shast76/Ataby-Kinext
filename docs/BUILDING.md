# Building Ataby Kinext

## Windows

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
3. Run `installer\build_release.bat`. It asks for the version number (e.g. `1.5.0`), builds Kinext and creates `installer\Output\Ataby-Kinext-1.5.0-Setup.exe`.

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
  camera*.*, mjpeg.*  Cameras; phone_skeleton.* receives Kinext Camera skeletons
  voice.*           Voice commands (Windows SAPI, offline)
  dash/             Dashboard and games (raylib)
    dashboard_main.cpp  Scenes: first-run setup, tabs, calibration, phone, games
    r3d.hpp         Small 3D layer: CPU lighting (with caching), shapes, shadows, .km3 models
    character3d.hpp KayKit 3D characters: loading, posing from the skeleton, skinning
    avatar.hpp      2D mascots, avatar3d.hpp: 3D mascots
    characters.hpp  Custom PNG characters (loading, drag and drop, drawing)
    game_*.hpp      Archery, Aero Road, Bowling, Table Tennis, Balloon Pop, Dodge
    ui.hpp, lang.hpp, settings.hpp  Theme, hand cursor, Turkish/English, settings
assets/             Logo, icon, character template, example character,
                    3D characters (characters3d/) and 3D models (models3d/, see CREDITS.txt)
installer/          Inno Setup script and wizard images
tools/              Generator for the character template
```


## How it works

**Kinext Core** (`kinext_core`) takes the webcam image and runs the RTMPose-m pose model on it (ONNX Runtime, with GPU acceleration through DirectML on Windows). MoveNet Lightning finds the player when tracking starts or is lost, then RTMPose follows them frame by frame. The result is converted into a **20-joint skeleton in Kinect v1 format**, which drives gesture detection.

- Joint names and order follow Kinect SDK 1.8 (`HipCenter` … `FootRight`)
- Person-focused cropping makes the model zoom in on the player every frame, giving much better leg and foot tracking
- A One Euro filter removes jitter without adding lag to fast movements
- Camera and pose tracking run on a background thread

**3D:** the games use a small 3D layer on top of [raylib](https://www.raylib.com/). Lighting is computed per vertex on the CPU, so the games look the same on every GPU and no shader support is needed. A webcam cannot measure depth, so the 2D skeleton is placed on a vertical plane in the 3D world, and touch checks are more forgiving in depth.

<p align="center"><img src="images/skeleton.png" width="60%" alt="Kinect-style 20-joint skeleton"></p>

