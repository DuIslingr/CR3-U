# CR3-U

**Chaos Rings III, running natively on PC, Mac and phones - played from your own copy of the game.**

<a href="https://recomplauncher.com/game/cr3-u"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

CR3-U is a from-scratch native port of *Chaos Rings III* (Square Enix / Media.Vision, 2014) for Windows, Linux, macOS,
Android and iPhone / iPad. It plays the game from your own copy - the Android, iPhone / iPad or PlayStation Vita release -
with no emulator, at any resolution and frame rate, with controller, keyboard, mouse and touch. On top of the original it
adds Vulkan rendering with FSR upscaling (DLSS in a build of your own), faster field and battle speeds, HD texture and model replacements,
outfits and weapons of your own, New Game Plus, fan translations as languages of their own, an interface in nine
languages, Vita and iOS save import and optional cheats - the complete list is in [docs/FEATURES.md](docs/FEATURES.md). It is new
code, written by reverse-engineering the Android release (whose 64-bit library keeps its function names) and checked
against the iPhone / iPad and Vita releases and reference playthroughs. *Chaos Rings III* runs on a later revision of the
engine behind *Chaos Rings II* (Media.Vision's MVGL, with compiled Squirrel scripts), so CR3-U started from
[CR2-U](https://github.com/DuIslingr/CR2-U)'s engine and platform layers. Its other siblings are
[CR1:U](https://github.com/DuIslingr/CR1-U) and [CRO-U](https://github.com/DuIslingr/CRO-U).

> **No game files are included.** There is no art, audio, text, script or code of the game in this repository or in its
> downloads, and nothing generated from them. You need your own legally obtained copy of the game. (The setup's Vita
> decryption uses console keys the Vita scene published years ago - see [THIRD_PARTY.md](THIRD_PARTY.md).)

> **Made with AI.** CR3-U was made almost entirely with AI - Claude (Anthropic), through Claude Code - directed, tested
> and reviewed by a human.

## Contents

- [Project status](#project-status)
- [What you need](#what-you-need)
- [Getting started](#getting-started)
- [Settings](#settings)
- [Controls](#controls)
- [Gameplay options](#gameplay-options)
- [Languages and fan translations](#languages-and-fan-translations)
- [Movies and card artwork](#movies-and-card-artwork)
- [HD textures and HD models](#hd-textures-and-hd-models)
- [Saves](#saves)
- [Where things are stored](#where-things-are-stored)
- [Reporting a problem](#reporting-a-problem)
- [For developers](#for-developers)
- [Legal](#legal) · [License](#license) · [Credits](#credits)

## Project status

**Playable, in progress.** What that means for you today:

| | Status |
|---|---|
| Linux (x86_64) | Played - most testing happens here. Vulkan or OpenGL. |
| Windows 10+ (x64) | Tested under Wine. Vulkan or OpenGL. |
| macOS 11+ | Built by CI; not yet run on real hardware. |
| Android 7+ (64-bit) | Tested on the emulator and on a Pixel 9 (Android 17); not yet on many phones. |
| iPhone / iPad (iOS 15+) | Built by CI as an unsigned `.ipa`. The companion ports' iOS builds have run on an iPhone; this one is little tested. |
| Releases of the game | Android 1.1.3, iPhone / iPad 1.2.2, PlayStation Vita (PCSG00500, or in the Prequel Trilogy PCSG00457). |
| The story | The title, the prologue and the first chapter play through to the first real dungeon: towns and dungeons, random encounters, battles, the camp, the gene lab, shops, quests, saving, movies and the story's voices. Much of the later story hasn't been tested yet. |
| Still missing | In battle, the boosts from Cheet items (a kind of potion). v0.8.1 and earlier also lack the fighters' voices (their calls, cries and victory lines); the next release has them. Much of the later story hasn't been checked yet, so there may be other gaps. |
| Online features | Work offline, as the Vita's own rules for them do. CR3-U never contacts Square Enix's servers. |
| Downloads | [The latest release](https://github.com/DuIslingr/CR3-U/releases/latest) (v0.8.1) has builds for every system above, and the game is listed on RecompLauncher. |
| New, lightly tested | The portable `user/` folder and RecompLauncher support (since v0.7.5). |

Details, part by part: [docs/STATUS.md](docs/STATUS.md). Reports from every system are welcome in
[Issues](https://github.com/DuIslingr/CR3-U/issues).

## What you need

- **A PC** running Windows 10/11 (64-bit), Linux (x86_64) or macOS 11+, with a GPU that runs Vulkan 1.3 or OpenGL 3.3 -
  or an **Android 7+** phone (64-bit) or an **iPhone / iPad** on iOS / iPadOS 15 or later.
- **Your own copy of the game**, from one of these releases - any one of them is enough on its own:

| Release | What to give the port |
|---|---|
| **Android** 1.1.3 (`com.square_enix.chaosrings3gp`) | the `.apks` (or `.xapk`), or the `base.apk` together with its asset packs (`CRDBbgm`, `CRDBvoice`, `CRDBse`, `CRDBmov`). **The asset packs are needed**: without them there is no sound and the text and movies are missing. |
| **iPhone / iPad** 1.2.2 | the `.ipa` (or its unpacked `ChaosRings3_FINAL_ENG.app`) |
| **PlayStation Vita** (PCSG00500) | the installed game (Vita3K's folder, or the `PCSG00500` folder), or a NoNpDrm dump - a folder or a `.zip` / `.rar` / `.7z` / `.vpk`. The Prequel Trilogy's Chaos Rings III (PCSG00457) works too. |

The Android and iOS releases have English and Japanese. The Vita release is Japanese; the fan translations add English
and Spanish to it (see [Languages and fan translations](#languages-and-fan-translations)). With any release, a
controller works the game the way the Vita release's own buttons do.

With several copies in the game folder, the port uses the first of `vita/`, `android/`, `ios/`;
`--data <folder, .apks or archive>` (or `CR3_DATA`) picks another, or a copy elsewhere.

## Getting started

1. **Download** the file for your system from [the latest release](https://github.com/DuIslingr/CR3-U/releases/latest)
   and unzip it: `CR3-U-windows-x64.zip` (Windows), `CR3-U-linux-x86_64.tar.gz` (Linux: the main, portable download;
   `CR3-U-x86_64.AppImage` is beside it), `CR3-U-macos-universal.zip` (macOS, Apple silicon and Intel),
   `CR3-U-android.apk` (Android) or `CR3-U-ios-unsigned.ipa` (iPhone / iPad).
2. **Start** `cr3view` (`cr3view.exe`, `cr3view.app`, or the AppImage).
3. If it doesn't find a copy of the game, it **asks for one**: pick the file or folder, and the port copies what it
   needs into its game folder (or your profile folder if that can't be written). You can delete or move the original
   afterwards. A Vita dump is decrypted during setup, keeping only Chaos Rings III's files. Over an untranslated Vita
   copy the setup also asks for a fan translation (optional).
4. **Play.**

First-start notes per system:

- **Windows:** if SmartScreen warns about an unsigned program, choose *More info*, *Run anyway*.
- **macOS:** it isn't signed: right-click `cr3view.app` and choose *Open*; on macOS 15 and later, open it once, then
  choose *Open Anyway* in System Settings > Privacy & Security.
- **Linux:** the `.tar.gz` is the main download: unpack it anywhere you can write and run `cr3view` - it's portable,
  its saves in `user/` beside it. The AppImage is there too (`chmod +x` it and run it); its saves go to the per-user
  folder.
- **Android:** install the APK and start it. The first start offers the same setup: pick your `.apks` (or APK and
  asset packs), the `.ipa` or a Vita archive. Folders can't be picked on Android; copy them over USB instead
  ([Your copy](#your-copy)). Updating: v0.3.0 and earlier were each signed with a different key, so coming from one of
  them, uninstall it once first - this deletes the game files and saves you copied in, so keep a copy of them. From
  v0.4.0 on, each release installs over the last.
- **iPhone / iPad:** the `CR3-U-ios-unsigned.ipa` isn't signed: sideload it with AltStore, Sideloadly or the like (they
  sign it with your Apple ID). The first start offers the same setup, with the system's document picker (Files, iCloud
  Drive, a USB drive ...): pick the `.ipa` (or its unpacked `.app`), your `.apks` (or APK and asset packs), or a Vita
  folder or archive. Or copy your files into the app's folder in the Files app ([Your copy](#your-copy)) and choose
  *Look again*. It runs at the display's rate (120 Hz on ProMotion screens; **Options > Graphics > Frame Rate**), fills
  the whole screen (a foldable's inner and cover screens too; built with Xcode 27.1 and the iOS 27.1 SDK, as iOS boxes
  an app built for an older one) and keeps the menus clear of the notch or punch hole (**Options > Graphics > Camera
  Cutout**). With no console, its log is `cr3view.log` in the app's folder.

**Android `.apks` files:** a repacked `.apks` that holds its asset packs compressed has them unpacked once on the first
start, into `assetpacks/` beside it (about **1.3 GB** of free space; that first start takes a while). An `.apks` or
`.xapk` that holds its APKs themselves compressed (as some download sites pack them) has those unpacked once into
`unpacked/` (about **3.7 GB** with the asset packs). Later starts reuse them. A progress window shows while they unpack.

### Your copy

You can also copy your game into the **game folder** yourself; the port finds it when it starts (or when you choose
*Look again* on its "Could not find your copy" box). The game folder is the folder holding `cr3view` (or
`cr3view.exe`, `cr3view.app`, the AppImage). On Android it is `Android/data/local.preservation.chaosrings3/files/`,
reached over USB. On an iPhone or iPad it is the app's own folder: in the Files app *On My iPhone* (or *iPad*) *> Chaos
Rings III*, or in Finder's *Files* tab with the device connected (`ios/`, `android/`, `vita/`, `font/` and
`translation/` are made there on every start, Android's too). It works there as on any system: an `.ipa` copied into
`ios/` is unpacked, a Vita dump or its archive copied into `vita/` is unpacked and decrypted, and a fan translation's
archive in `translation/` is unpacked when the app starts.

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
├── models/       optional: export/, hd/ and addons/ for HD models and add-ons
└── user/         your saves, settings.ini and the log (see Where things are stored)
```

- Any one release folder is enough. With several, the port uses the first of `vita/`, `android/`, `ios/`;
  `--data <folder, .apks or archive>` (or `CR3_DATA`) picks another, or a copy elsewhere.
- A release can sit one or two folders down, as it was unpacked; folder names below `ios/`, `android/` and `vita/`
  don't matter.
- A still-encrypted Vita dump in `vita/` (its `app/`, and `addcont/` for the Prequel Trilogy) is decrypted when it is
  found, on a phone too, once there is room for the decrypted copy. Delete the dump afterwards. A dump packed as
  `.zip`, `.rar`, `.7z` or `.vpk` in `vita/` is unpacked first (once: `vita/.cr3.unpacked` lists those done), then the
  archive can go too.
- The release downloads already contain these folders, each with a `README.txt` saying what goes in it.
- Older layouts still work: `ipad/`, `PCSG00500/`, `PCSG00457/`, `ChaosRings3_FINAL_ENG.app/`, `Payload/` or `data/`
  straight in the game folder.

If nothing is found, the port says where it looked, with *Look again* to search once more after you copy something in.
Every layout, the command-line tools and the environment variables: [docs/GAME_FILES.md](docs/GAME_FILES.md).

## Settings

The title's **Options** (lower right, or O / G), the camp's and a battle's have five tabs: the game's own **Sound**,
**Controls** and **Other**, then CR3-U's **Cheats** and **Graphics**, saved in `settings.ini`. L / R (or Tab, or a tap)
switch tabs. On a desktop the tabs and rows get smaller as the window grows, so more rows fit. **Reset** (the round
button left of Back, or R) puts the open tab back to its defaults. Most settings also have a command-line flag for a
single run ([Command line](#command-line)).

**Sound**

| Setting | Choices |
|---|---|
| The three volume bars | the game's own: music, sound effects and voices |
| Quit Game | desktop only, CR3-U's: asks "Quit the game?" on the game's Yes / No. The title also has a **Quit** button left of Options that asks the same (Esc too; Esc or Back answers No). |

**Controls**

| Setting | Choices |
|---|---|
| Two-Handed / One-Handed | how touch splits the screen with the follow camera - see [Controls](#controls) |

**Other**

| Setting | Choices |
|---|---|
| Resolution | the original's own row (Low, Medium, High); the port's picture settings are on the Graphics tab |
| Language | where the copy has more than one: Japanese, English, and each fan translation (Español) - see [Languages and fan translations](#languages-and-fan-translations) |
| Menu Language | CR3-U's: the port's own text - Auto, English or one of eight translations (`ui_lang=` in `settings.ini`; `CR_UI_LANG=<code>` forces one for a run) |
| Vita/iOS Saves | CR3-U's: Import (on the title's Options only) - see [Saves](#saves) |
| Credits, Copyright Notice | the game's own |

**Graphics** (CR3-U's own)

| Setting | Choices |
|---|---|
| Display | Window, Fullscreen, Borderless (desktop; F11 or Alt+Enter switches for this session) |
| Resolution | Window (the window's own size), 1280 x 720, 1600 x 900, 1920 x 1080, 2560 x 1440, 3200 x 1800, 3840 x 2160 - the frames' size, scaled to the window. A phone or tablet has no Display or Resolution: always its whole screen at its own resolution and shape. |
| Camera Cutout | phones and tablets: **Avoid** (default) keeps the menus and buttons clear of a notch or punch hole, **Ignore** lets them reach the edges; the picture fills the screen either way |
| VSync | On / Off |
| Frame Rate | 30, 60, 120, 144, 165, 240 or Unlimited. The game itself runs at 30 a second; what moves is smoothed between. |
| Renderer | Vulkan (default) or OpenGL; takes effect on the next start (not on Android: OpenGL ES only) |
| Upscaler | Off, FSR 3.1, DLSS (own builds), MetalFX (macOS 13+ / iOS 16+), FSR 4. The 3D scene renders smaller and is upscaled; menus and text stay sharp. One the device can't run shows "(n/a)" with the reason. |
| Upscale Mode | Native AA (DLAA with DLSS), Quality, Balanced, Performance, Ultra Performance |
| Sharpness | 0 to 100 %: FSR's sharpening (DLSS and MetalFX have none) |
| Anti-aliasing | Off, or MSAA 2x / 4x / 8x as the GPU allows (off while an upscaler is on) |
| Anisotropic Filtering | Off, 2x, 4x, 8x, 16x - sharper textures at an angle |
| Texture Filtering | Smooth, or Sharp (square texels up close; only the 3D world - menus and windows stay smooth) |
| Text Outline | Fixed (default: one antialiased outline) or Original (the game's eight offset copies) |
| HD Textures, HD Models | your own replacement textures and models - see [HD textures and HD models](#hd-textures-and-hd-models) |
| Smooth Models | Off, Smooth, Smoother: every 3D model rounded out (4x or 9x triangles), hard edges kept, from the next scene |
| Original Card Art | Gene Index cards 80, 81 and 86 with their original artwork - see [Movies and card artwork](#movies-and-card-artwork) |
| Field Speed, Battle Speed | Off or 2x to 5x - see [Gameplay options](#gameplay-options) |
| Swap ○ and × | which controller button confirms |
| Lock Orientation | phones: keep the current landscape direction |

**FSR 4** (AMD RX 6000 or later, on Linux and Windows) needs AMD's own files, which can't be included. Put these in
`fsr4/` in the game folder (its `README.txt` has the links):

- `amd_fidelityfx_loader_vk.dll` and `amd_fidelityfx_upscaler_vk.dll` from AMD's
  [FSR SDK 2.4](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases/tag/v2.4.0)
  (`Kits/FidelityFX/signedbin/`)
- `amdvkffx64.dll` from the AMD Software: Adrenalin Edition 26.10.1 (or later) driver package
- on Linux also `libffx_vk_linux.so` from [ffx-vk-linux](https://github.com/DuIslingr/ffx-vk-linux), which runs AMD's
  DLLs natively, without Wine

Without them the option shows "(n/a)" with the reason, and FSR 3.1 is used. `CR3_FSR4_DIR` points elsewhere.

**DLSS** isn't in the release builds: NVIDIA's library can't ship with GPL code. You can build it in yourself, for
your own use ([docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)).

With Vulkan the port also keeps `vulkan-pipelines.bin`, the driver's compiled shaders, so later starts and new screens
are smoother (safe to delete; a new GPU or driver starts it afresh).

## Controls

The iPhone and Android releases are touch only, so a finger or the mouse works everywhere. A controller follows the
Vita release's own button code.

**Controller** - buttons are by position: on an Xbox pad ○ is B, × is A, △ is Y and □ is X. ○ confirms, as on the
Vita. To confirm with the bottom button instead, turn on **Options > Graphics > Swap ○ and ×**.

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

**With any release** (iPhone, Android or Vita), the controller follows the Vita release's own button code, on every
screen where the touch releases have nothing to follow too:

- **Field buttons:** △ opens them with a cursor on Camp; the d-pad moves it round, ○ presses, × or △ closes. L swings
  the camera behind you; R cycles the goods in reach, □ uses them.
- **Event choices and Yes / No questions:** a cursor starts on the first option; Up / Down move it, ○ answers, × is No.
- **Battles:** the d-pad moves over the commands, lists and targets (greyed-out ones refuse with a sound); L / R switch
  Items and Gifts; flexible-target commands can switch to the other side. ○ shortens the victory camera and the result
  tally.
- **A lost battle:** Up / Down choose Give Up or Revive, ○ presses.
- **Menus:** L / R switch the gene lab's, options' and Gene Index's tabs, the shop's Buy / Sell, the gifts' and quests'
  categories and the Lucky Box's boxes. The camp, items (the quantity reels), gene change (□ sorts, lock), gene lab,
  gifts, options, Gene Index, premium shop, My Page, the save files, the world select, the VS mode and the lunches all
  have a d-pad cursor.
- **Movies and Vista scenes:** △ pauses and resumes (picture and sound together), □ stops a movie.

Full details, screen by screen, with the original's code references: [docs/CONTROLS.md](docs/CONTROLS.md).

**Keyboard**

| Key | What it does |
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

**Mouse and touch**

- On the field, press and drag to walk (drag further to run); let go without moving to tap - turn a page, check what's
  in front of you.
- With the follow camera the screen is split by **Options > Controls**: **Two-Handed** (the default) walks on the left
  half and turns the camera on the right; **One-Handed** walks on the bottom half and turns on the top.
- With a mouse, the left button walks and the right button held turns the camera anywhere.

## Gameplay options

On the **Graphics** tab:

- **Field Speed** - Off or 2x to 5x: walking the field that many times as fast; scenes, talk and menus keep their pace.
  `--field-speed <n>` for one run.
- **Battle Speed** - Off or 2x to 5x: the battles that many times as fast. `--battle-speed <n>` for one run.

**Cheats** (**Options > Cheats**, before Graphics; CR3-U's own, none of the original's). Every one is off to begin with
and saved in `settings.ini` (`cheat_*=` lines, written only while on); all off, the game plays exactly as without them.
**Reset** on the tab turns them all off. The battle ones are taken at each battle's start and never apply in VS
(colosseum) battles, whose scores and rankings stay fair. `--cheats hp,onehit,...` (hp, mp, onehit, firststrike,
nobattles, money, full, gauge, coop, drops, cheer, exp2 .. exp10) turns them on for a single run.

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

**Add-ons:** new outfits and weapons of your own, sold in the premium shop beside the game's - see
[HD textures and HD models](#hd-textures-and-hd-models).

## Languages and fan translations

**Language** (**Options > Other**): the game's own text comes from your copy, in its languages - English and Japanese
on Android and iOS, Japanese on the Vita, plus any fan translation.

**Fan translations:** over an **unpatched** Vita copy, the
[Chaos Rings III Translation Project](https://gbatemp.net/threads/chaos-rings-iii-translation-project.443742/)'s English
and Joseas's Spanish (with its own font for á, ñ, ¿, ¡) are each a language of their own, both at once too. Put each
one's rePatch folder, or the archive it comes in, into `translation/en/` or `translation/es/` (an archive dropped
straight into `translation/` is unpacked into the right one when the port starts). **Options > Other > Language**
switches between Japanese and the translations while you play, and the choice is kept. A Vita copy with a translation
already patched into it shows that translation as it is. `--patch <rePatch folder>` gives one from elsewhere;
`--language ja|en|fan-en|fan-es` picks the language for a run.

A translation's files work loose too, taken out of its `.psp2.mvgl` archives: its message files (`texts.dat`,
`announcemenuname.dat` ...) straight in `translation/<code>/`, or with the archives' own folders
(`translation/<code>/message/`, `images/`, `script/`, `data/`). Where a folder has both, the loose files are read over
the archives' copies, so a few corrected files can sit beside the whole patch.

**Menu Language** (**Options > Other**): what the port adds - the Options' rows and help lines, the first start's
setup, the Vita and iOS save import - can be shown in English, Japanese, French, German, Spanish, Simplified or Traditional
Chinese, Korean or Russian. *Auto* follows the game text's language; before you pick one, the system's language is
used. The translations are machine translations, not yet reviewed; corrections are welcome
([engine/lang/README.md](engine/lang/README.md) says how, and how to try a `lang/<code>.po` without building).

**Fonts:** the text is drawn in your copy's own font (TB Gothic; the Spanish translation's while it's in use), with a
system CJK font (Noto Sans CJK, Malgun Gothic, Microsoft YaHei; on an iPhone, iPad or Mac Apple SD Gothic Neo and
PingFang, found by name) for the characters it lacks. On an Android phone whose maker ships none of the usual AOSP font
files (Roboto, Noto Sans CJK in `/system/fonts`), the port reads the system's own font lists (`fonts.xml`, Android 15's
`font_fallback.xml`, the product and vendor partitions') and takes its Japanese, then Chinese and Korean fonts, and its
default sans-serif, then any font in the system's font folders; the same stands in for the game's font if that can't be
read. To use your own, put .ttf / .otf / .ttc files in the game folder's `font/`: the first by file name draws the text
in every language (the Spanish translation's too), and the others stand in for the characters it lacks, ahead of the
system's. A file that isn't a font is left out (the log says so); with the folder empty nothing changes.
`--font <file>` and `CR3_FONT` still come first. Its `README.txt` has the details.

## Movies and card artwork

**Movies:** the story's movies play full screen with subtitles in the game's language; tap once for **Skip**, and again
within three seconds to skip. The Vita and Android releases hold them all; the iPad's lacks the story's c04..c11 (the
game downloaded those). Put the ones yours lacks in `movies/` (for example from a Vita copy's `CR3/resources/movie/`);
a movie found nowhere is skipped.

**Original card artwork:** **Options > Graphics > Original Card Art** shows Gene Index cards **80, 81 and 86** with their
original artwork and matching names - Little Red Riding Hood, Aphrodite and Adam - in menus, gene icons and full-screen
views. Stats, rarities and saves don't change. The Vita copy already uses the originals and iOS holds all three; Android
holds two (the option shows **On (2/3)**). For the missing one, copy both card archives from a decrypted Vita or iOS copy
into `artwork/` (`CRDBcard01` and `CRDBcardhd`, `.psp2.mvgl` or `.ios.mvgl`). Details:
[docs/GAME_FILES.md](docs/GAME_FILES.md#original-card-artwork).

## HD textures and HD models

You can make sharper textures and better models from your own copy. Exported textures and models are made from the
game's art: keep them, and anything made from them, for personal use.

**HD textures**

1. `cr3view --export-textures` writes every picture the game draws to `textures/export/` as ordinary upright PNGs.
2. Upscale them into `textures/hd/` with the same file names. `python3 tools/hd_textures.py <game folder>` does it with
   waifu2x and Real-ESRGAN (needs Python 3, NumPy and Pillow; `--help` for options), or use any upscaler or image
   editor.
3. Start the game. With `textures/hd/` present, HD Textures switches on by itself.

A Vita3K texture pack for the Vita release works too: put the `.zip`, `.7z` or `.rar` you downloaded (or its folder)
into `textures/vita3k/` in the game folder and start the game. The first start converts it into `textures/hd/` (a few
minutes, with a progress bar you can cancel) - no Python needed. On a phone, pick the archive in **Options > Graphics >
Vita3K Texture Pack** (see [Vita3K texture packs](docs/HD_ASSETS.md#vita3k-texture-packs)).

Keep each picture's proportions and orientation (one scale both ways, at least the original size, at most 8192 a side).
A replacement that doesn't fit is skipped and the log says why.

**HD models**

1. `cr3view --export-models` writes every model to `models/export/` as glTF (`.glb`) with its skeleton, textures and
   animations (`--no-animations` keeps the files small). Blender imports them directly.
2. Edit it, keeping the armature (bones named `node_<n>...`) and material names (`cr_mat_<n>...`). New textures can be
   packed into the `.glb`.
3. Export as glTF to `models/hd/<model>.glb` (for example `j001b01.glb`) and turn on **Options > Graphics > HD Models**.
   It's used from the next scene.

**Add-ons:** new outfits and weapons of your own, sold in the premium shop beside the game's: a `.glb` made from an
exported model and a small `.ini` manifest (its id, kind, character, name, price) in `models/addons/`.
`cr3tool addons` checks them first.

The full steps, limits and the add-on manifest: [docs/HD_ASSETS.md](docs/HD_ASSETS.md).

## Saves

- **Save slots:** the title's save menu has **12 slots**, three to a page across four pages. The on-screen arrows,
  Left / Right, Page Up / Page Down or L / R change the page; Up / Down pick a slot. Copy and Delete work across pages.
  The game also saves by itself when you enter an area and after battles, into the slot you're playing.
- **New Game Plus** (the port's addition): a cleared save is marked **CLEARED**; open it to choose Continue, New Game
  Plus or Back. New Game Plus asks for an empty slot and starts a new prologue carrying over team level, genes and their
  upgrades, equipment, items, money, collections, names and records. Story flags, quests, VS progress and recruitment
  start over. The original save is kept.
- **Vita and iOS saves:** on the title, open **Options > Other > Vita/iOS Saves > Import** and pick the folder of your decrypted Vita
  saves, or of your iPhone / iPad saves. On Android, which can't pick folders, pick a `.zip`, `.7z` or `.rar` of that folder instead. Existing saves are
  backed up first. Details: [docs/VITA_SAVES.md](docs/VITA_SAVES.md).

## Where things are stored

**Your files** - saves, `settings.ini` and the log - go in `user/` beside the program (Windows' ZIP and the Linux
`.tar.gz`): the port is portable, so the game's folder holds everything and deleting it takes them too. Where that
folder can't be written - the AppImage, the macOS app, a read-only or system install - and on phones, they go to the
per-user folder instead:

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

**Started from [RecompLauncher](https://recomplauncher.com)**, the port keeps everything - your copy as its setup puts it
in place, the saves, `settings.ini`, the log - in the game's `recompdata` folder instead, which the launcher backs up
and moves with the game (the Vulkan cache in its `cache/`). The launcher's data folder wins over the choices above.
Saves made without the launcher stay where they were.

**The log** is `cr3view.log` (the previous start's is `cr3view.prev.log`), in the same folder as your saves; on an
iPhone or iPad it is in the app's folder in Files.

**The game folder** - where your copy, `fsr4/`, `font/`, `translation/`, `movies/`, `artwork/`, `textures/` and
`models/` go - is described in [Your copy](#your-copy).

### Command line

`cr3view --help` lists everything. For the window and graphics, each for one run: `--fullscreen`, `--borderless`,
`--windowed`, `--width` / `--height` (or `--size <w>x<h>`), `--resolution <w>x<h>`, `--fps <n>`,
`--renderer vulkan|opengl`, `--upscaler`, `--quality`, `--sharpness`, `--hd-textures` / `--no-hd-textures`,
`--hd-models`, `--smooth-models 0|2|3`, `--original-art`, and `--set <key>=<value>` for any `settings.ini` setting
(may be given more than once). For play: `--field-speed`, `--battle-speed`, `--cheats <list>` and `--mute`. Your copy:
`--data <copy>` or `--game <copy>`, `--patch <folder>`, `--language ja|en|fan-en|fan-es` and `--font <file>`. Where
your files go: `--portable`, `--per-user` and `--user-dir <folder>`. For launchers, `cr3view --prepare
[--game=<your copy>]` runs the first start's setup without a window, printing `progress <0..1> <text>` lines; its exit
code is 0 when the copy is set up (or already was), 1 when the setup failed, 2 for bad arguments, 3 when it was
cancelled. RecompLauncher's setup step runs it.

## Reporting a problem

Open an [issue](https://github.com/DuIslingr/CR3-U/issues) and say what you did, what you expected and what happened.
Attach `cr3view.log` (and `cr3view.prev.log` if the problem was in the start before) from your
[user folder](#where-things-are-stored), say where in the game it happened and, if you can, add a save from just before
it. Mention which copy of the game you use (Android, iOS or Vita, and how you got the files), your system, GPU and
driver.

**Never attach game files** or your copy of the game.

Before you report, these are known:

- **Android: no sound, missing or broken text:** the asset packs are missing. Give the port the whole `.apks` (or
  `.xapk`), or the `base.apk` together with its `CRDB*.android.mvgl` asset packs - not the `base.apk` alone. A repacked
  `.apks` needs about 1.3 GB free on its first start (more for an `.xapk`); a pack that can't be unpacked is named in a
  message.
- **"No copy found":** the port lists every place it looked. Check the folder names in [Your copy](#your-copy), or give
  the copy with `--data`.
- **Vulkan won't start:** the port falls back to OpenGL by itself; `--renderer opengl` forces it.
- **Menus or pictures look wrong with HD textures:** try with HD Textures off (**Options > Graphics**, or
  `--no-hd-textures`). The log names any replacement it skipped.

## For developers

CR3-U is C++17 on SDL3, with Vulkan and OpenGL renderers and the game's own Squirrel 2 VM; it builds with CMake for all
five systems, and every push is built by CI. Building from source, the tests, the tools, the documents and the
reverse-engineering setup are in **[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)**; the other documents in
[docs/](docs/) cover the technical details.

## Legal

CR3-U is a fan preservation project. It is not affiliated with, endorsed or sponsored by Square Enix or Media.Vision.
*Chaos Rings III* and all related names, characters and game content are their trademarks and copyrights. This
repository contains no game assets; you supply the game yourself.

## License

CR3-U's own work is under the GNU General Public License, version 2 or (at your option) any later version - see
[LICENSE](LICENSE). The macOS and iOS apps are GPL-3.0, because of MoltenVK (bundled in the `.app`, linked into the iOS
app), which is Apache-2.0. Bundled libraries keep their own licences - see [THIRD_PARTY.md](THIRD_PARTY.md).

## Credits

CR3-U stands on a lot of other people's work.

**The base**

- **[CR2-U](https://github.com/DuIslingr/CR2-U)**, the port of *Chaos Rings II* - CR3-U started from its engine and
  platform layers, as the game runs on a later revision of the same engine.
- Its siblings **[CR1:U](https://github.com/DuIslingr/CR1-U)** and **[CRO-U](https://github.com/DuIslingr/CRO-U)** -
  several features came over from CRO-U (the menu languages, loose fan-translation files), and some bundled libraries
  are the copies CR1:U vendors.

**Contributors**

- **[metastigma](https://github.com/metastigma)** - the Text Outline and the smooth menus under Sharp filtering, from
  their fork; asked for the menus in every language; the loose fan-translation files; the Russian wording of the
  options.
- **[Xarishark](https://github.com/Xarishark)** - RecompLauncher support (PR #13): its setup step (`--prepare`), its
  data folder, settings, saves and logs.
- **[alextosaga-png](https://github.com/alextosaga-png)** - the Android build report
  ([#8](https://github.com/DuIslingr/CR3-U/issues/8)), and everyone else who reported a problem in
  [Issues](https://github.com/DuIslingr/CR3-U/issues).

**Fan translations** (read from your own copy of their patches; nothing of theirs is included)

- The **Chaos Rings III Translation Project** (English) and **Joseas** (Spanish).

**Code used or ported** (each under its own licence, see [THIRD_PARTY.md](THIRD_PARTY.md))

- **Squirrel 2.2.4** by Alberto Demichelis - the version the game embeds, which runs its compiled scripts.
- **AMD FidelityFX / FSR SDK 2.4.0** - FSR 3.1.6's GPU passes and the FSR API headers for FSR 4; **ffx-vk-linux** -
  AMD's FSR 4 DLLs on Linux.
- **FAAD2** 2.11.1 (Nero AG and contributors) - the iPad release's AAC music; **stb_vorbis** - the Android release's
  music; **LibAtrac9** by Alex Barney - the Vita release's ATRAC9 music; **vgmstream**'s HE-VAG prediction table - the
  Vita release's sound effects.
- **OpenH264** 2.6.0 by Cisco Systems (its source) - the movies.
- **stb_image** and **stb_image_write** by Sean Barrett - a gene card's pictures and the exported models' pictures;
  **cgltf** by Johannes Kuhlmann - the HD models.
- **SDL 3.5.0**, **zlib**, **libarchive**, **FreeType** - the window, input and sound; compression; the setup's
  archives; the text.
- **Vulkan loader** and **MoltenVK** (Khronos) - Vulkan on macOS and iOS.
- **Vita3K** - the setup's Vita program (SELF) decryption follows its `packages/sce_utils.cpp` (GPL-2.0-or-later). The
  Vita file-system (PFS) decryption is the project's own, written from a description of the format.
- Optional, for your own builds only: NVIDIA's **DLSS SDK**.

**Studied** (nothing of theirs is included)

- The Android 1.1.3 library (whose 64-bit build keeps its function names), the iPhone / iPad 1.2.2 program and the Vita's
  `eboot.bin`, read from the developers' own copies, and reference playthroughs of the original - what the port is
  checked against.

**Tools** - **[Ghidra](https://ghidra-sre.org/)** and LLVM's `llvm-nm` / `llvm-objdump` (reading the original programs),
**Blender** (the HD models' round trip), **waifu2x-ncnn-vulkan** and **Real-ESRGAN** (the HD texture upscaler),
**Python** with NumPy and Pillow.

**Made with AI** - CR3-U was made almost entirely with AI - Claude (Anthropic), through Claude Code - directed, tested
and reviewed by a human.
