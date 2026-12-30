# CR3-U v0.8.5

Fixes for what was reported after v0.8.4 in [#23](https://github.com/DuIslingr/CR3-U/issues/23): the title screen with
iPhone / iPad and Vita files, water that flickered instead of flowing, and Chinese text. Since
[v0.8.4](https://github.com/DuIslingr/CR3-U/releases/tag/v0.8.4); everything in its notes still applies.

## Fixed

With any copy of the game:

- **Water flows again.** Waterfalls, streams, mist and other moving surfaces could repeat the same few pictures many
  times a second, or jump back every few seconds, depending on what the party leader's model was doing.

Playing from an iPhone / iPad or a Vita copy:

- **The title screen's scenery is right again.** v0.8.4 broke it: its fix for broken areas also swapped the maps the
  title screen uses. The files its notes called "unfinished versions" are in fact the title screen's own maps.

Playing with a translation:

- **Chinese text with Vita files:** characters the Vita's font lacks were drawn in another font, so one word could mix
  heavy and thin, uneven characters. Each language now uses one font throughout.

## New

- **Touch Pad Size** (Options > Graphics): the on-screen stick from 100% down to 40% of its size.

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
