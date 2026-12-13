# CR3-U v0.7.5

RecompLauncher support, a portable install by default, a command-line flag for every setting, and
safer setup. Since [v0.7.4](https://github.com/DuIslingr/CR3-U/releases/tag/v0.7.4); everything in its
notes still applies.

## New

- **RecompLauncher:** CR3-U is listed on [RecompLauncher](https://recomplauncher.com/game/cr3-u).
  Its Easy Setup prepares your copy of the game, and its settings page has the port's settings.
  Started from it, the port keeps your copy, saves, settings and log in the launcher's data folder.
  Every download carries `recomplauncher.json` at its top, as does the AppImage.
- **Portable by default:** saves, `settings.ini` and the log go in `user/` beside the program (Windows'
  ZIP and the Linux `.tar.gz`), so the game's folder holds everything. The AppImage, the macOS app, a
  folder you can't write to, and phones use the per-user folder as before. The first portable start
  copies an earlier install's saves and settings from the per-user folder and leaves the originals
  where they were. `--portable`, `--per-user` and `--user-dir <folder>` choose where they go.
- **Command line:** `--help` (or `-h`) lists the flags. New flags: `--fullscreen`, `--borderless`,
  `--windowed`, `--width` and `--height`, and `--set <key>=<value>` for any `settings.ini` setting.
  A `--set` value lasts for that run only and isn't saved into your settings.
- **`--prepare`** (for launchers) sets up a copy of the game with no window. It exits with 0 when set
  up, 1 when it failed, 2 for bad arguments and 3 when cancelled. A copy set up earlier is kept until
  the new one reads, and is put back if the setup fails or is cut short.

## Fixed

- **A broken or fake `.ipa`, `.apks` or archive** no longer crashes the setup.
- **The setup's cleanup** never follows a symbolic link out of the game's folder. Before, it could
  delete the files the link pointed to.
- **`--prepare` with an iOS folder** finds the `.app` inside it. On Linux and macOS it searched
  without end.
- **The Frame Rate setting's help** now says the game runs at 30 a second, not 20.
- **`--help`** lists every cheat.
- **The README** is shorter and easier to follow. The feature list is in `docs/FEATURES.md`, and the
  build and test notes are in `docs/DEVELOPMENT.md`.

### Thanks

- [Xarishark](https://github.com/Xarishark) for RecompLauncher support
  ([#13](https://github.com/DuIslingr/CR3-U/pull/13)).

## Downloads

| File | Platform |
|---|---|
| `CR3-U-windows-x64.zip` | Windows 10+ x64 |
| `CR3-U-macos-universal.zip` | macOS 11+ (Apple silicon and Intel) |
| `CR3-U-linux-x86_64.tar.gz` | Linux x86-64: portable, the main download |
| `CR3-U-x86_64.AppImage` | Linux x86-64: one file (saves in the per-user folder) |
| `CR3-U-android.apk` | Android 7+ (64-bit) |
| `CR3-U-ios-unsigned.ipa` | iOS 15+ (sideload; not signed) |

## Getting started

1. Download the file for your system and unzip it.
2. Start `cr3view`. If it can't find your copy of the game, it asks you for one and sets it up.
3. Play.

- **Windows:** if SmartScreen warns about an unsigned program, choose *More info*, *Run anyway*.
- **macOS:** right-click `cr3view.app` and choose *Open* (it isn't signed).
- **Linux:** unpack the `.tar.gz` anywhere you can write and run `cr3view`; your saves go in `user/` beside
  it. Or `chmod +x` the AppImage and run it.
- **Android:** install the APK and start it; the setup asks for your game files. Or copy them over
  USB into `Android/data/local.preservation.chaosrings3/files/`, in an `ios/`, `android/` or `vita/`
  folder. An Android copy needs its asset packs: give the whole `.apks`, not the `base.apk` alone.
- **iOS:** sideload the `.ipa` (AltStore, Sideloadly or similar) and start it; the setup asks for your
  files. Or copy them into *On My iPhone > CR3-U* in the Files app (or the device's Files in Finder),
  in an `ios/`, `android/` or `vita/` folder, and choose *Look again*.

The README's "What you need" section lists which releases of the game work and what each needs.

## Good to know

- **The first start with a repacked Android `.apks` takes a while** (about 1.3 GB unpacked once, with
  a progress window); make sure there's room beside it.
- **Android, updating:** installs over v0.4.0 and later.
- **No game data is included.** You need your own copy; the port reads it at run time. The Vita
  decryption uses console keys the Vita scene published years ago (`THIRD_PARTY.md`).
- **Tested on:** Linux (played), Windows (under Wine), Android (the emulator and a Pixel 9), iOS on an iPhone Duo
  (the companion ports' builds). The macOS build is made by CI but hasn't been run on real hardware.
  Reports are welcome.
- **DLSS** isn't in these builds (NVIDIA's library can't ship with GPL code); you can build it
  yourself (docs/DEVELOPMENT.md, Building from source).
- Licence GPL-2.0-or-later (the macOS and iOS apps are GPL-3.0 because of MoltenVK). A fan
  preservation project, not affiliated with Square Enix or Media.Vision.
