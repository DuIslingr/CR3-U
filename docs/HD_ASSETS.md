# CR3-U: HD textures, HD models, smooth models, FSR 4 and add-ons

The full reference for the port's optional extras. The README has the short version.

## HD textures

Upscaled textures you make yourself, from your own copy - waifu2x or Real-ESRGAN, drawn in place of
the originals:

1. `cr3view --export-textures` writes every picture the game draws to `<game folder>/textures/export/`
   (`<hash>.png`, upright; the profile folder's `textures/export/` if the game folder can't be written;
   `--export-textures <folder>` elsewhere). Each release exports its own pictures.
2. `python3 tools/hd_textures.py <game folder>` upscales them into `<game folder>/textures/hd/`
   (`<hash>.png`): waifu2x (`waifu2x-ncnn-vulkan` on the PATH, or `--waifu2x <it>`) for the
   lossless and block-compressed pictures, Real-ESRGAN (`--esrgan <the folder with
   realesrgan-ncnn-vulkan and models/>`) for the 16-bit ones - or `--engine waifu2x` for all. It
   needs Python 3 with NumPy and Pillow; `--help` lists the rest (`--scale`, `--noise`, `--only` ...).
3. Start the game: with `textures/hd/` there, HD Textures is on by itself (Options, Graphics, HD Textures switches
   it; `--no-hd-textures` for a run without). One `textures/hd/` can hold every release's.

The exports are ordinary PNGs, so any upscaler or image editor works as well: save the result
under the same name in `textures/hd/`. Keep each picture's shape - one scale across and down, at
least the original's size, up to 8192 a side - and its rows the right way up: a picture that
doesn't fit is left out (the log says which and why) rather than drawn wrong.

`CR3_HD_TEXTURES=<folder>` reads them from elsewhere; the older `hd-textures/` beside the program or in
the profile folder is still read while there is no `textures/hd/`. The `tools/hd_textures.py` is the
same in all four ports. Personal use: the outputs are made from the game's art - keep them out of
anything shared.

### Vita3K texture packs

A texture pack made for the Vita release in Vita3K (`PCSG00500`: `.dds` files named by Vita3K's own
hashes) works in the game. Put the pack into `textures/vita3k/` in the game folder - the `.zip`, `.7z`
or `.rar` you downloaded, as it is, or its `.dds` files unpacked, in folders or not - and start the
game. The first start after that converts it before the title, in a window with a progress bar: a
few minutes for a pack of 4,000 files (about four from a 2.3 GB `.7z`, two from the files unpacked).
The pictures it makes go into `textures/hd/`, and HD Textures switches on. Cancel stops it; the next
start carries on. Once converted, a start doesn't convert it again; a pack changed - an archive or
files added, removed or replaced - is converted again at the next start, and a language with other
pictures too. Several archives, or an archive and loose files, count as one pack. Nothing else is
needed: no Python, no command line, and nothing unpacked to disk. The pack can be deleted afterwards
(the pictures in `textures/hd/` stay).

On a phone - Android 11 and later have no folder you can put the pack in - pick it in the game
instead: **Options > Graphics > Vita3K Texture Pack**, then choose the pack's `.zip`, `.7z` or `.rar`
in the file picker (Downloads, a memory card, a cloud drive). It is copied into `textures/vita3k/`
(a pack picked before is replaced) and converted while you play; the row shows how far it is, and
pressing it again cancels. Once done, the HD textures are on. It needs room for the archive's copy
and the pictures (about 6 GB for that pack). The same row works on a desktop and an iPhone or iPad
(there the Files app's `textures/vita3k/` works too).

`cr3view --convert-vita3k [<pack folder or archive>]` does the same without a window (the pack in
`textures/vita3k/` without one given) and exits: 0 converted (or already), 1 failed (a damaged
archive too), 2 no pack there, 3 cancelled (Ctrl+C). It prints `progress <0..1> <text>` lines, as
`--prepare` does.

Vita3K's names don't carry over, so the pack's pictures are matched to the game's by what they
show. Each picture of the game is compared with the pack's pictures of its shape, boxed down to its
size: the RMS error over premultiplied RGB and alpha, both row orders tried (the pack's is found
from the matches - Chaos Rings III's is top row first). Look-alikes - a portrait's expressions, a
title in two languages - are told apart where they differ from each other; near-empty and flat
pictures, and any picture that two different pack files fit about equally, are left out rather than
guessed. The pack's premultiplied files are divided back out, the Vita's masks (alpha-only) come out
in alpha, and every output keeps its original's shape. `textures/hd/vita3k_pack.csv` lists every
picture and pack file with its match and score, `vita3k_pack.json` the totals (and what was
converted, so an unchanged pack isn't converted again). A later conversion removes the pictures an
earlier one wrote (listed in `vita3k_pack_written.json`) that it no longer writes, unless they were
changed since, and leaves every other picture in `textures/hd/` alone - one of the player's own
under a name a match would take too. A conversion cut short - cancelled, the game closed, the power
gone - leaves no picture it can't tell from one changed since (each written picture's stamp is
recorded first, in `vita3k_pack_written.journal`), and the next start finishes it. One that couldn't
read a picture now (out of memory, a file it wasn't allowed to open) removes nothing on its account
and tries again at the next start. One conversion into a folder runs at a time
(`vita3k_pack.lock`). The phone and tablet releases' English pictures (`images_eng`) are matched
too, so an English game there gets them in HD as well.

For developers, `tools/vita3k_pack.py` is the same matcher in Python (3, with NumPy and Pillow), for
trying other limits: the game's converter makes the same decisions with the tool's defaults, and the
same pictures, to the byte (`--threshold`, `--relative` and the rest are the tool's alone; `--help`):

1. Export the Vita copy's pictures - the same copy, fan translation and all, the pack was made with:
   `cr3view --data <the Vita copy> --export-textures <export folder>`.
2. `python3 tools/vita3k_pack.py <the pack's folder> <export folder> [<out>]`. The default out,
   `hd/` beside the export folder, is the game's for the game folder's `textures/export/`; for an
   export folder elsewhere give `<game folder>/textures/hd` as `<out>` (or point `CR3_HD_TEXTURES` at
   the out folder). Four processes, under 3 GB in all, a few minutes for a pack of 4,000 files.
   `--reuse` decides again with other limits, comparing again only the pack files whose look-alike
   verdicts those limits change. Its output replaces the game's conversion (the next start converts
   again, unless the pack's folder is empty or gone). For output from a version without
   `vita3k_pack_written.json`, start from an empty `<out>`; a second pack into the same folder needs
   its own `--log`.

`CR3_VITA3K_MATCHES=<file>` makes the game write its comparisons as the tool's
`vita3k_pack_matches.jsonl` (one line a pack file), to compare the two.

What a pack can't cover: the text strips Vita3K dumps (16:1 and wider - the port draws its own text)
and pictures of the other language match nothing, and a picture the pack has none for stays the
original. One pack, measured: 4,782 of the game's pictures, 3,986 pack files; 3,106 pictures matched,
none ambiguous; 856 pack files matched nothing (689 of them strips, 145 16 x 16). The game converts it
in about two minutes on 8 threads, 1.6 GB at most; from its `.7z` (solid LZMA2, read front to back
twice, never unpacked), in about three and a half, 2.1 GB at most. Files and pictures identical.

## HD models

Models you make or improve yourself, drawn in place of the game's - more detailed, smoother,
retextured - moving with the game's own skeleton and animations:

1. `cr3view --export-models` writes every figure to `<game folder>/models/export/` as glTF 2.0
   (`<name>.glb`: its skeleton, meshes, materials, pictures and animations; `--export-models <folder>`
   elsewhere; `--no-animations` leaves the animations out - with them a character's file runs to
   hundreds of MB, all of them to about 6 GB). Blender (File, Import, glTF 2.0) opens them as they are.
2. Edit it - sculpt, subdivide, rebuild, re-weight, paint - keeping the armature: its bones are named
   `node_<n>...` and the game finds them by that (a new bone goes with its nearest original parent).
   A material keeps the game's render state by its name `cr_mat_<n>...`; give it a picture of your own
   (PNG or JPEG, any size, packed in the `.glb`) and that picture replaces the figure's.
3. Export it from Blender as glTF 2.0 (`.glb`, the defaults) to `models/hd/<figure>.glb` (`j001b01.glb`
   for the figure `j001b01`). With HD Models on (Options, Graphics; off until you switch it on) it is drawn
   instead of the original from the next scene on.

What it reads: triangles, the first UV set and the second and colour set, four weights a vertex; meshes
on more than 85 joints are split, up to 65535 vertices a mesh; normals, and tangents for normal-mapped
materials, are worked out when missing. The animations in the file are for previewing - the game plays
its own. `cr3tool gltfcheck <release> <figure|all> [file.glb]` checks a round trip (the export loaded
back: every figure lands exactly on the original in every animation). `CR3_HD_MODELS=<folder>` reads
them from elsewhere. Personal use: the exports are the game's models - keep them, and what you make
from them, out of anything shared.

## Smooth models

Options, Graphics, **Smooth Models**: Off, Smooth (4x triangles) or Smoother (9x) - every model in
the world (characters, monsters, stages and props; not the menus) rounded out at load time with PN
triangles, as CR1-U's: the original vertices stay put, edges sharper than 60 degrees stay hard, and
skinning and animation work as before. From the next scene on; kept in settings.ini
(`smooth_models` 0, 2 or 3), `--smooth-models n` for one run.

## FSR 4

The game's own upscaler is AMD's FSR 3.1.6, built from AMD's open source, on every system. On
Linux and Windows with an AMD GPU (RX 6000 series or later) **FSR 4** - AMD's machine-learning
upscaler, FSR Upscaling 4.1.2 - is an Upscaler choice too (Options > Graphics, or `--upscaler fsr4`),
once its files are in `fsr4/` in the game folder. AMD ships FSR 4 for Vulkan only as its own signed
Windows DLLs, whose licence allows them to be passed on in that form under AMD's terms alone, so
they aren't included:

- `amd_fidelityfx_loader_vk.dll` and `amd_fidelityfx_upscaler_vk.dll` from AMD's FSR SDK 2.4
  (`Kits/FidelityFX/signedbin/` in its [release](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases/tag/v2.4.0));
- `amdvkffx64.dll`, FSR 4 itself, from AMD Software: Adrenalin Edition 26.10.1 or later (the Windows
  driver package: `Packages/Drivers/Display/WT6A_INF/B*/` inside the installer). Without it AMD's SDK
  offers only FSR 3.1, and the game says so;
- on Linux, `libffx_vk_linux.so` from [ffx-vk-linux](https://github.com/DuIslingr/ffx-vk-linux) (MIT),
  which maps AMD's DLLs natively - no Wine. Windows loads them as they are.

The log says which FSR AMD's SDK picked (`FSR 4.1.2: AMD's upscaler from ...`). FSR 4 costs about
2 ms a frame at 1440p on an RX 7900 XTX. `CR3_FSR4_DIR` points at the files elsewhere.

## Add-ons: outfits and weapons of your own

New outfits and weapons - beside the game's, not in place of them - sold in the premium shop (the
field's Shop button, or the VS mode's Sp Shop) next to its special ones, worn like any other:

1. Make the model from an export (`cr3view --export-models --no-animations`): an outfit over a
   character's body - `j001b02.glb`, the hero's Worn Hoodie -, a weapon over a weapon -
   `w001_01.glb`, the Chain Sword. Keep the armature (bones `node_<n>...`) and the material names
   (`cr_mat_<n>...`); new pictures, more detail, another shape are all yours. Save it as `.glb`.
2. Beside it in `<game folder>/models/addons/`, a manifest `<anything>.ini`:

   ```ini
   id = 1               # 1 .. 999 - keep it: saves know what you own by it
   kind = outfit        # or weapon
   character = 1        # who wears it (1 the hero)
   name = Night Coat    # (name_ja = for Japanese)
   model = coat.glb
   like = 200083        # the item it's made from - its numbers, icon and body or weapon (default: the character's own)
   price = 30           # in the premium shop...
   currency = coin      # ...in coin, GP or gold (shop = none: not sold)
   hd_models = no       # an outfit's look with HD Models - see below
   ```

3. Start the game: it is in the shop (`cr3tool addons <release> <game folder>/models/addons`
   checks them first - each one's item, name, shop goods and model, as the game takes them).

Add-ons are always sold and worn, their numbers their own. A weapon is always drawn as its own
model; an outfit is made for the character as the game draws it, so while HD Models replaces any
of that character's figures (`models/hd/j001*.glb`) it looks like the item it's made from - as the
game's own armour does, its numbers still the add-on's - unless it says it fits: `hd_models = yes`
(any), or the replaced figures it is made for (`hd_models = j001b01 j001h01`). (`like` an armour
whose body is your replaced one - the hero's b01, the Black Jacket - keeps your model on show.) `CR3_ADDONS=<folder>` reads them from
elsewhere. Personal use, as HD Models: they're made from the game's models.

