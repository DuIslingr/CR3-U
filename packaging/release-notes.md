# CR3-U v0.8.3

The fighters speak in battle, copies from the Vita get their people, treasure boxes and sound effects back, and saves
from the iPhone / iPad game can be imported. Since [v0.8.1](https://github.com/DuIslingr/CR3-U/releases/tag/v0.8.1);
everything in its notes still applies.

## New

- **Battle voices:** party members and monsters now speak in battle, with their calls, cries and victory lines, by
  the game's own rules for who speaks when. The result screen waits for the victory line
  ([#21](https://github.com/DuIslingr/CR3-U/pull/21)).
- **Saves from the iPhone / iPad game:** **Options > Other > Vita/iOS Saves** now takes the iOS game's own
  save files (`data001.bin` to `data003.bin`) as well as the Vita's. Your current saves are backed up first.
  [docs/VITA_SAVES.md](https://github.com/DuIslingr/CR3-U/blob/platforms/docs/VITA_SAVES.md#ios-saves) says which
  files to copy.
- **FSR 4 is included:** the Linux and Windows downloads now come with AMD's FSR 4.1.2 files, so an AMD RX 6000
  or later can use it straight away: **Options > Graphics > Upscaler > FSR 4**. The Windows driver file it used to
  need is now optional. It is tested on Linux with an RX 7900 XTX.
- **FSR 4 on the RX 9000 series, on Linux:** the game now turns on what these cards need and includes the fix for
  their shaders. It hasn't been tried in this game on one of these cards yet; reports are welcome.

## Fixed

Playing from a Vita copy of the game:

- **People, treasure boxes and minimap marks** were missing from the field. They are there now.
- **Sound effects** were silent in v0.8.0 and v0.8.1. They play again.
- **VS wildcards** are read, and the status effects' lines in battle show properly.

With any copy, the arrow keys no longer load the model browser's figures in an area.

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
- **The in-game pack picker** has been tried on Linux; on an Android phone and an iPhone it hasn't
  been run yet. Reports are welcome.
- **Tested on:** Linux (played), Windows (under Wine), Android (the emulator and a Pixel 9), iOS on an iPhone Duo
  (the companion ports' builds). The macOS build is made by CI but hasn't been run on real hardware.
  Reports are welcome.
- **DLSS** isn't in these builds (NVIDIA's library can't ship with GPL code); you can build it
  yourself (docs/DEVELOPMENT.md, Building from source).
- Licence GPL-2.0-or-later (the macOS and iOS apps are GPL-3.0 because of MoltenVK). A fan
  preservation project, not affiliated with Square Enix or Media.Vision.
