# CR3-U v0.8.0

A full review of the port's code, with hundreds of fixes, safer setup and save import, an Android
launcher icon, and a converter for Vita3K texture packs. Since
[v0.7.5](https://github.com/DuIslingr/CR3-U/releases/tag/v0.7.5); everything in its notes still applies.

## New

- **Vita3K texture packs:** `tools/vita3k_pack.py` turns a Vita3K texture pack for the Vita release
  (PCSG00500) into the port's HD textures, matching each picture by its content. docs/HD_ASSETS.md
  ("Vita3K texture packs") has the three steps. It needs Python with NumPy and Pillow
  ([#14](https://github.com/DuIslingr/CR3-U/issues/14)).
- **Android launcher icon:** the app shows the port's own icon (two rings) instead of Android's
  default robot, adaptive and themed on Android 8 and later.
- **Vita saves on Android:** the save import takes the exported saves as a `.zip`, `.7z` or `.rar`.
  An import that's cut short (the app closed or killed partway) is finished at the next start; if it
  can only be partly finished, the game says so and names the folder holding your previous saves.
- **Sharing a folder with the other Chaos Rings ports:** CR1-U, CRO-U, CR2-U and CR3-U can share one
  game folder (an AppImage's, `/Applications`) and the Prequel Trilogy's `vita/PCSG00457/`. Each port
  now stages, sets aside and cleans up only its own files, and setups in the shared Vita folder take
  turns, so one port's setup never removes another's copy.

## Fixed

The complete list, including bugs the original game has too: [docs/FIXES_0.8.0.md](https://github.com/DuIslingr/CR3-U/blob/v0.8.0/docs/FIXES_0.8.0.md)

- **Original game bugs fixed:**
  - World Select: from point 13 on, a dungeon's ticket showed another dungeon's collection count.
  - The bomb fuse no longer keeps hissing after a script removes the bombs.
  - Cheer points are spent only when an assist reaches someone.
- **Hundreds of fixes from a full code review** of the engine, the battle rules, saves, setup and the
  tools. Among them:
  - Damaged or crafted game files, saves and archives are refused instead of read past their end.
  - Saves are written whole or not at all, and a failed save is tried again.
  - Camp: a member's worn item can't be taken in an exchange the game wouldn't allow.
  - Battle: unused items are refunded; waves and scripted turns settle in the right order.
  - Menus: arrows only move the cursor, and Back steps back.
  - Music: a track played once ends when it's heard, and keeps time while muted.
  - A failed area load keeps the area you're in, and its fade is undone.
- **Setup and `--prepare`:** the copy set up before is kept until the new one reads, and is put back
  whole if a setup fails or is cut short. This includes the other games' parts in the shared Vita
  folder, and nothing is carried out of a linked folder.
- **Settings:** a `--set`, `--language` or `--fullscreen`-style flag lasts for that run only. Changing
  the same setting in Options, or Reset, keeps your choice.
- **Scripts can't touch files:** the script VM's file functions are disabled.
- **Upscalers:** a DLSS or FSR 4 size that fails to start no longer shimmers.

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
