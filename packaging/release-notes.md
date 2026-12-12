# CR3-U v0.7.4

Fixes from players' reports, SDL 3.5 on every platform, Steam Deck fixes and a cleaner text outline.
Since [v0.7.3](https://github.com/DuIslingr/CR3-U/releases/tag/v0.7.3); everything in its notes still
applies.

## New

- **Text Outline** (Options > Graphics): *Fixed* draws the text's black outline once, antialiased, with
  no darker spots where the original's eight offset copies overlap; *Original* keeps those copies.
  Fixed is the default.
- **Quit on desktop:** a *Quit Game* row at the bottom of Options' Sound tab and a Quit button on the
  title screen, both asking first. Escape on the title now asks instead of quitting at once.
- **F11 / Alt+Enter** switches fullscreen for this session only; the Display mode chosen in Options is
  what the next start uses.

## Fixed

- **Fast-forward in story scenes:** the fast-forward button now stays up for the whole scene, between
  lines too, instead of only while a line was being typed. Hold it to rush the text and the scene.
  Before, it showed with each new line and was gone before it could be used.
- **Round buttons:** the round button at the end of Yes / No and other menu buttons (the title's file
  question, the camp, shops, battle) now takes taps; before, only the text beside it did.
- **The opening's ship:** a black patch no longer cuts into the sky above the ship.
- **Battle sounds:** choosing a command, skill, item or target plays the menu's confirm sound, not an
  effect's blast.
- **The camp:** the player no longer walks on behind the camp or the field's other menus.
- **Looping motions:** a scene's looping motion that runs past the end of its animation now holds
  the last pose until the loop starts again, as in the original, instead of jumping to the first.
- **The Black Jacket:** once the hero wears it, his sister notices and the stairs let him down; before,
  the house's upper floor couldn't be left.
- **Menus' art with Sharp filtering:** only the 3D world is sharpened now; the menus, windows and HD
  interface art stay smooth.
- **Steam Deck (Gaming Mode):** the window is named *Chaos Rings III*; the first start's setup fills the
  screen and can be answered with the gamepad; no "Triangle: Pause" line over scenes.
- **Desktop:** the window no longer flashes at the wrong size when it opens; the port's own button
  labels shrink to fit longer translations.
- **Controllers:** SDL 3.5 on every platform (it was Windows only), for pads 3.4 doesn't find (the
  Flydigi Vader 4 Pro among them).
- **Building for Android** no longer fails with `-lliblzma` after CMake re-runs
  ([#8](https://github.com/DuIslingr/CR3-U/issues/8)).
- **Phones:** the log (`cr3view.log`) now records the keyboard, the screen's size and the app going to
  the background and back, to help with reports like
  [#9](https://github.com/DuIslingr/CR3-U/issues/9).

### Thanks

- [metastigma](https://github.com/metastigma) for the Text Outline and the smooth menus under Sharp,
  from their fork.
- [alextosaga-png](https://github.com/alextosaga-png) for the Android build report
  ([#8](https://github.com/DuIslingr/CR3-U/issues/8)), and the players who reported the camp, the
  jacket, the battle sound, the round buttons, the ship and the fast-forward button.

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
- **Linux:** unpack the `.tar.gz` anywhere you can write and run `cr3view` (or `chmod +x` the AppImage and run it).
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
- **Tested on:** Linux (played), Windows (under Wine), Android (the emulator), iOS on an iPhone Duo
  (the companion ports' builds). The macOS build is made by CI but hasn't been run on real hardware.
  Reports are welcome.
- **DLSS** isn't in these builds (NVIDIA's library can't ship with GPL code); you can build it
  yourself (docs/DEVELOPMENT.md, Building from source).
- Licence GPL-2.0-or-later (the macOS and iOS apps are GPL-3.0 because of MoltenVK). A fan
  preservation project, not affiliated with Square Enix or Media.Vision.
