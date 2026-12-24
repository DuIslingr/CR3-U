# CR3-U v0.8.1

Vita3K texture packs now convert inside the game: no Python and no command line, on desktops and
phones alike, and battles follow more of the game's damage rules. Since [v0.8.0](https://github.com/DuIslingr/CR3-U/releases/tag/v0.8.0); everything in its
notes still applies.

## New

- **Vita3K texture packs, in the game:** put a pack for the Vita release (PCSG00500) into
  `textures/vita3k/` in the game folder, as the `.zip`, `.7z` or `.rar` you downloaded or its `.dds`
  files, and start the game. The first start converts it before the title, with a progress bar and a
  Cancel button (a few minutes for a pack of 4,000 files), then turns HD Textures on. A start after
  that doesn't convert it again unless the pack changes
  ([#14](https://github.com/DuIslingr/CR3-U/issues/14)).
- **Picking a pack on a phone:** Android 11 and later have no folder you can put the pack in, so
  **Options > Graphics > Vita3K Texture Pack** opens the system's file picker instead. The pack is
  copied into the game and converted while you play; the row shows how far it is, and pressing it
  again cancels. It needs room for the pack's copy and the pictures (about 6 GB for a 2.3 GB pack).
  The same row works on desktops and iPhones.
- **`cr3view --convert-vita3k [<pack>]`** does the same without a window, for launchers.
- **English pictures on Android and iOS:** a pack's pictures are matched to the English pictures those
  releases show in an English game too.

## Fixed

- **Conversions you can cut short safely:** a conversion cancelled, closed or killed partway (a phone
  freeing memory, the power going) is finished at the next start. Pictures of your own in
  `textures/hd/` are never overwritten or removed, even ones under a name a match would take or ones
  you changed in between.
- **A pack the game can't read right now** (low memory, a file it may not open) is tried again at the
  next start rather than counted as converted.
- **Battle damage follows more of the game's rules**
  ([#20](https://github.com/DuIslingr/CR3-U/pull/20)):
  - Element boosts from status effects now count.
  - Skills that pierce or ignore resistances now work.
  - The physical-damage cut that about a hundred monsters have now applies.
  - So does the one skill that cuts damage from a single element.
  - Absorbing an element now works: an absorbed hit heals and shows in the heal colour.
- **Staying up at 0 HP:** a skill that keeps a fighter from falling at 0 HP works now. The Mimics have
  it, and two story battles give it.

`tools/vita3k_pack.py` stays for developers trying other matching limits; the game makes the same
decisions with its defaults. docs/HD_ASSETS.md ("Vita3K texture packs") has the details.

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
