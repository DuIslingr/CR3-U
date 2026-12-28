# Developing CR3-U

How to build CR3-U, test it, and find your way around the project. For playing it, see the [README](../README.md).

## Building from source

```sh
cd engine
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build
build/cr3view
```

Needs a C++17 compiler, CMake 3.21+, Ninja, and git and a network connection for the first configure. SDL3 is always
built from source, at the development commit `engine/CMakeLists.txt` pins (SDL 3.5.0, for its controller fixes);
FreeType, zlib and libarchive (with xz) are used from the system or downloaded and built. Vulkan needs the Vulkan loader
and `glslc`; without them the build is OpenGL only.

Put your copy of the game in `engine/build/` (or the folder you start it from), as the README's
[Your copy](../README.md#your-copy) describes.

| Platform | How | Renderers and upscalers |
|---|---|---|
| Linux | as above | Vulkan, OpenGL 3.3; FSR 3.1, FSR 4, DLSS (with the SDK) |
| Windows 10+ x64 | MSVC and Ninja from a Developer prompt, with the [Vulkan SDK](https://vulkan.lunarg.com/); or from Linux with [llvm-mingw](https://github.com/mstorsjo/llvm-mingw): `-DCMAKE_TOOLCHAIN_FILE=cmake/llvm-mingw-x86_64.cmake` | Vulkan, OpenGL 3.3; FSR 3.1, FSR 4, DLSS (MSVC, with the SDK) |
| macOS 11+ | Xcode command-line tools, Ninja and the [Vulkan SDK](https://vulkan.lunarg.com/) (MoltenVK is copied into the `.app`); `"-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"` for a universal build | Vulkan (MoltenVK), OpenGL 3.3; FSR 3.1, MetalFX (macOS 13+) |
| Android 7+ (arm64, x86-64) | JDK 17, Gradle 8.11+, the Android SDK (platform 36, `cmake;3.22.1`) and an NDK (`-PndkVersion=<its full version>`, quoted in PowerShell, or `ndkVersion=` in `android/gradle.properties`). SDL at the commit `engine/CMakeLists.txt` fetches in `android/SDL` (`git init android/SDL && cd android/SDL && git fetch --depth 1 https://github.com/libsdl-org/SDL.git 59ccf612c1ee00e3845947503ead7da3f46f6615 && git checkout FETCH_HEAD`), then `gradle assembleRelease` in `android/`. The APK is `app/build/outputs/apk/release/app-release.apk`, signed with the debug key unless `ANDROID_KEYSTORE_*` is set | OpenGL ES 3.0 |
| iOS 15+ (iPhone, iPad; arm64) | macOS with Xcode and the [Vulkan SDK](https://vulkan.lunarg.com/) (for `glslc`), plus a [MoltenVK release](https://github.com/KhronosGroup/MoltenVK/releases)'s `MoltenVK-ios.tar`: `cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 -DCR_MOLTENVK=<its MoltenVK folder>`, then build `cr3view` (unsigned: `CODE_SIGNING_ALLOWED=NO`). CI's `.ipa` is unsigned - sideload it with AltStore, Sideloadly or the like | Vulkan (MoltenVK, linked in), OpenGL ES 3.0; FSR 3.1, MetalFX (iOS 16+) |

- `-DCR3_GLES=ON` builds the desktop version on OpenGL ES 3.0, as Android runs it.
- **DLSS:** add `-DCR_DLSS_SDK=<NVIDIA's DLSS SDK checkout>` (or put it in `engine/third_party/dlss/`); the build copies
  its runtime next to the game. NGX is proprietary, so a DLSS build is for your own use only (see
  [THIRD_PARTY.md](../THIRD_PARTY.md)).
- Every push to `main` or `platforms`, and every pull request, is built for all five platforms by
  `.github/workflows/build.yml` (macOS with Khronos's MoltenVK release bundled, iOS with it linked in; plus two DLSS
  builds, checked but not published); a `v*` tag publishes a release. The Linux release is a `.tar.gz` (the main,
  portable download) with an AppImage beside it; Windows a ZIP; macOS a universal `.app` in a zip; Android an APK; iOS
  an unsigned `.ipa`. [`packaging/release-notes.md`](../packaging/release-notes.md) is the current release's notes.

Build options, `cr3view`'s debug modes and `cr3tool`'s checks: [ENGINE.md](ENGINE.md).

## Testing

- `ctest --test-dir build` (in `engine/`) runs the tests. Most need none of the game's files; the two that drive the
  Vita controls headless (`viewer-pad-vita`, Unix only, and `viewer-vista-pause`) run only with `CR3_VITA_DATA` or
  `CR3_DATA` set to any CR3 copy, and `battle-target-side` adds a round over the real tables with `CR3_DATA`.
- `cr3view --help` ends with the developer flags by name (`--area`, `--event`, `--field`, `--battle`, `--model`,
  `--capture`, `--time`, `--run`, `--input`, `--export-textures`, `--export-models`, `--selftest-*` and others);
  [ENGINE.md](ENGINE.md) and [GAME_FILES.md](GAME_FILES.md) describe them. None is needed to play.
- `cr3tool addons` checks add-on models and manifests; `cr3tool gltfcheck` an HD model's glTF round trip.

## Environment variables

For tests and unusual setups (the command-line flags cover the rest):

| Variable | What it does |
|---|---|
| `CR3_DATA` | a copy somewhere else (as `--data`) |
| `CR3_VITA_DATA` | a Vita copy for the headless controller tests |
| `CR3_FSR4_DIR` | AMD's FSR 4 files somewhere other than `fsr4/` |
| `CR3_FONT` | a font file, ahead of `font/` and the system's (as `--font`) |
| `CR3_HD_TEXTURES`, `CR3_HD_MODELS`, `CR3_ADDONS`, `CR3_MOVIES` | HD textures, HD models, add-ons or movies from another folder |
| `CR_UI_LANG` | the menu language for a run (`ja`, `fr`, `de`, `es`, `zh-Hans`, `zh-Hant`, `ko`, `ru`) |
| `RECOMPLAUNCHER_DATA` | set by RecompLauncher: its data folder holds everything the port writes |
| `ANDROID_KEYSTORE_*` | the Android release's signing key (else the debug key) |

## The project

| Document | What's in it |
|---|---|
| [FEATURES.md](FEATURES.md) | what the port adds to the original |
| [STATUS.md](STATUS.md) | what the port plays today, system by system |
| [GAME_FILES.md](GAME_FILES.md) | where the port looks for your copy, every layout, the tools' `<your copy>`, movies, card artwork |
| [CONTROLS.md](CONTROLS.md) | touch, keyboard and the Vita's buttons, screen by screen, with the original's code references |
| [HD_ASSETS.md](HD_ASSETS.md) | HD textures, HD models, smooth models, FSR 4 and add-ons in full |
| [VITA_SAVES.md](VITA_SAVES.md) | importing Vita and iOS saves |
| [ENGINE.md](ENGINE.md) | building in detail, `cr3view`'s modes, `cr3tool`'s checks, the tools |
| [FORMATS.md](FORMATS.md) | the game's file formats, CR3's differences from CR2 first |
| [`engine/lang/README.md`](../engine/lang/README.md) | the menu languages' catalogs: correcting one, trying a `.po` without building |
| Audits | saves ([BAD_SAVE_HANDLING.md](BAD_SAVE_HANDLING.md), [LOAD_STATE.md](LOAD_STATE.md), [STORAGE_SAFETY.md](STORAGE_SAFETY.md)), input ([INPUT_CANCEL.md](INPUT_CANCEL.md)), timing ([LIFECYCLE_TIMING.md](LIFECYCLE_TIMING.md)), scene audio ([SCENE_AUDIO.md](SCENE_AUDIO.md)), mobile ([MOBILE_FIXES.md](MOBILE_FIXES.md)), graphics recovery ([GRAPHICS_RECOVERY.md](GRAPHICS_RECOVERY.md)), the opening ([OPENING_AUDIT.md](OPENING_AUDIT.md)), new sessions ([NEW_SESSION.md](NEW_SESSION.md)), scene resets ([SCENE_RESET_AUDIT.md](SCENE_RESET_AUDIT.md)), the title and session UI ([SESSION_UI.md](SESSION_UI.md)) |

| Path | Contents |
|---|---|
| `engine/` | the C++17 / SDL3 engine (`cr3core`), `cr3view` and `cr3tool` |
| `tools/` | analysis and extraction tools (`re_setup.sh`, `mvgl.py`, `msg.py`, ...); they work on your own copy |
| `android/`, `packaging/` | the Android project; icons, desktop entry, release notes |
| `recomplauncher.json` | how RecompLauncher sets the game up and starts it |
| `re/`, `extracted/` | not in the repository: local reverse-engineering output and decoded assets - never commit or share |

## Reverse-engineering setup

CR3-U is new code, written by reverse-engineering the Android release, whose 64-bit library (`libcrx.so`, 1.1.3) exports
its functions by name, and checked against the iPhone / iPad 1.2.2 and Vita (PCSG00500) releases and reference
playthroughs. `tools/re_setup.sh <ChaosRings3_FINAL_ENG.app> <unpacked Android base.apk> <Vita PCSG00500 folder>` builds
the groundwork from your own copies into `re/` (git-ignored): a Ghidra project and decompilation for each, the stripped
iPhone / iPad and Vita builds named by matching them to Android's. It needs Ghidra and `llvm-nm` / `llvm-objdump`; the
script's header says what it produces. Never commit or share `re/` or `extracted/`.

## Contributing

Issues and pull requests are welcome, and so are corrections to the menu languages' machine translations
([engine/lang/README.md](../engine/lang/README.md)). Keep game data out of everything you send: no files from the game,
no screenshots of its art beyond what a report needs, nothing generated from your copy.
