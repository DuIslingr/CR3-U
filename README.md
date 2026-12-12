# CR3-U - Chaos Rings III, native

<a href="https://recomplauncher.com/game/cr3-u"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

CR3-U is a from-scratch native port of *Chaos Rings III* (Square Enix / Media.Vision, 2014) for
Windows, macOS, Linux, Android and iPhone / iPad. It runs the game from the files of **your own copy**: nothing of
the game is included.

It is new code, written by reverse-engineering the Android release (whose 64-bit library keeps its
function names) and checked against the iPhone / iPad and Vita releases and reference playthroughs.
Chaos Rings III runs on a later revision of the engine behind *Chaos Rings II* (Media.Vision's MVGL,
with compiled Squirrel scripts), so CR3-U starts from [CR2-U](https://github.com/DuIslingr/CR2-U)'s
engine and platform layers. Its siblings are [CR1:U](https://github.com/DuIslingr/CR1-U) and
[CRO-U](https://github.com/DuIslingr/CRO-U).

**[Download the latest release](https://github.com/DuIslingr/CR3-U/releases/latest)**

**Status: playable, in progress.** The title, the prologue and the first chapter play through to
the first real dungeon: towns and dungeons, random encounters, battles, the camp, the gene lab,
shops, quests, saving, movies and every voice. Much of the later story hasn't been tested yet, and
the battles' particle effects, some spells' staging and a few menus' rarer screens are still missing. The game's online services
work offline, as the Vita's own rules for them do; CR3-U never contacts Square Enix's servers.
Details: [docs/STATUS.md](docs/STATUS.md).

## What you need

A copy of the game from one of these releases - any one of them is enough on its own:

| Release | What to give the port |
|---|---|
| **Android** 1.1.3 (`com.square_enix.chaosrings3gp`) | the `.apks` (or `.xapk`), or the `base.apk` together with its asset packs (`CRDBbgm`, `CRDBvoice`, `CRDBse`, `CRDBmov`). **The asset packs are needed**: without them there is no sound and the text and movies are missing. |
| **iPhone / iPad** 1.2.2 | the `.ipa` (or its unpacked `ChaosRings3_FINAL_ENG.app`) |
| **PlayStation Vita** (PCSG00500) | the installed game (Vita3K's folder, or the `PCSG00500` folder), or a NoNpDrm dump - a folder or a `.zip` / `.rar` / `.7z` / `.vpk`. The Prequel Trilogy's Chaos Rings III (PCSG00457) works too. |

The Android and iOS releases have English and Japanese. The Vita release is Japanese; the fan
translations add English and Spanish to it (see [Fan translations](#fan-translations)).
With any release, a controller works the game the way the Vita release's own buttons do.

A PC needs Vulkan 1.3 or OpenGL 3.3; a phone, Android 7 or later (64-bit) or iOS / iPadOS 15 or later.

## Install and first start

1. Download the file for your system from the [releases page](https://github.com/DuIslingr/CR3-U/releases)
   and unzip it.
2. Start `cr3view`.
3. If it doesn't find a copy of the game, it asks for one: pick the file or folder, and the port
   copies what it needs into its game folder (or your profile folder if that can't be written).
   You can delete or move the original afterwards.

A Vita dump is decrypted during setup, keeping only Chaos Rings III's files. Over an untranslated
Vita copy the setup also asks for a fan translation (optional).

| System | Notes |
|---|---|
| Windows 10+ | If SmartScreen warns about an unsigned program, choose *More info*, *Run anyway*. |
| macOS 11+ | It isn't signed: right-click `cr3view.app` and choose *Open*; on macOS 15 and later, open it once, then choose *Open Anyway* in System Settings > Privacy & Security. |
| Linux | The `.tar.gz` is the main download: unpack it anywhere you can write and run `cr3view` - it's portable, its saves in `user/` beside it. The AppImage is there too (`chmod +x` it and run it); its saves go to the per-user folder. |
| Android 7+ | Install the APK and start it. The first start offers the same setup: pick your `.apks` (or APK and asset packs), the `.ipa` or a Vita archive. Folders can't be picked on Android; copy them over USB instead (below). |
| iPhone / iPad, iOS 15+ | The `CR3-U-ios-unsigned.ipa` isn't signed: sideload it with AltStore, Sideloadly or the like (they sign it with your Apple ID). The first start offers the same setup, with the system's document picker (Files, iCloud Drive, a USB drive ...): pick the `.ipa` (or its unpacked `.app`), your `.apks` (or APK and asset packs), or a Vita folder or archive. Or copy your files into the app's folder in the Files app (below) and choose *Look again*. It runs at the display's rate (120 Hz on ProMotion screens; Options > Graphics > Frame Rate), fills the whole screen (a foldable's inner and cover screens too; built with Xcode 27.1 and the iOS 27.1 SDK, as iOS boxes an app built for an older one) and keeps the menus clear of the notch or punch hole (Options > Graphics > Camera Cutout). With no console, its log is `cr3view.log` in the app's folder. |

**Android `.apks` files:** a repacked `.apks` that holds its asset packs compressed has them
unpacked once on the first start, into `assetpacks/` beside it (about **1.3 GB** of free space; that
first start takes a while). An `.apks` or `.xapk` that holds its APKs themselves compressed (as some
download sites pack them) has those unpacked once into `unpacked/` (about **3.7 GB** with the asset
packs). Later starts reuse them. A progress window shows while they unpack.

### Your copy

You can also copy your game into the **game folder** yourself; the port finds it when it starts (or when you choose
*Look again* on its "Could not find your copy" box).
The game folder is the folder holding `cr3view` (or `cr3view.exe`, `cr3view.app`, the AppImage). On
Android it is `Android/data/local.preservation.chaosrings3/files/`, reached over USB. On an iPhone or
iPad it is the app's own folder: in the Files app *On My iPhone* (or *iPad*) *> Chaos Rings III*, or in
Finder's *Files* tab with the device connected (`ios/`, `android/`, `vita/`, `font/` and `translation/` are
made there on every start, Android's too). It works there as on any system: an `.ipa` copied into `ios/` is unpacked,
a Vita dump or its archive copied into `vita/` is unpacked and decrypted, and a fan translation's archive
in `translation/` is unpacked when the app starts.

```
<game folder>/
├── android/      the 1.1.3 .apks - or its base.apk with the asset packs' CRDB{bgm,voice,se,mov}.android.mvgl
├── ios/          the 1.2.2 .ipa (unpacked there when found) - or its ChaosRings3_FINAL_ENG.app (or Payload/... as unzipped)
├── vita/         PCSG00500/ (or PCSG00457/) as installed - or a NoNpDrm dump as dumped, or its archive
├── translation/  optional: en/ and es/, the fan translations (over a Vita copy)
├── movies/       optional: story movies your release lacks (the iPad's lacks c04..c11)
├── artwork/      optional: card archives for Original Card Art
├── font/         optional: your own .ttf / .otf / .ttc (see Fonts)
├── fsr4/         optional: AMD's FSR 4 files (see Settings)
├── textures/     optional: export/ and hd/ for HD textures
└── models/       optional: export/, hd/ and addons/ for HD models and add-ons
```

- Any one release folder is enough. With several, the port uses the first of `vita/`, `android/`,
  `ios/`; `--data <folder, .apks or archive>` (or `CR3_DATA`) picks another, or a copy elsewhere.
- A release can sit one or two folders down, as it was unpacked; folder names below `ios/`,
  `android/` and `vita/` don't matter.
- A still-encrypted Vita dump in `vita/` (its `app/`, and `addcont/` for the Prequel Trilogy) is
  decrypted when it is found, on a phone too, once there is room for the decrypted copy. Delete
  the dump afterwards. A dump packed as `.zip`, `.rar`, `.7z` or `.vpk` in `vita/` is unpacked
  first (once: `vita/.unpacked` lists those done), then the archive can go too.
- The release downloads already contain these folders, each with a `README.txt` saying what goes
  in it.
- Older layouts still work: `ipad/`, `PCSG00500/`, `PCSG00457/`, `ChaosRings3_FINAL_ENG.app/`,
  `Payload/` or `data/` straight in the game folder.

If nothing is found, the port says where it looked, with *Look again* to search once more after you
copy something in. Every layout, the command-line tools and the
environment variables: [docs/GAME_FILES.md](docs/GAME_FILES.md).

### Fan translations

Over an **unpatched** Vita copy, the [Chaos Rings III Translation Project](https://gbatemp.net/threads/chaos-rings-iii-translation-project.443742/)'s
English and Joseas's Spanish (with its own font for á, ñ, ¿, ¡) are each a language of their own,
both at once too. Put each one's rePatch folder, or the archive it comes in, into
`translation/en/` or `translation/es/` (an archive dropped straight into `translation/` is unpacked
into the right one when the port starts). **Options > Other > Language** switches between Japanese
and the translations while you play, and the choice is kept. A Vita copy with a translation already
patched into it shows that translation as it is. `--patch <rePatch folder>` gives one from
elsewhere.

A translation's files work loose too, taken out of its `.psp2.mvgl` archives: its message files
(`texts.dat`, `announcemenuname.dat` ...) straight in `translation/<code>/`, or with the archives' own
folders (`translation/<code>/message/`, `images/`, `script/`, `data/`). Where a folder has both, the
loose files are read over the archives' copies, so a few corrected files can sit beside the whole
patch.

### Menu language

The game's own text comes from your copy, in its languages. What the port adds - the Options' rows
and help lines, the first start's setup, the Vita save import - can be shown in English, Japanese,
French, German, Spanish, Simplified or Traditional Chinese, Korean or Russian: **Options > Other >
Menu Language**. *Auto* follows the game text's language; before you pick one, the system's language
is used. The translations are machine translations, not yet reviewed; corrections are welcome
([engine/lang/README.md](engine/lang/README.md) says how, and how to try a `lang/<code>.po` without
building).

### Saves and settings

The port is portable: saves, `settings.ini` and the log go in `user/` beside the program (Windows' ZIP and the Linux
`.tar.gz`), so the game's folder holds everything and deleting it takes them too. Where that folder can't be written -
the AppImage, the macOS app, a system install - they go to the per-user folder instead:

| System | Per-user folder |
|---|---|
| Linux | `~/.local/share/DuIslingr/CR3-U/` |
| Windows | `%APPDATA%\DuIslingr\CR3-U\` |
| macOS | `~/Library/Application Support/DuIslingr/CR3-U/` |
| iPhone / iPad | inside the app (`Library/Application Support/DuIslingr/CR3-U/`; not shown in the Files app, kept in the device's backups) |
| Android | the app's internal storage (not reachable over USB; removed when the app is uninstalled) |

The first start of a portable copy copies the saves and `settings.ini` of an earlier install's per-user folder into
`user/` - copies them: the originals stay where they were. `--portable` uses `user/` even in the AppImage or the app,
`--per-user` the per-user folder, `--user-dir <folder>` a folder of your own.

Started from [RecompLauncher](https://recomplauncher.com), the port keeps everything - your copy as its setup puts it
in place, the saves, `settings.ini`, the log - in the game's `recompdata` folder instead, which the launcher backs up
and moves with the game (the Vulkan cache in its `cache/`). Saves made without the launcher stay where they were.
Its setup step runs `cr3view --prepare --game=<your copy>`: the first start's setup without a window, its exit code 0
when the copy is set up (or already was), 1 when the setup failed, 2 for bad arguments, 3 when it was cancelled.
`--game <copy>` also works like `--data`. `cr3view --help` lists every flag: the window (`--fullscreen`, `--borderless`,
`--windowed`, `--width`, `--height`), the graphics and `--set <key>=<value>` for any `settings.ini` setting, each for one run.

With Vulkan it also keeps `vulkan-pipelines.bin`, the driver's compiled shaders, so later starts
and new screens are smoother (safe to delete; a new GPU or driver starts it afresh).

- **Save slots:** the title's save menu has **12 slots**, three to a page across four pages. The
  on-screen arrows, Left / Right, Page Up / Page Down or L / R change the page; Up / Down pick a
  slot. Copy and Delete work across pages. The game also saves by itself when you enter an area and
  after battles, into the slot you're playing.
- **New Game Plus** (the port's addition): a cleared save is marked **CLEARED**; open it to choose
  Continue, New Game Plus or Back. New Game Plus asks for an empty slot and starts a new prologue
  carrying over team level, genes and their upgrades, equipment, items, money, collections, names
  and records. Story flags, quests, VS progress and recruitment start over. The original save is
  kept.
- **Vita saves:** on the title, open **Options > Other > Vita Saves > Import** and pick the folder
  of your decrypted Vita saves. Existing saves are backed up first. Details:
  [docs/VITA_SAVES.md](docs/VITA_SAVES.md).

## Controls

The iPhone and Android releases are touch only, so a finger or the mouse works everywhere. On the
field, press and drag to walk (drag further to run); let go without moving to tap - turn a page,
check what's in front of you. With the follow camera the screen is split by **Options > Controls**:
Two-Handed (the default) walks on the left half and turns the camera on the right; One-Handed walks
on the bottom half and turns on the top. With a mouse, the left button walks and the right button
held turns the camera anywhere.

### Controller

Buttons are by position: on an Xbox pad ○ is B, × is A, △ is Y and □ is X. ○ confirms, as on the
Vita. To confirm with the bottom button instead, turn on **Swap ○ and ×** in Options > Graphics.

| Button | Field | Menus, battles, messages |
|---|---|---|
| Left stick / D-pad | walk (tilt the stick further to run) | move the cursor (holding repeats) |
| Right stick | turn the camera | - |
| ○ | talk, check | confirm, turn the page |
| × | close the field buttons | back, cancel; No in a question |
| □ (hold) | - | fast-forward a scene's messages |
| △ | open / close the field buttons (Camp, My Page, the shop, Save, Battle, the way back to town) | - |
| L / R | camera behind you, cycle goods | the save files' pages; tabs, categories and pages |
| START | - | the title's tap |

**With any release** (iPhone, Android or Vita), the controller follows the Vita release's own button
code, on every screen where the touch releases have nothing to follow too:

- **Field buttons:** △ opens them with a cursor on Camp; the d-pad moves it round, ○ presses, × or
  △ closes. L swings the camera behind you; R cycles the goods in reach, □ uses them.
- **Event choices and Yes / No questions:** a cursor starts on the first option; Up / Down move it,
  ○ answers, × is No.
- **Battles:** the d-pad moves over the commands, lists and targets (greyed-out ones refuse with a
  sound); L / R switch Items and Gifts; flexible-target commands can switch to the other side. ○
  shortens the victory camera and the result tally.
- **A lost battle:** Up / Down choose Give Up or Revive, ○ presses.
- **Menus:** L / R switch the gene lab's, options' and Gene Index's tabs, the shop's Buy / Sell, the
  gifts' and quests' categories and the Lucky Box's boxes. The camp, items (the quantity reels), gene
  change (□ sorts, lock), gene lab, gifts, options, Gene Index, premium shop, My Page, the save
  files, the world select, the VS mode and the lunches all have a d-pad cursor.
- **Movies and Vista scenes:** △ pauses and resumes (picture and sound together), □ stops a movie.

Full details, screen by screen, with the original's code references: [docs/CONTROLS.md](docs/CONTROLS.md).

### Keyboard

| Key | Action |
|---|---|
| Arrow keys / W A S D | run on the field (hold Shift to walk); move the cursor in menus |
| Return | talk, check, turn a page, confirm |
| Backspace (Android: Back) | back, cancel |
| Tab | the field buttons; the next tab in menus |
| C | Camp |
| 1 / 2 / 3, Y / N | answer a choice, a question |
| Page Up / Page Down | as L / R: pages and tabs |
| F (hold) | fast-forward a scene's messages |
| Q / E, R / V | turn, tilt the field's camera |
| X | as □ in menus: sort, the next tab or character |
| O or G | Options, on the title; R there resets the open tab |
| Space | pause |
| F1 / F2 | cycle output resolution / upscaler mode |
| F11 or Alt+Enter | window / fullscreen for this session (the fullscreen kind last chosen in Options' Display, borderless at first; the next start uses the Display set in Options; desktop only) |
| Esc | back in menus; quits from the field; on the title asks "Quit the game?" (desktop) |

## Settings

The title's **Options** (lower right, or O), the camp's and a battle's have five tabs: the game's
own **Sound**, **Controls** and **Other**, then CR3-U's **Cheats** and **Graphics**, saved in
`settings.ini`. On a desktop the tabs and rows get smaller as the window grows, so more rows fit.
**Reset** (the round button left of Back, or R) puts the open tab back to its defaults. On a desktop the
Sound tab ends with CR3-U's **Quit Game** (it asks "Quit the game?" on the game's Yes / No), and the title has a
**Quit** button left of Options that asks the same (Esc too; Esc or Back answers No). Most
settings also have a command-line flag for a single run. The **Graphics** tab:

| Setting | What it does |
|---|---|
| Display, Resolution, VSync, Frame Rate | window / fullscreen / borderless, output size (up to 3840 x 2160), frame cap. A phone or tablet has no Display or Resolution: always its whole screen at its own resolution and shape |
| Camera Cutout | phones and tablets: **Avoid** (default) keeps the menus and buttons clear of a notch or punch hole, **Ignore** lets them reach the edges; the picture fills the screen either way |
| Renderer | Vulkan (default) or OpenGL; takes effect on the next start (not on Android: OpenGL ES only) |
| Upscaler, Upscale Mode, Sharpness | FSR 3.1, FSR 4, DLSS or MetalFX. The 3D scene renders smaller and is upscaled; menus and text stay sharp. |
| Anti-aliasing, Anisotropic / Texture Filtering | MSAA, sharper textures at an angle, sharp or smooth texels |
| HD Textures, HD Models | your own replacement textures and models (below) |
| Smooth Models | rounds out every 3D model (4x or 9x triangles), keeping hard edges |
| Original Card Art | Gene Index cards 80, 81 and 86 with their original artwork (below) |
| Field Speed, Battle Speed | Off or 2x to 5x: walking the field and the battles that many times as fast |
| Swap ○ and × | which controller button confirms |
| Lock Orientation | keep the current landscape direction (phones) |

The **Other** tab has the **Language** (where the copy has more than one), CR3-U's **Menu Language**
(the port's own text: Auto, English or one of eight translations - [Menu language](#menu-language),
`ui_lang=` in `settings.ini`; `CR_UI_LANG=<code>` forces one for a run) and the Vita save import.

The **Cheats** tab (Options > Cheats, before Graphics; CR3-U's own, none of the original's). Every
one is off to begin with and saved in `settings.ini` (`cheat_*=` lines, written only while on); all
off, the game plays exactly as without them. **Reset** on the tab turns them all off. The battle
ones are taken at each battle's start and never apply in VS (colosseum) battles, whose scores and
rankings stay fair. `--cheats hp,onehit,...` (hp, mp, onehit, firststrike, nobattles, money, full,
gauge, coop, drops, cheer, exp2 .. exp10) turns them on for a single run.

| Cheat | What it does |
|---|---|
| Infinite HP | the party's HP is whole again after every blow (the damage numbers still show); nobody falls, poison included. In a story battle you're meant to lose it holds while a foe can still fall, so the fight can be won for its reward, and lets go once none can (each held at its last stand, or none hurt for three turns running), so the battle still ends and the story goes on |
| Infinite MP | the party's genes and skills cost no MP (listed at 0) |
| One-Hit Kills | the party's damaging hits take all of a monster's HP (a boss's own last stand still holds: such a foe stays standing) |
| EXP Multiplier | 1x to 10x the genes' EXP from a battle won, shown so on the result |
| Always First Strike | every battle that can open with a first strike does; never ambushed (set story openings kept) |
| No Random Battles | no random or ace encounters on the field; the story's battles still come |
| Max Money | your money held at the maximum |
| Full HP/MP Outside Battle | the party's MP is whole again between battles (CR3 already restores HP) |
| Always Full Break Gauge | the break gauge pinned at the party's full advantage (+1000) every turn: their damage up, and a combo's Finest Arts open |
| Always Co-op | party members who pick the same command always join in a cooperation attack |
| Always Drop | every monster leaves its item (its rare one by its share) |
| Full Cheer | the cheer points are full in every battle, so assists come at their best chance; your saved points are untouched |

**FSR 4** (AMD RX 6000 or later, on Linux and Windows) needs AMD's own files, which can't be
included. Put these in `fsr4/` in the game folder (its `README.txt` has the links):

- `amd_fidelityfx_loader_vk.dll` and `amd_fidelityfx_upscaler_vk.dll` from AMD's
  [FSR SDK 2.4](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases/tag/v2.4.0)
  (`Kits/FidelityFX/signedbin/`)
- `amdvkffx64.dll` from the AMD Software: Adrenalin Edition 26.10.1 (or later) driver package
- on Linux also `libffx_vk_linux.so` from [ffx-vk-linux](https://github.com/DuIslingr/ffx-vk-linux),
  which runs AMD's DLLs natively, without Wine

Without them the option shows "(n/a)" with the reason, and FSR 3.1 is used. `CR3_FSR4_DIR` points
elsewhere.

**DLSS** isn't in the release builds: NVIDIA's library can't ship with GPL code. You can build it
yourself (see [Building from source](#building-from-source)).

## Extras

### Movies

The story's movies play full screen with subtitles in the game's language; tap once for **Skip**,
and again within three seconds to skip. The Vita and Android releases hold them all; the iPad's
lacks the story's c04..c11 (the game downloaded those). Put the ones yours lacks in `movies/` (for
example from a Vita copy's `CR3/resources/movie/`); a movie found nowhere is skipped.

### Original card artwork

**Options > Graphics > Original Card Art** shows Gene Index cards **80, 81 and 86** with their
original artwork and matching names - Little Red Riding Hood, Aphrodite and Adam - in menus, gene
icons and full-screen views. Stats, rarities and saves don't change. The Vita copy already uses the
originals and iOS holds all three; Android holds two (the option shows **On (2/3)**). For the
missing one, copy both card archives from a decrypted Vita or iOS copy into `artwork/`
(`CRDBcard01` and `CRDBcardhd`, `.psp2.mvgl` or `.ios.mvgl`). Details:
[docs/GAME_FILES.md](docs/GAME_FILES.md#original-card-artwork).

### HD textures

Upscale the game's textures yourself, from your own copy:

1. `cr3view --export-textures` writes every picture the game draws to `textures/export/` as
   ordinary upright PNGs.
2. Upscale them into `textures/hd/` with the same file names. `python3 tools/hd_textures.py <game
   folder>` does it with waifu2x and Real-ESRGAN (needs Python 3, NumPy and Pillow; `--help` for
   options), or use any upscaler or image editor.
3. Start the game. With `textures/hd/` present, HD Textures switches on by itself.

Keep each picture's proportions and orientation (one scale both ways, at least the original size,
at most 8192 a side). A replacement that doesn't fit is skipped and the log says why.

### HD models

1. `cr3view --export-models` writes every model to `models/export/` as glTF (`.glb`) with its
   skeleton, textures and animations (`--no-animations` keeps the files small). Blender imports
   them directly.
2. Edit it, keeping the armature (bones named `node_<n>...`) and material names (`cr_mat_<n>...`).
   New textures can be packed into the `.glb`.
3. Export as glTF to `models/hd/<model>.glb` (for example `j001b01.glb`) and turn on HD Models in
   Options > Graphics. It's used from the next scene.

### Add-ons

New outfits and weapons of your own, sold in the premium shop beside the game's: a `.glb` made from
an exported model and a small `.ini` manifest (its id, kind, character, name, price) in
`models/addons/`. `cr3tool addons` checks them first.

Exported textures and models are made from the game's art: keep them, and anything made from them,
for personal use. The full steps, limits and the add-on manifest:
[docs/HD_ASSETS.md](docs/HD_ASSETS.md).

### Fonts

The text is drawn in your copy's own font (TB Gothic; the Spanish translation's while it's in use),
with a system CJK font (Noto Sans CJK, Malgun Gothic, Microsoft YaHei; on an iPhone, iPad or Mac
Apple SD Gothic Neo and PingFang, found by name) for the characters it lacks. On an Android phone
whose maker ships none of the usual AOSP font files (Roboto, Noto Sans CJK in `/system/fonts`), the
port reads the system's own font lists (`fonts.xml`, Android 15's `font_fallback.xml`, the product and
vendor partitions') and takes its Japanese, then Chinese and Korean fonts, and its default sans-serif,
then any font in the system's font folders; the same stands in for the game's font if that can't be
read. To use your own, put .ttf / .otf / .ttc files in the game folder's `font/`: the first by
file name draws the text in every language (the Spanish translation's too), and the others stand in
for the characters it lacks, ahead of the system's. A file that isn't a font is left out (the log
says so); with the folder empty nothing changes. `--font <file>` and `CR3_FONT` still come first.
Its `README.txt` has the details.

## Troubleshooting

- **Android: no sound, missing or broken text:** the asset packs are missing. Give the port the
  whole `.apks` (or `.xapk`), or the `base.apk` together with its `CRDB*.android.mvgl` asset packs
  - not the `base.apk` alone. A repacked `.apks` needs about 1.3 GB free on its first start (more
  for an `.xapk`); a pack that can't be unpacked is named in a message.
- **"No copy found":** the port lists every place it looked. Check the folder names above, or give
  the copy with `--data`.
- **Vulkan won't start:** the port falls back to OpenGL by itself; `--renderer opengl` forces it.
- **Menus or pictures look wrong with HD textures:** try with HD Textures off (Options > Graphics,
  or `--no-hd-textures`). The log names any replacement it skipped.
- **Android, updating from an older version:** v0.3.0 and earlier were each signed with a different
  key. Uninstall the old version once first. This deletes the game files and saves you copied in,
  so keep a copy of them. From v0.4.0 on, each release installs over the last.
- **Reporting a problem:** the log is `cr3view.log` in `user/` beside the program, or the per-user folder (the previous start's is
  `cr3view.prev.log`; on an iPhone or iPad in the app's folder in Files); please attach it.
- **Tested on:** Linux (played), Windows (under Wine), Android (the emulator). The macOS and iOS
  builds come from CI and haven't been tried on real hardware, nor the Android one on many phones. Reports are
  welcome in the [issues](https://github.com/DuIslingr/CR3-U/issues): please say which copy of the
  game you use (Android, iOS or Vita, and how you got the files), your system, and what you did.

## Building from source

```sh
cd engine
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build
build/cr3view
```

Needs a C++17 compiler, CMake 3.21+, Ninja, and git and a network connection for the first configure.
SDL3 is always built from source, at the development commit `engine/CMakeLists.txt` pins (SDL 3.5.0,
for its controller fixes); FreeType, zlib and libarchive (with xz) are used from the system or
downloaded and built. Vulkan needs the Vulkan loader and `glslc`; without them the build is OpenGL
only. `ctest --test-dir build` runs the tests. Most need none of the game's files; the two that
drive the Vita controls headless (`viewer-pad-vita`, Unix only, and `viewer-vista-pause`) run only
with `CR3_VITA_DATA` or `CR3_DATA` set to any CR3 copy, and `battle-target-side` adds a round over
the real tables with `CR3_DATA`.

| Platform | How | Renderers and upscalers |
|---|---|---|
| Linux | as above | Vulkan, OpenGL 3.3; FSR 3.1, FSR 4, DLSS (with the SDK) |
| Windows 10+ x64 | MSVC and Ninja from a Developer prompt, with the [Vulkan SDK](https://vulkan.lunarg.com/); or from Linux with [llvm-mingw](https://github.com/mstorsjo/llvm-mingw): `-DCMAKE_TOOLCHAIN_FILE=cmake/llvm-mingw-x86_64.cmake` | Vulkan, OpenGL 3.3; FSR 3.1, FSR 4, DLSS (MSVC, with the SDK) |
| macOS 11+ | Xcode command-line tools, Ninja and the [Vulkan SDK](https://vulkan.lunarg.com/) (MoltenVK is copied into the `.app`); `"-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"` for a universal build | Vulkan (MoltenVK), OpenGL 3.3; FSR 3.1, MetalFX (macOS 13+) |
| Android 7+ (arm64, x86-64) | JDK 17, Gradle 8.11+, the Android SDK (platform 36, `cmake;3.22.1`) and an NDK (`-PndkVersion=<its full version>`, quoted in PowerShell, or `ndkVersion=` in `android/gradle.properties`). SDL at the commit `engine/CMakeLists.txt` fetches in `android/SDL` (`git init android/SDL && cd android/SDL && git fetch --depth 1 https://github.com/libsdl-org/SDL.git 59ccf612c1ee00e3845947503ead7da3f46f6615 && git checkout FETCH_HEAD`), then `gradle assembleRelease` in `android/`. The APK is `app/build/outputs/apk/release/app-release.apk`, signed with the debug key unless `ANDROID_KEYSTORE_*` is set | OpenGL ES 3.0 |
| iOS 15+ (iPhone, iPad; arm64) | macOS with Xcode and the [Vulkan SDK](https://vulkan.lunarg.com/) (for `glslc`), plus a [MoltenVK release](https://github.com/KhronosGroup/MoltenVK/releases)'s `MoltenVK-ios.tar`: `cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 -DCR_MOLTENVK=<its MoltenVK folder>`, then build `cr3view` (unsigned: `CODE_SIGNING_ALLOWED=NO`). CI's `.ipa` is unsigned - sideload it with AltStore, Sideloadly or the like | Vulkan (MoltenVK, linked in), OpenGL ES 3.0; FSR 3.1, MetalFX (iOS 16+) |

- `-DCR3_GLES=ON` builds the desktop version on OpenGL ES 3.0, as Android runs it.
- **DLSS:** add `-DCR_DLSS_SDK=<NVIDIA's DLSS SDK checkout>` (or put it in
  `engine/third_party/dlss/`); the build copies its runtime next to the game. NGX is proprietary, so a DLSS
  build is for your own use only (see `THIRD_PARTY.md`).
- Every push to `main` or `platforms`, and every pull request, is built for all five platforms by
  `.github/workflows/build.yml` (macOS with Khronos's MoltenVK release bundled, iOS with it linked
  in; plus two DLSS builds, checked but not published); a `v*` tag publishes a release.

Build options, `cr3view`'s debug modes and `cr3tool`'s checks: [docs/ENGINE.md](docs/ENGINE.md).

## Documentation

| | |
|---|---|
| [docs/STATUS.md](docs/STATUS.md) | what the port plays today, system by system |
| [docs/GAME_FILES.md](docs/GAME_FILES.md) | where the port looks for your copy, every layout, the tools' `<your copy>`, movies, card artwork |
| [docs/CONTROLS.md](docs/CONTROLS.md) | touch, keyboard and the Vita's buttons, screen by screen, with the original's code references |
| [docs/HD_ASSETS.md](docs/HD_ASSETS.md) | HD textures, HD models, smooth models, FSR 4 and add-ons in full |
| [docs/VITA_SAVES.md](docs/VITA_SAVES.md) | importing Vita saves |
| [docs/ENGINE.md](docs/ENGINE.md) | building in detail, `cr3view`'s modes, `cr3tool`'s checks, the tools |
| [docs/FORMATS.md](docs/FORMATS.md) | the game's file formats, CR3's differences from CR2 first |
| `docs/*.md` (others) | audits: saves, input, timing, scene audio, mobile, graphics recovery |

| Path | Contents |
|---|---|
| `engine/` | the C++17 / SDL3 engine (`cr3core`), `cr3view` and `cr3tool` |
| `tools/` | analysis and extraction tools (`re_setup.sh`, `mvgl.py`, `msg.py`, ...); they work on your own copy |
| `android/`, `packaging/` | the Android project; icons, desktop entry, release notes |
| `re/`, `extracted/` | not in the repository: local reverse-engineering output and decoded assets - never commit or share |

## Licence and credits

- CR3-U is GPL-2.0-or-later (`LICENSE`). The macOS and iOS apps are GPL-3.0, because of MoltenVK
  (bundled in the `.app`, linked into the iOS app). Bundled libraries keep their own licences: see `THIRD_PARTY.md`.
- **No game data is in this repository or the downloads** - no art, audio, text, scripts or code
  of the game, nor anything generated from them. You need your own copy of the game.
- The fan translations are the Chaos Rings III Translation Project's (English) and Joseas's
  (Spanish); CR3-U reads them from your own copy of their patches.
- *Chaos Rings III* is by Square Enix and Media.Vision. CR3-U is a fan preservation project, not
  affiliated with or endorsed by them.
