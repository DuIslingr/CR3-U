# What CR3-U adds

Everything CR3-U adds on top of the original game, and where to find it. Every addition is an option; the original's
behaviour is the default unless a line says otherwise. CR3-U's own Options tabs are **Cheats** and **Graphics**; it also
adds rows to the game's **Sound** and **Other** tabs. **Reset** (or R) puts the open tab back to its defaults.

## Your copy of the game

- Plays from any one release: Android 1.1.3, iPhone / iPad 1.2.2 or the PlayStation Vita (PCSG00500, or the Prequel
  Trilogy's PCSG00457).
- A first-start setup puts your copy in place: the `.apks` / `.xapk` (or `base.apk` and its asset packs), the `.ipa` or
  its `.app`, a Vita folder or a NoNpDrm dump (decrypted on the spot), on desktops and phones; *Look again* without a
  restart.
- Portable by default: your saves, settings and log in `user/` beside the program (`--portable`, `--per-user`,
  `--user-dir`).
- RecompLauncher support: one-step setup from the launcher (`--prepare --game=<copy>`), and everything kept in its data
  folder.
- The online features work offline; the port never contacts Square Enix's servers.

## Picture

- Vulkan renderer (OpenGL 3.3 / ES 3.0 as well) at any resolution up to 3840 x 2160, windowed, fullscreen or borderless
  (**Options > Graphics > Display, Resolution, Renderer**).
- Frame rates of 30, 60, 120, 144, 165, 240 or unlimited, smoothed between the game's own 30 a second (**Options >
  Graphics > Frame Rate**); the display's rate on iPhone / iPad (120 Hz on ProMotion).
- Upscaling: FSR 3.1, FSR 4 (AMD GPUs, with AMD's files), DLSS (own builds), MetalFX (Apple); its mode and sharpness
  (**Options > Graphics > Upscaler, Upscale Mode, Sharpness**).
- MSAA, anisotropic filtering, sharp or smooth texture filtering (**Options > Graphics**).
- A smooth, one-pass text outline (**Options > Graphics > Text Outline: Fixed**; the default).
- Rounder models (**Options > Graphics > Smooth Models**).
- Phones: the menus kept clear of a camera notch or punch hole (**Options > Graphics > Camera Cutout**), the landscape
  direction held (**Options > Graphics > Lock Orientation**), the whole screen of a foldable.
- HD texture replacements, made from your own copy with `--export-textures` and an upscaler (**Options > Graphics > HD
  Textures**); a Vita3K texture pack - its `.zip`, `.7z` or `.rar` as downloaded - dropped into `textures/vita3k/`, or
  picked in **Options > Graphics** on a phone, is converted into HD textures.
- HD model replacements as glTF 2.0, editable in Blender (**Options > Graphics > HD Models**).
- Gene Index cards 80, 81 and 86 with their original artwork (**Options > Graphics > Original Card Art**).
- A Vulkan pipeline cache for smoother later starts.

## Play

- Field and battle speeds from 2x to 5x (**Options > Graphics > Field Speed, Battle Speed**).
- Controller support following the Vita release's own buttons on every release, with ○ / × swappable (**Options >
  Graphics > Swap ○ and ×**).
- Keyboard and mouse controls; touch on phones and touch screens.
- Cheats, the port's own, never in VS battles (**Options > Cheats**): Infinite HP, Infinite MP, One-Hit Kills, an EXP
  Multiplier, Always First Strike, No Random Battles, Max Money, Full HP/MP Outside Battle, Always Full Break Gauge,
  Always Co-op, Always Drop, Full Cheer.
- New Game Plus from a cleared save (the title's save menu).
- New outfits and weapons of your own in the premium shop (`models/addons/`).
- Quit Game, asking first (**Options > Sound > Quit Game**, and the title's Quit button; desktop).
- Fullscreen for this session with F11 or Alt+Enter (desktop).

## Text and sound

- Fan translations of the Vita release (English, Spanish) as languages of their own, switched while you play (**Options >
  Other > Language**), from a rePatch folder, its archive or loose files (`translation/`).
- The port's own text in nine languages: English, Japanese, French, German, Spanish, Chinese (simplified and
  traditional), Korean and Russian (**Options > Other > Menu Language**).
- Your own font (`font/`), and the system's CJK fonts for characters the game's font lacks.
- Movies the iPad release lacks, from another release (`movies/`).

## Saves

- Vita and iOS save import (**Options > Other > Vita/iOS Saves**, on the title screen), existing saves backed up first.

## Command line

- `--help` lists every flag. Every graphics option has one, and `--set <key>=<value>` sets any `settings.ini` setting for
  one run.
