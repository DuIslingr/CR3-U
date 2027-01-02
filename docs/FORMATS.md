# Chaos Rings III: file formats

Notes on CR3's data as read so far: where it differs from Chaos Rings II's (whose notes follow,
from CR2-U - the archive, textures, skeletons, Edge animations, materials and messages are the same
formats). "iOS" is 1.2.2 (`ChaosRings3_FINAL_ENG.app`), "Android" 1.1.3
(`com.square_enix.chaosrings3gp`), "Vita" PCSG00500 (and the Prequel Trilogy's PCSG00457, whose
`CR3/resources` hold the same files).

## The releases

| | iOS 1.2.2 | Android 1.1.3 | Vita PCSG00500 |
|---|---|---|---|
| archives | 167 `CRDB*.ios.mvgl` in the `.app` (41,940 names) | `assets/main.10007.android.mvgl` in the APK (stored, read in place) + the asset packs' `CRDBbgm` / `CRDBvoice` / `CRDBse` / `CRDBmov.android.mvgl` (44,274 names, none twice) | 236 `CR3/resources/**/CRDB*.psp2.mvgl`: `bgm/`, `se/`, `voice/{c,j,m,q,s0..s4}/` (48,977 names) |
| loose | `c01.mp4` .. (c04..c11 missing: an on-demand download), `c01_en.srt`, `c01_jp.srt`, `F0001.bin` (font) | `assets/F0001.bin`, `F0002.bin` (fonts) | `movie/c01.mp4` .., `movie/c01_jp.srt`, `font/TBGB_0KP.TTC` |
| code | arm64 Mach-O, decrypted (cryptid 0), 604 symbols | `lib/arm64-v8a/libcrx.so`: 45,177 exported names | `eboot.bin`: fake-signed SELF (Thumb-2, at 0x81000000); PCSG00457's `CR3.self` is still NPDRM-encrypted |
| scripts | `script\*.nut` (32-bit) and `script64\*.nut` (64-bit), 194 each | the same | `script\*.nut` |
| geom | version 0x64 | 0x64 | 0x50 |
| music | `CRDBbgm_mNN`: `sound\mNN.snd` = MP4 / AAC | `CRDBbgm`: `sound\mNN.snd` = Ogg Vorbis | `bgm/CRDBbgm_mNN`: `sound\mNN.snd1` (SXDF) + `.snd2` (SXDS) |
| effects | `sound\*.sndl` / `.sndm` / `.snds`: raw 16-bit PCM | the same | `sound\*.snd3` (SXDF) |
| voices | `sound\*.snd` MP4 / AAC (s000..s180 only) | Ogg Vorbis | `.snd1` + `.snd2` |
| tables | `data\*.mbe` (EXPA / CHNK), `data\*.bson`, `data\*.csv`, `data\*.json` | the same | the same |

A name in several of a release's archives is the same file almost always, not quite (it differs for
125 of iOS's 2,433 such names and 39 of Vita's 2,189; Android has none): `CRDBboot` holds the title's
own maps under the names of the areas t0209, d0304, d0405 and d0704 - iOS's t0209 at a tenth of the area's
size, Vita's without its ground - and other copies of some of the menus' figures. The game takes the first archive that has the name, looked through
by name backwards, `CRDBui01` and `CRDBmap_tNN` before `CRDBboot`, the main `CRDB` last
(`Cr3ResourceManager::ResolveDBName`, iOS `0x1000e6698`, Vita `0x8128d8c2`; the list sorted at iOS
`0x1000e7dac`), and so does `Database`. A translation's archives stand in for the release's of their
names: a map in its `CRDBboot` isn't put over the area's own file. The title asks for its four by the
archive's name (`LoadFigure` / `LoadAnimator(name, 0, "CRDBboot")`, iOS `0x100173c30`, Vita `0x810c224e`),
its cameras `f0000title01` .. `06` by their own alone: `Database` finds `CRDBboot/<name>` so.

A NoNpDrm Vita dump is still PFS-encrypted (`sce_pfs/`, no `MDB1` at the archives' start): it must be
installed (Vita3K decrypts it on install) before it can be read.

## Messages (`message\*.dat`)

As CR2's, but two languages: a record is `(strings - records) / count` bytes - CR3's 8 (slot 0
Japanese, 1 English), CR2's 0x20 (8 languages). iOS and Android have both. The Vita's slot 1 holds
short placeholders, not a translation.

Placeholders: the message windows run each line and the speaker's name through
utils::FilterMessage, which replaces `{name}`, `{team}`, `{pet}` and `{food}` with the save's
entered names and `{goldkey}` with a count (`{name}`: 1,165 in slot 0, 1,088 in slot 1). Before
any entry, GameMain::SM_Startup's utils::SetDefaultName / SetDefaultTeamName set "プレイヤー" and
"ケイオスチーム" - in every release and language (iOS's the same bytes); the pet and food start
empty. ShowInputDialog(kind) starts its dialog with the current value (0 name, 1 team, 3 pet, else
food). The other `{...}` (`{target}`, `{gold}`, `{item_cnt}`, ...) are the menus' own.

The window's commands as CR3's EvtWindowPage / EvtWindow::UpdatePage read them (CR2's, but for
`\w`'s unit): `\w<n>` pauses the typing n/30 s (its count against the time x 30) and goes on by
itself, `\@` pauses till a tap (ReadPage adds one to each page's end, so a page always waits - but
for `\*`'s), `\*` ends the message once its last page is typed, without a tap or cursor, `\m` turns
fast-forward off for it. Across the 2,823 files: 1,770 `\*`, 1,294 `\@`, 42 `\w` (35 .. 100).

### The fan translation

The Chaos Rings III Translation Project's patch (`rePatch/PCSG00500/CR3/resources`) replaces whole
files: `CRDB.psp2.mvgl` (2,818 message files with the iOS English in slot **0**, re-wrapped with
`\r` / spaces for the Vita's font; 13 `data\*.mbe`; 20 scripts), `CRDBadv01` / `CRDBboot` /
`CRDBeff01` / `CRDBui01.psp2.mvgl` (289 textures, 4 announcement texts) and `movie/c01..c11_jp.srt`.
CR3-U opens it as an overlay over an unpatched copy (`Database::addOverlay`): those files are read
from it only while the language is "English (fan translation)". Whether a copy has it installed
already: slot 0 of `message\texts.dat` mostly ASCII.

## Textures

As CR2's; the iOS release adds PVR v3 files with PVRTC 4bpp (pixel format 2 / 3) besides its PVR v2
ones. Android: PVR v3 (ETC1, RGBA8888, ...); Vita: GXT.

## Figures (`.geom`)

Version 0x50 (the Vita) is CR2's layout, with two changes: the materials' texture entries hold an
**index** into a table of texture names (header +0x4c, 0x20 bytes a name, +0x12 u16 their bytes)
where CR2's held the name; and meshes may be **triangle lists** (primitive 1; 0 a strip).

Version 0x64 (iOS, Android: the 64-bit builds) is the same data with 8-byte offsets:

| Header | 0x50 | 0x64 |
|---|---|---|
| meshes | +0x30 u32 | +0x30 u64 |
| materials | +0x34 | +0x38 |
| lights | +0x38 | +0x40 |
| cameras | +0x3c | +0x48 |
| inverse binds (3x4) | +0x40 | +0x50 |
| texture names | +0x4c (bytes +0x12 u16) | +0x60 (bytes +0x10 u32) |

| Mesh record | 0x50 (0x54 bytes) | 0x64 (0x68 bytes) |
|---|---|---|
| vertices, indices, palette, -, attributes | +0x24, +0x28, +0x2c, +0x30, +0x34 (u32) | +0x00, +0x08, +0x10, +0x18, +0x20 (u64) |
| palette count .. +0x23 (attributes, stride, index type, primitive, hash, material, vertices, indices) | +0x00 | +0x28 |
| bounding sphere: centre, half extents, radius | +0x38, +0x44, +0x50 | +0x50, +0x5c, +0x4c |

Primitives: GL 5 strip / 4 list (iOS, Android), 0 strip / 1 list (Vita). A material entry is
0x14 bytes (id, kind, -, 0xff, 16 bytes of value) in 0x50 and 0x18 in 0x64 (the 16-byte value
first, then id, kind, -, 0xff, 4 bytes padding). (`MVGL::Draw::Figure::Build` at 0xa7f370 in
`libcrx.so` relocates the eight header offsets when the version is 100.)

## Animations (`.anim`, EA04)

Byte for byte the Vita's, but in the 64-bit builds the header's offsets sit one word earlier:
frame sets' DMA list, set info, constant R / T / S / user at +0x30 .. +0x44 (the Vita's +0x34 ..
+0x48), the packed flag at +0x48 (+0x4c). Nothing in the file marks which: the release decides
(`gWideAnimations`), and 13 of the iOS release's are the 32-bit form (the reader tries the other
when one fails). Skeletons (ES02) are identical.

## Skeletons: scale compensation

A link's 0x8000 (the parent field's top bit) marks scale compensation - the parent's own scale
undone for the child's rotation (Maya's segment scale compensate); without it a child inherits its
parent's scale. CR2-U had it the other way, unseen until CR3's effects: `ee101aura01` hangs its
globe on children of a 0.183-scaled root, small in the priestess's hands only this way round.
The code agrees: MVGL::Draw::Figure::Pose takes a figure with animations (its blend tree's leaves,
+0x1e2) through edgeAnimLocalJointsToWorldJoints, which divides by the parent's local scale where
the flag is SET (and the parent isn't a root); one without goes through
edgeAnimLocalJointsToWorldMatrices3x4, which does it where the flag is CLEAR (roots too, by the
root transform's scale). Every skeleton with a joint under a scaled parent - 595 here, 70 in CR2 -
has animations, so Skeleton::world reads it the animated way (CR2-U now too).

## Render states

The materials' render states (kind 100) follow MVGL's shader-parameter table, which grew: CR3's
ids start at 0xa0 (CR2's 0x78) - 0xa0 alpha_func, 0xa1 alpha_test_enable, 0xa2 blend_func, 0xa3
blend_equation, 0xa4 blend_enable, 0xa5 cull_face, 0xa6 cull_face_enable, 0xa7 depth_func, 0xa8
depth_mask, 0xa9 depth_test_enable, ... 0xb0 stencil_test_enable (the names' table at 0x111f424 in
`libcrx.so`, 0x5c bytes an entry; the parameters' at 0x111fa40, 0x38 bytes, ColorSampler 0x32 as
before). The Vita's figures (geom version 0x50) keep CR2's numbering, 0x78..; read, they are moved
up by 0x28 to the one numbering. blend_equation is applied (GL's glBlendEquation, Vulkan's blend op
in the pipeline key): 271 materials of 166 effects - `be001hit..`, `be201hit..`, `ee002warp..`, the
awakenings' and others, 110 battle, 49 event, 7 field ones - blend REVERSE_SUBTRACT (0x800b), their
dark parts taken off the frame. None of the 4,842 models uses polygon offset, a colour mask or the
stencil (0xaa .. 0xb0).

## Event scenes

As CR2's: `<event>.geom` (locators), `<event>_camera`, `<event>_light`. New in CR3:
- the camera's field of view is animated: a user channel of the camera figure bound to the camera's
  own hash (MVGL::Draw::Camera +0x258) carries it in degrees (the prologue zooms 20.9 -> 35.5)
- motions: `EvtScene.LoadMotion(model, name)` loads `<figure>_<name>` (a body / head model's
  `<figure>b01_` / `h01_`; CrxModel::LoadAnimation), `SetMotion(model, loop)` /
  `SetBlendMotion(model, loop, frames)` play it; the face's the same in slot 1
- draw layers (`SetModelLayer`) and full-screen colour sprites between them (`CreateSprite`,
  `SetSpriteLayer`, `SetSpriteColor`, `SetSpriteAlpha`, `SetSpriteAlphaAnimation`)
- timing: 30 frames a second, not CR2's 20. The scene's animations are 30 Hz (the ship's camera:
  2,001 frames, 66.7 s) and the scripts' frame numbers (`vCameraMove(0, 185)`, `vMove_`) count
  them; `WaitFrame(n)` waits n / 30 s of elapsed time (WaitProcessor::StartWait / ProcessWait),
  whatever the display's rate. Text types one character per drawn frame
  (ProvisionalMenuText::Step, speed 1 from EvtWindow::ShowMessage) at the game's 60 fps target
  (nothing calls SetTargetFPS). With this the ship event (`s000_d01_00301_evt`) matches the
  playthrough shot for shot, offset by its start.
- the map: an event's caller names it - `X()` calls `SetVistaEvent("X_evt", "<map>")`
  (Cr3System.SetVistaFuncName / SetVistaMapName); "" or "null" none. An event can hand over at
  its end the same way (the prologue's `s000_t01_00101_evt` to `s000_t01_00103_evt` in `e0003f`).
- a second map (VistaMain): `VistaEvent.LoadSecondMap(name)` builds it (not for "" / "null");
  `ChangeMap()` flips which is drawn (OnDraw: the first while unflipped, the second while
  flipped). `s000_t01_00103_evt` loads "" and flips: no map at all, the scene's own sky
  (`t0100star01` / `03`) showing.

## The title (CR3)

GameMain boots BootCheck (mode 0x13), then TitleMain (5): its interface 0xd is TitleMenuMain -
the logos (LogoMenu: `ttlLogoIncMenu`), then the title (CreateTitleMenu: TitleMenu, `ttlLogoMenu`
- the logo, `textTouch` "Tap to play", `textInfo` the copyright - at `ttlLogoPositon`'s
`call_ttlLogoMenu_fit0`, its own animation looping; music 33), behind it Fld2CameraDemo's reel: six
shots (a table in the executable: seconds, map, camera, the fade in / out colour - 0 black, 1
white, -1 none) of `t0209f`, `d0304f`, `d0704f`, `d0405f` through the camera figures
`f0000title01`..`06`, each played from its start, fading over half a second. A tap (SE `com_001`)
ends it; with saves it goes on to the save files (SaveFileMenu, `ttlData*`), the news, the mode
select (ModeSelectMenu: `ttlModeMain` / `VS` / `Back`) and a yes / no; a first game goes through
white into the prologue - TitleMain loads the save, runs `t01`'s `Login`, and the new game's first
vista is `s000_t01_00101_evt`. From there the events hand over (SetVistaEvent - a name's second
part its script: `s000_d01_00301_evt` is d01's) through `00103`, `00201` (the opening) and the ship
(`s000_d01_00301_evt`), whose SetVistaToField returns to the field of its map: `d0101`. A vista
left from a field goes back to that field (Fld2Main::SM_Init: Cr3FieldData, as Fld2SaveData kept it -
only a pop point or a map jump changes it), whatever map the vista used: quest 76's last scene is
in e0007f but the field it returns to is d1008, whose evt000 then announces the quest.

The save files (TitleMenuMain 3, CreateSaveFileMenu - SaveFileMenu, after every tap - the port has
no news there: an online page): twelve files in four pages of three over the reel - `ttlDataPositon` on its `_in`; at
`call_ttlDataFile` `ttlDataSave01`..`03` (frame 1 the one picked, `ttlDataOk` on it - frame 1 a
copy's source, 2 where to -; 0 a file, 2 none, its own art "NEW GAME"), their `ttlDataTxt` ("File
%02d" 0x312 at `typeM_L01`, 0x2c7 at L02, the play time `%4d:%02d` at R03, the hero's name at C04,
size 0x18 for the header/time, 0x20 for the hero’s name; `ttlDataStar_fr00` the stars), `ttlDataCopy` and `ttlDatadelete` (frame 1 while
theirs); at `call_ttlDataParty` the picked file's chapter (`ttlDataTitle01`..`05` at
`call_ttlDataTitle`, that frame) and its party's three (VsModeCharaPanel at
`call_VsMainParty_01`..`03`: the gene's CardModel, 4.6 x, at `call_VsMainPC` - the face `VsMainPC`
at `call_GeneCard`, the names the other way round -, the gene's level, the character's most HP and
its MP). The header 0x26 with the picked file's coins and ML, its line 0x311 (0x309 / 0x30a copying,
0x30c deleting); the footer the file's team level and name, the back - the title again. The chapter
and stars: MbSaveFileInfo (a table in the executable, 34 rows: id, flag, chapter, stars) - flags
701 .. 733 the chapters 0 .. 32 (stars 0 for 701 .. 709, 1 to 717, 2 to 722, 3 to 732, 4), 6458
five. Tapped, a file is picked (`com_002`); again, asked (0x308 `{number}`), yes - played
(`utils::LoadData(n)`: none there, a new game in it, saved there - CR3-U's `save<n>.txt`). Copy: a
file, then an empty one (0x30b; `com_011`); Delete: a file (0x30d, then 0x30e; `com_012`). The
names entered (hero, team, pet, food) are the game's - CrxGameData's, saved with it (`cr3name`
lines). The original three panel figures are reused per page, with actual slot numbers
01–12. Native option arrows, Left/Right, Page Up/Page Down and controller L/R change
pages; Up/Down crosses page boundaries. Copy, Delete, and the loaded game use global
slot numbers. `--input save:<1..12>` / `next` / `prev` / `copy` / `delete` / `yes` /
`no` / `back` (`up` / `down` / `enter` for keyboard checks); a script going on past
`title:tap` without them plays file 1.

`SaveFilePanel::Deactivate` / `Activate` (Vita `8123a1d4` / `8123a276`, iOS
`100189698` / `1001895dc`) choose pattern 2 for an empty idle slot, pattern 0 for an
existing idle save, and pattern 1 when selected. Empty idle slots hide the generated
text: the silver panel already includes its centered file number and NEW GAME.
For slots 4–12 the port reuses that native art, replacing only the baked number’s
UV region with a blank silver strip and drawing the actual slot number. It composes
the translucent panel once, including its original alpha mask.
`SaveFileText::Set` (iOS `1001e6994`, Vita `8123adda`) uses ProvisionalMenuText type 1:
white text with an eight-direction black outline. The port uses that style for the
slot label, play time and character name instead of dark text on the blue panels.

The prologue's story on (part 1 of the reference, 354 - 712 s): d0102's event box `evt101_00`
(flag 2001 on, 2002 off: sets 2002) plays `s000_d01_00401_evt` - the first battle, then
`00601_evt`; SetVistaToField (Cr3System.SetComeFromVistaToField: Cr3FieldData +0x10 = 2) puts the
player back where it stepped in (Fld2Main::ChangeArea: come-from 1, 2 or -2 - the position and
rotation Fld2SaveData kept, Cr3FieldData +0x20 / +0x30), and d01's `evt000` shows the area's
name (flag 1007), the controls and mini-map tutorials once (flags 71, 106) and, with 2002 on, the
HP / MP one (100). d0103's `evt201_00` (2012) is the Heterocera battle (551); d0104's `evt102_00`
sets 2003 and plays `00701_evt` - the spider, battle 2 -; entering d0105 then (`00901_set`: 2003 on,
2004 off, area 4) plays `00901_evt`, clears 5051 and goes on through `s000_t01_01001_evt` (e0019f),
`01101_evt` (e0009f) and `s001_t02_00101_evt` (t0201f) to the town's field, t0201. An event's model
that is a parts model (the heroes' j00N: no `j001.geom`) is its body and head `j001h01`, each
posed by its own animation of the event's suffix (`j001b01_s001_t02_00101_03`). The body is the
character's armour's (CrxModel::GetBodyModelNo: Armor +0x30, `%sb%02d`; b01 without one). The
starting kits are the scripts': test_equip.i's `PartyEquip(chr)` (once each, flags 1021 - 1025)
gives and puts on (Cr3System.ItemSet = utils::SetItem(item, character): 1xxxxx the weapon slot,
2xxxxx armour, 3xxxxx accessory; ItemGetAndSet the item given first) a gene, weapon, armour and
accessory - char_para's +0x10 / +0x14 / +0x18 for all but j001, whose armour is 83, not the row's
1 (the Black Jacket, b01): 83 is body 2, the white vest the reference shows, its numbers the
jacket's. `s001_t02_00101_evt` runs `PartyEquip(1)` first thing; the prologue before it (the battles
are the hooded guest's, char 6) shows j001 in his new save's - an iPhone's from the server
(resetPlayer / loadPlayer), the Vita's built on the device (DBEmu stands in for the server;
CrxGameData::Init leaves every slot empty) -, so the port gives him 83 from the start, as the
reference. DBSystem::SM_SkipVSTuto (the VS tutorial skipped) sets the same kits for 1 - 3. A
costume body (j001b02: b01's 31 joints and a DirLamp01) moves by the b01 body's animations over its
first joints.
`cr3view --input box:<event box>` puts the player in an area's box (tests); `--walk x,y,s` in a
CR3 area walks for those seconds only.

English textures: GameSystem::InitLang adds the texture folder `images_eng` for any language but
Japanese, looked in before `images` - 314 of the interface's, the title's "Tap to play" among them.

`cr3view --title` (no arguments: the same) plays it; `--time t --tap --run s` for captures.

## Fields (CR3)

Fld2, not CR2's painted FldMap: every area is 3D. Fld2TaskMap::CreateArea(n) takes its name from
a table of 12-byte names in the executable (`t0101` first: 41 towns, then `d0101` at 41 ...; 463
in all, 0x5e.. and 0x153.. the random floors) and builds `<area>c` (not drawn: its
joints - `defaultPos` where the player starts - and `<area>c.phys`, the walls and floors; bodies
named `...camhit` are the camera's alone), `<area>f` (the field, its animation looped), `<area>s`
(0.01 above it) and `<area>m1` (if there is one) - drawn f, s, m1 (OnDraw's passes 6-8, 8, 10).
The lights are `<area>f`'s (Fld2TaskMap::EntryLight: the f model's figure - a random floor's, the
piece named so -; Fld2CameraBase::SetLight's shadow light falls back to `<area>c`'s): `<area>c`
has none in the village, and an area that kept the scene before's would be fogged in its colour.

The player (Fld2TaskPlayer::CreatePlayer): a Fld2CharaNameTbl model - `j001`..`j005` (the heroes:
body `j<NNN>b01` + head, motions `j<NNN>b01_<motion>`) or `c101` (`c101_<motion>`) - in the towns
always j001 (areas below 41). Motions (Fld2AnimeNameTbl): `fn01` idle, `ff01` walk (SM_Walk's motion 2), `ff02` run (SM_Run's 3),
`fn02`, `ff03`, `fg31`, `fh01`..`fh07`, `fr01`..`fr03`; switched with a 1/6 s blend. Moving
(SM_Walk / SM_Run): the stick's direction in the camera's frame at 1.2 (walk) or 4.8 (run) a
second as far as it's pushed, a sphere of 0.2 (CreateGhost; Fld2CharaCtrl::Setup 0.1 the step,
SetMaxSlope 45 degrees).

Walking by touch (Fld2TaskTouch, Fld2TaskPlayer::CalcPlayerMoveDir): the finger's offset from where
it touched, as fractions of the screen's width and height (x 0.01), its length under 0.0002
standing, under 0.0005 walking, else running - 2% and 5% of the screen -, turned by the camera; let
go without having moved, a tap. Fld2Controller shows it once the finger moves or after half a
second: `feConMove01` where it touched, `feConMove03` at the finger (128 of the 960 at most - its
view 200 pixels a unit), `feConMove02` halfway (Options > Graphics > Touch Pad Size: smaller, CR3-U's). `cr3view --input drag:<x0>/<y0>/<x1>/<y1>` (screen
fractions), `drag:end`.

The camera (Fld2CameraGom, MVGL's default 45 degrees, near 0.1, far 5000): it looks at the player
1.2 up; a spring holds it 3 away (accelerating 0.005 a 1/60 s step, braking to stop there), 0.5
above that point and never nearer than 2 across; the view pitched 0.3 rad (at least 3 sin 0.3 up)
and turned by the player's own turning; moving 30..150 degrees across the view, it swings round
behind the player at (1 - angle / 180) x 1.5 x 60 degrees a second (GomRotate); a tap swings it
behind over 0.3 s (GomBehind).

Fld2TaskCamera::SetupCamera picks the camera by the map table's int after the name: 0 rail (23
maps: the village, Sky Front), 1 Gom, 2 ortho, 3 look-down (28), 4 script, 5 toy.
`data\fieldcamerald.mbe`'s FieldCameraLD rows (index, the dungeon - a town tNN's N - 1 -, the
area from 1, x, y, z) give an offset: the look-down camera (Fld2CameraLookDown) has its eye at the
player plus that and looks at him 1.2 up, each followed at 4 a second once 0.3 off, never turned;
the rail camera (Fld2CameraRail) looks at the player plus it ((0, 1.2, 0) in the village). Its eye
runs on `<area>_cam`'s paths: each `cameraN` and `cameraN_aim` joint sampled at every 30th of a
second of the animation (its frames its length x 30, less 0.1), a group a path pair. Each 30th
(SearchBestPath2) the aim path's two neighbouring points nearest the look-at point (their
distances summed) and the nearest point between them give a frame, and the eye is the camera
path there (RailAction), eased 2.5 frames a step when that would move it more than 1. It starts on
the group with the aim point nearest the player (StartCameraGroup); walking into a
`cam_boxAA_BB` box (0.05 of its joint's scale each way) changes to group AA, blended over 0.3 s
from where the eye was (CallbackCollisionEvent).

PHYS (`.phys`) in the 64-bit builds: the counts as before (bodies, shapes, surface names at 8),
then u64 offsets from 0x18 - bodies (0x38, right after the header; 0x4c bytes each as before),
shapes (a u64 each), names (64 bytes each) and the scene's name. A mesh: kind 2, its vertex and
triangle counts at +8 / +0xc, its bounds, then u64 offsets to its triangles (3 u32), vertices (3
floats) and two u16s a triangle - its surface, and 1 on camhit bodies.

Entering an area runs its script's `evt000` (the area's first three letters: d0101's d01): the
gimmicks, the music, the map name (EvtIntroduction - MapNameMenu: `feNameMenu` at
`feNamePosition`'s `call_feNameMenu_fit3`, its `_in` animator 0..0.967 s in, 2 s held, on to 1.333 s
out; `feNameList_fr00` the dungeon's name at frame n and six `feNameNum_fr00` digits - the level's
range, (lv - 1) x 10 + 1 to lv x 10 - each turned 30 degrees about z; faded in over 0.667 s, out
over 0.1), then the tutorials (InterfaceWindow.CreateTutorialMenuNum(n): TutorialMenu -
`ttlMnlMenu` at `ttlMnlPositon`'s `call_ttlMnlMenu_fit8`, announcement n of
`message\AnnounceTutorialTxt.dat` at `typeM_L01`..`L04` (30, white, left), paged as a window's;
SetPictureTutorialMenu(id): `ttlMnlImg_fr00` at `call_ttlMnlImg_fr00` with `tuto_ss<(id - 1) / 8 +
1>`, frame (id - 1) % 8; EndCheckTutorialMenu true once read). The player stays where the area put
him after a vista (Fld2Main::Setup moves him only coming from a battle or a pop point: the field's
saved place, Fld2SaveData's, as he left it). The camera stops at the first wall from the target
(CheckCollision: camhit bodies alone where there are some within 20 below the target, else the walls
too), raised by 2 - d within 2 across and the player drawn at 0.3 within 1.

Gimmicks (Fld2TaskGimmick::SetGimmick, by `<area>p`'s joint names `ragdoll_<kind>..`): `ac`,
`ldr` (ladders), `krock`, `tbox` / `kbox` / `gbox` (boxes), `fswc` / `bswc` (switches), `blk`
(blocks), `jem`, `cobj` (check objects, 10), `door` (11), `fmove` (12), `cam` (18), `minimap` (22),
`j` / `c` / `m` (people, 13), `evt` (event boxes, 14), `vc` (20), `adv_` (21). An event box
(Fld2Event::Create) is a box the joint's scale x 0.05 each way at it; the player's gimmick ghost
(CreateGhost's second: a sphere of 1.0) touching it queues its function (`ragdoll_evt103_00`:
`evt103_00`) - Fld2TaskGimmick::SetNextEvent, run as the area script's. A check object (cobj) is
the door itself, its function on a tap while the "!" shows: `cobj_00` is `DoorJump("fe_040",
"d0102_p1")` - SetPopPoint, the fade out; the field then changes area to the pop point's (its
first five letters) at that joint of `<map>p`. CR3-U takes "near" as within 1.3 + the box across
(an approximation of the ghost against the box: the walls stop the player short of it). Leaving
for a vista (an event box's `s000_d01_00401`, ...) keeps the player's place (Fld2SaveData) for the
return. The ship (d01): d0101 -> d0102 (`evt101_00`) -> d0103 (`evt201_00`: BattleIn 551, two
Heterocera) -> d0104 (`evt102_00`, `evt202_00`: BattleIn 552) -> d0105. The story's first battle is
earlier, the vista `s000_d01_00401_evt`'s (d0102f) BattleIn2 of coupling 1 - see "Battles (CR3)".

`cr3view --area <area> [--player <model>]` walks one (WASD / the stick, Shift a walk; Q / E turn
the camera, R / V tilt it); `--walk x,y,s --run s` for captures.

### Saving and carrying on (CR3)

The field's feBtnSave (Fld2TabMenu tab 3 - SE 0x16d, the UI hidden while it saves):
Fld2SaveData(-2) keeps the dungeon, the area, the player's place and turn in Cr3FieldData, and
DBSystem::Sync writes the game's data. The title (TitleMain) loads it - CrxGameData::Load, t01's
`Login` - and goes on to the field where it was (Fld2Main::SM_FirstEvent: `evt000`); with no game
yet, the prologue. The game also syncs - so saves - by
itself: entering a field and changing areas (Fld2Main::SM_Init / SM_ChangeArea / SM_TownMove), after
a battle (BattleSession::SM_Sync), and at the scripts' Cr3System.Sync / Sync2 / SavePoint
(utils::Sync, SavePoint::SM_Sync). CR3-U writes its own save, `save<n>.txt` (the selected slot, 1–12) in the profile folder
(GameState::save with the area and place), on the Save button and - in a game played from the
title - at those points, once the area's script is done and the field idle; a tap on the title
resumes it, else starts a new game. `cr3view` with nothing asked for opens the title (the release's launch).

### A new game, the ways between areas, SetPopPoint2 (CR3)

A new game starts where TitleMain puts Cr3FieldData (0x700000000: t01, area 7 - t0108); its
`evt000` sets the story's first flags (s000_t01_00101_set) and calls the prologue. A vista handing
over by name alone (BranchAfterVista: SetVistaEvent's function) runs in the area script its name
says (s000_t01_00103_evt: t01). A town's areas join by area-change volumes: ragdoll_ac_<pop point>
in `<area>p`, its trigger body (a mesh) of that name in `<area>p.phys` (Fld2AreaChange::Create);
walked into, the field changes to the pop point's area with the player on its joint
(Fld2AreaChange::CollisionEventF, Fld2Main::SM_ChangeArea). Cr3System.SetPopPoint2 keeps a pop
point without reserving a change (Fld2SetPopPoint2); the field's next entry takes it first -
SM_Init (a vista's end with SetComeFromVistaToField: the prologue's t0201_p3), SM_ChangeArea (over
a volume's own point) - and clears it. An area's `evt000` that sets the next scene up and never
waits (t0104's s111_t01_00301_set: SetVistaFuncName, then ppJump2) is over at once, and what it
reserved still goes next (SM_FirstEvent, then BranchAfterEvent): the vista, then the pop point.
Cr3System.CheckVistaEvent (Fld2CheckVistaEvent: SetVistaFuncName's or SetVistaFuncName2's reserve,
work bytes 3 / 0x11) ends a dungeon's evt000 after its story set-ups: the music, people, map name
and quest checks (MainQuestClear_ID11 - quest_complete) wait for its return from the vista, so a
lost story battle (evt002, EventBattleLose) never clears the quest; CheckLunchEvent the meal's.
Vista motions: EvtScene.SetMotionTime(model, frame) puts the motion at that frame (CrxModel::
SetAnimationTime, 30 a second), SetMotionLoopPoint(model, start, end) loops it between those frames
(Animator +0x78 / +0x7c) until ResetMotionLoopPoint or the next SetMotion. Cr3Fade.BackFadeIn/Out
(and the 2s, from % to %) fade InterfaceMain's back fade window - CR3-U draws it under the windows,
before the fade. Tests: `CR3_STUBS=1` prints each not-bound native's first call; `wait:<s>` counts
in a vista or battle too; `win` (once a battle waits for a choice) ends it won, as Battle.ForceVictory -
for story crawls past bosses the test party can't beat (never on a battle the story loses by script).
The e-maps a map table entry's camera type 2 marks (an ortho camera: e0015, the coral wall's cave)
are made by Fld2TaskMap::CreateArea2D - no `<area>c`: their defaultPos and walls are `<area>`'s own.
The random dungeons' maps - the map table's 0x5e .. 0xc0 and 0x153 .. 0x1b5, d0601 .. d0699 (Magma
Ocean) and d1801 .. d1899 - have no field of their own: Fld2TaskMap::CreateAreaRandom builds them from
the kit `d0600` / `d1800`. `<area>c`'s joints named after the kit (d0600part05_00, a last x / y / z
mirroring on that axis) each place a piece: `<piece>c.phys` with every body moved to the joint (its
position and rotation; the mirror its shape's scaling), and - by `<area>f`'s joints of those names,
placed at `<area>c`'s - `<piece>f` and `<piece>s` drawn there (d0600_00: the kit's own d0600f, the sky
and the lights, at the origin). `<area>f` itself is drawn at the origin; d0600m2 (blackened) is the kit's bloom mask, drawn
under GL_GREATER over the scene's depth (Viewer::applyBloomMask; RenderDevice::setDepthCompare). A piece placed mirrored draws with culling off (Fld2TaskMap::OnDraw: EntryCullFaceEnable(false)).
`<area>m1` is never the scene's: OnDraw renders it into layer 10 alone - a post effect's mask, a black
stand-in of the whole field (Primordia's, the Edge of the World's: one untextured black mesh) - drawn
by Viewer::applyBloomMask (PostEffectBloomMask: what it leaves uncovered, the sky, glows; CR3_BLOOM_MASK
1 / 2 shows the mask pass's frame / its blur, a test aid). The
floors chain by the exit crystal (`cobj_00`: Cr3System.GetRandom - utils::GetRandom,
CrxRandom's modulo |n| - picks the next map, the global work's 51 the floors climbed). A script's map
names may be upper case (q058_d07_00109's SetBattleToVista "D0712f"); the field takes them lower.
A vista's model (a joint ev_<name>) shows the figure its name names up to the first '_' (EvtModel::
Init) - CR3-U where the rest is digits and '_' alone: m202_01, d0600hana00_2 (q057's second flower),
f0000food02_00_2.

### Meals (CR3)

LunchEvent.SetFuncName / SetMapName (utils::SetLunchFuncName: the vista's function and map, and
Cr3ScriptWork 0xf) reserve a meal: the vista or field script ending goes on into LunchMain. Its map
is loaded and its function run (LoadScript: the script by the function's name); the scene stays
once it is over. LunchEvent.Setup gives each of the scene's models a LunchBalloon (feFlag_fr00,
hidden); SetBalloon(model, shown, marked) shows it - frame 1 marked, 0 not -, SetBalloonFinish
makes it the meal's end (frame 2), SetBalloonOffset moves it. A balloon stands at its model's
locator (ev_<model>) at the scene's start plus the offset (EvtScene::GetLocatorPos(model, 0)),
through the scene figure's own camera (GetContaindCamera) onto the screen (Cr3UtilSetBalloonPos).
While no talk runs, a tap within 0.55 of the point half a unit above a shown one (ProcessBalloonTouch:
the squared distance under 0.3, after three touches) runs `<function less _evt>_<model>`
(s001_t02_00301_c106) on the scene as it is; the meal's scripts keep its stages (Cr3Work 14 ..).
LunchEvent.Shutdown, the script over and the fade done: on as after a vista (BranchAfterVista).

### The town map (CR3)

TwonMoveMenu (interface 0x37; Fld2Main::SM_TownMove): opened by the field's feBtnTown in a town
(Fld2TabMenu tab 8: SetDirectTownMove) or a script's ReserveTownMove (Cr3ScriptWork 0xe, its
SetPopPoint2 where a cancel goes). The area script's TownQuestClearNEXT runs first. The map is the
town's painting, t0100plane on a CustomFigure 5.945 square - 344.5 / 118 UI units to its unit, so
17.36 across - scrolled within limits per screen shape (3:2: x +-1.337, y -1.426 .. 1.128 of its
units); eleven places (tables at 0xf6995c .. in the Android library: shown by flags 1041 ..
1069; hit marks 1071 .. / 1171 ..; New 1160 ..; icons spIcon_fr00 18 .. 24; ids 1 .. 11, 6 and 7
none) on t0100town00's joints (town01_01 .., scaled 2.5929 across, then x 3.8 / y 10 by 890 /
1100), the first two one point once both are open. It opens on the list (WorldSelectListMenu:
the places in 0xf69b38's order, pictures 0xf69b90 by row, names AnnounceMenuName 0x91 + id
through FilterMessage); the focused row's point moves to (-3, 0), half the way each update.
Back: the map alone (dragged, its points and spListBtn tapped); back again leaves - to
SetPopPoint2's point, if any. Chosen: the System window asks (0x9f), then a 30-frame fade, two
seconds, and the map by id (0xf3fb1c: Fld2TaskMap indices into the executable's map table - 12-byte
records from "t0101" -, 0xf3fb4c with flag 2401 and not 2500; index 25, the monorail, runs
MonorailSound), the pop point cleared.

### The field's people (CR3)

data\field_<town or dungeon>.mbe's Field table (0x48 a row, its offsets here; 0x38 on the Vita, whose
two names are 4-byte slots with no padding before them): +0 the area from 0, +0x10 the quest
(-1 any; GetFieldParamByName tries those first), +0x18 the gimmick (ragdoll_c121_00), +0x20 its
model, +0x2c its kind, +0x38 flags. A row with a model is a Fld2NPC (or a box, a rock, an object):
the model at the gimmick's own joint (c121_00: position, rotation, scale), a person's by its first
four letters with the fifth its texture variation (c121b), an object's by its whole name; a person
idles on Fld2NPCAnimeNameTbl[0], fn01. Cr3GimmickData.Disp(name, shown) - the scripts'
ModelDisp_Field, Fld2SetGimmickVisible - hides or shows one. The party's j<id>_00 and the
monsters' m<id>_<nn> are talked to like the c<id>_<nn> people (their functions named so).

### Movies (CR3)

Cr3System.PlayMovie(name) - MovieControlTask::Play, then MediaPlayer::Play - plays `<name>.mp4`
over the game. IsPlayingMovie is true until it ends (the scripts' WaitMovie polls it each frame).
d14's s420_d14_00101_evt, for one, does StopSEAll, PlayMovie('c08'), WaitMovie. MovieControlTask::
SM_Set picks the subtitles: `<name>_jp` while the language is Japanese, else `<name>_en`, then
`.srt`. A loose file comes first, then the database's. The movies are MP4 (`ftyp mp42`): H.264 Main
profile (CABAC, B-frames) at 1280 x 720, 30 frames a second, with no colour description (CR3-U
takes BT.709, video range), plus AAC LC at 48 kHz in stereo. The iPad's c01 is 182.0 s, Vita's c08
213.4 s. The releases hold them differently:

- The iPad's `.app` has c01..c03 and c50..c58 loose, with c01..c03's `_en` / `_jp` subtitles.
- The Vita's `CR3/resources/movie/` has c01..c11 and c50..c58, with `_jp` subtitles for c01..c11.
  The fan translation puts English in those `_jp` files.
- Android's `CRDBmov.android.mvgl` asset pack stores all of them by name (`c08.mp4`, uncompressed).

CR3-U reads a movie through the release's database (loose files and archives alike), else from
`movies/` in the game folder or `CR3_MOVIES`. It decodes the video with OpenH264
(`assets/movie.hpp`): each sample's NAL units go in with start codes, the avcC's SPS / PPS first,
through DecodeFrameNoDelay. FlushFrame drains the pictures held back for their order at the end.
OpenH264's output matched FFmpeg's within 2 levels on 97 of c50's 689 pictures, and exactly on the
rest. The sound is the AAC track, decoded whole by FAAD2. FAAD2 gives nothing for its first packet;
the reader now goes on past it (it used to stop there when a track had no iTunSMPB priming). A tap
shows Skip; a second tap within 3 s skips (the iOS release's btn_movie_skip). `--movie cNN` plays
one at start-up, and `--input movie:skip` skips one (test aids).

### The field's effects: the story's markers (CR3)

Cr3FieldMapEffectResident.EffectResidentPlay / EffectResidentPlayOnce(model, target, sx, sy, sz,
ox, oy, oz) (Fld2DispEffect / Fld2DispEffectOnce - Fld2TaskGimmick::CreateEffect, Fld2Effect::Create):
the model as a CrxSimpleModel, looped or played once, at the target's place
(Fld2TaskGimmick::GetPositionFromFigure - the joint of that name in `<area>p`: a gimmick, a person,
a pop point; "player" the player's) + the offset, scaled. EffectResidentOut(target) (Fld2HideEffect -
DeleteEffect) takes away the target's. The scripts' SetFlagMark(name) puts `fe007poin02` (an
orange arrow) over the person the story goes on with (its offset by name - 1.2 up for most),
SetFlagMarkField a pop point's `fe007poin01` (blue), ClearFlagMark takes them away as one is
talked to. CR3-U logs each (`area t0104: effect fe007poin02 on c111_01`).

### The environment effects and Spark particles (CR3)

EnvironmentEffectPlay(model, screen) (Fld2TaskGimmick::CreateEnvironmentEffect) loops a model where
it is; with `screen` - every script passes true - Fld2Effect::Draw puts it through the interface's camera
(InterfaceMain +0x38, `UITestCam`: 9.6 x 6.4) for layers 6 .. 8, so over the scene and under the menus:
t02's sunbeams `fe201amb11` from the top left corner (between flags 2010 and 2015), the detector's sweep
`fe004detec01`, the warp's error `fe010error01`. EffectResidentOut takes these away by their model's
name, a target's effect by the target's (Fld2Effect +0x10). EnvironmentPlayerPlay(model, joint, turned, ox, oy, oz, rx, ry, rz)
(Fld2SetEnvironmentEffectPlayer, then Fld2Effect::Create's attachment) puts it on the player's model
instead: CrxModel::LoadAttachment, then SetConstrainAttachment on that joint (the scripts pass
`RootLocator`). It follows the joint's position and scale, and its turn only when `turned` is set
(the scripts pass false). The offset and rotation are added. The lab's deck (d10 areas 0, 7 and 10:
the d10_gim script's `EnvironmentEffectPlayer('fe201am10')`) gets its rain this way. A battle on the
lab's fields (GetFiledId 37 / 38) gets it from Battle.SetFieldVisualEffect('fe201am10')
(BtlFieldVisualEffect: the figure at the field's origin, looped).

`fe201am10` is a figure with no meshes plus a **Spark** particle system, `fe201am10.sprk`. The
file starts with 'SPAK' and stores its frame rate at +0x10. The wide format starts its chunks
at +0x18. Vita version 103 starts them at +0x14 and uses shorter node layouts, packed animation
curves, and random values stored as a base and radius. Each chunk gives its tag and whole size.

- `NODE`: data at +0x10. Data +0 is the type (u16), +2 the size, +4 the id, +8 the name (0x40).
  Type 9 is a texture: the image's name at +0x48. Type 10 is a material: +0x48 r g b a, each a
  (min, max) pair - DiffuseColor; +0xe0 its texture's id; +0x170 flags (bit 15 blending, bit 17
  depth test, bit 18 depth write, bit 19 alpha test against +0x180); +0x186 the blend
  (SparkUtils::SetupAssetRuntimeShader: 0 SRC_ALPHA ONE, 1 the same reverse-subtracted, 2 SRC_ALPHA
  ONE_MINUS_SRC_ALPHA); +0x188 the shader key. Types 0 (null), 2 (emitter), 3 (sprite) and 8
  (trail) are the tree's nodes.
- `ANIM`: a set of curves (SparkUtils::BindAnimeData). Nodes (+0x198), materials (+0x240) and
  textures (+0x80, their crop: channels 0x87..0x8a) name a set by its index among the chunks. Data
  +0 holds the curves' count, and +0x10 their offsets (u64, counted from the table's end). A curve
  has its channel at +0, its extrapolations before and after its keys at +2 / +3 (0 holds the end
  value, 1 loops, 2 loops adding the span's change each lap) and its keys' count at +4. Its keys
  start at +0x10, 0x18 bytes each: +0 the frame (s16), +2 the interpolation (0 step, 1 linear, 2
  Bezier), +4 the value, +8 / +0xc the in handle (frames, value offset), +0x10 / +0x14 the out
  handle. A Bezier runs value, value + out, next + next's in, next over the frames linearly
  (SparkFCurve::EvalInterpolation, SparkUtils::CalcBezeir). A curve stands in for its channel's
  least value; the random part is added on top (SparkUtils::GetRandomValueF(.., true): 0 .. max -
  min). The frame is the node's (SparkNode::Update +0x478): its age x fps, scaled by its life's
  least over the life it drew (+0x474), + 1. So a particle's curves always span its nominal life.
  Channels: 1..3 position, 4..6 rotation, 7..9 scale, 10..12 velocity, 13..15 turning, 16..18
  scale's change, 0x2d / 0x2e a sprite's size, 0x30 / 0x31 its pivot, 0x6f + corner x 4 + r g b
  a its colours, and a material's 0x35..0x38 r g b a.
- `NLST`: from +0x10, the node ids that the nodes' child lists index.
- `TERM`: the end.

Every tree node has the same kinematics (SparkNode::OnActivated; every value a random (min, max)
pair, f32): +0x48 position x y z, +0x60 rotation (degrees), +0x78 scale, +0x90 acceleration
(channels 0x13..0x15), +0xd8 velocity (units a second), +0xf0 turning (degrees a second), +0x108
scale's change a second, and a global transform outside the local one (SparkNode::UpdateKineGlobal:
+0x120 position, +0x138 rotation, +0x150 scale; channels 0x1c..0x24). UpdateKineLocalPos / Rot / Scl
integrate each update: acceleration into a velocity sum, then velocity, turning and scale's change
(the last never below 0) into the place; each rate is its curve's value (else its least) plus its
random part. UpdateMatrix: global (T R S) times local (T R S), turned x then y then z; a billboard
leaves its local turn out (+0x34 bit 4, from +0x26a bits 2 / 3). +0x168 links them
(ProcessTRSRndLink): bits 0 / 1 make position y / z take x's value, 4 / 5 velocity's, 6 / 7 global
position's, 8 / 9 rotation's, 12 / 13 turning's, 14 / 15 global rotation's, 16 / 17 scale's, 20 / 21
scale's change's, 22 / 23 global scale's. +0x16c bits 4 / 5 / 6 make the node follow its parent's
position / turn / scale (0x70: the parent's place, then +0x2a0 - where its emitter's shape put it -,
then its own). 0: it stays where it was made - the effect's root then (+0x430, copied at
ControlParticles / ControlActivate) and its parent's position then plus that offset (+0x2b0), never
turned or scaled by the parent. +0x172: at the life's end 0 gone (its particles with it), 1 no more
particles, gone once they are (CheckCompleted). +0x174 is the start delay and +0x178 the life, both
s16 (min, max) in frames (-1 for ever). +0x188 / +0x190 are the children it starts with (an NLST
index and a count).

An emitter (SparkEmitter::UpdateWork) has these fields:

- +0x1a8: which kind comes next (0 in turn, 1 at random).
- +0x1a9: the mode. 0 emits by rate, (age x count) + 1 so far. 1 emits `count` once. 2 emits
  `count` every `interval` frames.
- +0x1ac: the count, s16 (min, max).
- +0x1b0: the interval, s16 (min, max).
- +0x1b8 / +0x1c0: the kinds it spawns (an NLST index and a count).
- +0x1c4: the shape (SparkUtils::GetGenPos: 0 a point, 1 a box, each axis -e .. +e).
- +0x1c8: the box's half sizes.
- +0x1e0: how many of a kind may be alive at once.

A sprite (SparkSprite) has these fields:

- +0x1a8 / +0x1b0: its size x / y (min, max).
- +0x1d8: its four corners' r g b a.
- +0x1c0 / +0x1c8: the pivot's offset x / y (min, max; channels 0x30 / 0x31).
- +0x258: its material's id.
- +0x263: its pivot (SparkSprite::UpdatePivot, DAT_00f7bd7c / DAT_00f7bda0: 0 top left .. 8 bottom
  right - the quad moved by (0.5, -0.5) .. (-0.5, 0.5) so that corner or edge sits on the node; 4
  the centre). DrawSprite draws the quad (+-0.5) plus the pivot, times the size.
- +0x268: flags. Bits 0 / 1 the size's y / z take x's, 2 / 3 the pivot's; bits 4 .. 15 link each
  corner's g b a to its r; bit 16 (+0x26a bit 0) one colour, corner 0's; bit 18 billboards it - turned
  to the camera, rolled by its rotation's z passed to sincosf as it is (degrees taken as radians, as
  the original does) -; with +0x26a bit 3 it stays upright.
- A material's +0x170 bit 11: its sprites' height is their width (UpdateSize).
- The corner colours are drawn only when the material's +0x170 bit 7 is set (UpdateColor). The
  material's colour is always drawn (DiffuseColor).
- +0x274: the shape (0 a quad - BuildBox's +-0.5, 1 a circle, 2 a ring, 3 a point).

When it is not billboarded, DrawSprite draws the quad in the node's own place times its size.

fe201am10 is a root with two emitters. `Emitter` sits at (-2.5, 8..12, 0), turned 15 degrees about
z, and emits 3 sprites every frame. `Emitter2` sits at (-5, 8..12, 0), turned 30 degrees, and emits
2. Both emit in a box of +-5 x / z, at most 100 alive. Each sprite falls at 20 units a second for
18 frames (0.6 s). It is turned -90..90 degrees about y and scaled 0.05..0.15, uniformly (bits 16 /
17). Its quad is 0.3 by 8..18 (10..20 for the second kind), so each streak is 0.015..0.045 wide and
0.4..2.7 long. The material is `eff_par_03` (a soft 64 x 64 dot), alpha 0.25, added (SRC_ALPHA ONE),
depth-tested but not written. The emitters' x offsets put the slanted fall back over the player. The
result is a few dozen thin diagonal streaks around the player.

CR3-U plays what the 21 shipped files use (Android; assets/spark.hpp): the kinematics with
acceleration, turning, the global transform and all their links, the follow bits, +0x172, the
emitters' three modes and both shapes, and quad sprites (turned or billboarded with their roll)
with their pivots, size and pivot links, one-colour flag and materials, and the curves on all
the channels above (not: the corners' colour links, bits 4 .. 15 - no shipped sprite with corner
colours on sets them).
A census of the files (round 31): no SparkForce node, no trail (type 8), no model or camera node,
emitter shapes 0 / 1 only, sprite shape 0 only, pivots 4 and 7 (be004spr01), no start delay, and
every texture crop curve (0x87..0x8a, 31 of them) the whole image - so those stay out. The battle's
fire bullets (be003fire08 .. 14, Effect 40 .. 46 / 61 .. 67) leave their embers (not following,
accelerated) behind them along the flight. The other environment effects fade by their materials' alpha curves:
Primordia's fe201am09 (ash darkened out - blend 1 - and glow added, alpha 0 -> 0.49 -> 0 over 60
frames), fe201am02's clouds (field 26), fe201am05's orange sparks (fields 45 / 46 / 55 / 59, corner
colours on). CR3_SPARK=1 logs the quads drawn twice a second (a test aid). The field draws effects
with a `.sprk` (EffectResidentPlay's too). The battle draws particles for field effects and for
action effects such as Leary's projectile.

### The bomb, rocks and solid gimmicks (CR3)

The goods buttons (Cr3TabMenu.AddGoodsButton / DelGoodsButton - Fld2GoodsButton: 0 the bomb, 1
the toy camera, 2 the detector, 3 the darts; an area's MenuTabAddALL gives them back by flags 4101 ..
4104): FieldGoodsMenu (interface 0x36) - feGoodsMenu at feGoodsPosition's call_feGoodsMenu_fit3, five
slots call_feGoodsPanel_01 .. _05 arcing out of the bottom right corner, the goods a feGoodsPanel
with feGoodsIcon_fr00 at its frame. Tapped, the bomb (Fld2BombManager::PutBomb - three at most):
fe002bom01 at the player's feet (SE fe_011; fe_012 looped while any fuse burns), going off at its
fuse's end or 1.5 s - fe002bom02 there, turned at random, SE fe_013 -, its blast on for its first 15
frames, gone at its animation's end. A blast sets off a bomb within 1 after the chain's count x 0.4 s
(CheckBlastChain). A rock (Fld2Rock, ragdoll_krock_..: data\field_<x>.mbe's Field row, its model -
d0200rock00 - and +0x34 its radius, 3) within its radius of a blast breaks (UpdateBlast): StartQuake
(20, 1 to 0 over 30 frames - QuakeControlTask: the layer moved up and down by that, the other way each
frame), its function (krock_11: a flag, SE fe_014), its body gone, its model hidden; thirty chips fly
- ten of <model less 2>01, twenty smaller of ..02 - 0.98 down an update, one bounce at 0.7, faded by
1.2 s. The area script puts broken rocks back on a new visit (flags 4031 .. reset).
A bomb switch (Fld2PhysicalSwitch, ragdoll_bswc_..: f0000swc02, its other model <model less 2>03 -
f0000swc03) turns when a bomb goes off within its row's +0x34 (1.5; CheckBlastObjectwithSwitchTiming,
the bomb's first update gone off): Exchange - the other model shown, SE 0x24f, its function (bswc_01:
flag 4025, the door cobj_05 open). The area script turns it back on on a new visit
(Cr3GimmickData.SwitchOn(name, true)). The step switch (Fld2StepSwitch, ragdoll_fswc_..): the
player's feet within 0.5 of it - the field free - press it (its model's `_n01`, SE 0x24e, its body
0.105 down) and at the motion's end its function runs, once; SwitchOn has it down already. A moving
object (Fld2MovingObject, ragdoll_fmove_..) follows its joint in `<area>p` as `<area>p.anim` plays:
Cr3GimmickData.SetMove(name, end, frames) runs it from 0 to end / 30 at end / frames a second (d13's
step switches raise d1300floor00 .. from -1.5 to 0); its rigid box is made with collision off. Crawl tests: near:<gimmick>:<distance>
(the player put that far from it - the side toward the player first, else round it, the first spot
that lands at its height), wait:<seconds> (the inputs after it held), and auto battles spend a jem at
each defeat's Continue. `cr3view --chapter-jump <x_y>` runs `chapter_jump`'s chapter_jump_<x_y> on a
new game (FlgSet_Chapter_x_y - it clears the flags first -, then ppJump), enters that place and writes
save1.txt there; `--flag`s are set again after it (a save part way through a chapter: tests).

Cr3System.GetDungeonNum is the map's place in the Field_ table (Fld2TaskMap::GetDungeonNo: its first
three letters) - t01 .. t05 0 .. 4, d01 .. d17 5 .. 21, e00 22 - not the map's number (d10: 14); the
scripts' EventBattleLose, PlayDungeonBGM, PartyMemberLock and Field_FadeIn branch on it. GetAreaNum is
the map's last two digits less one.

A Field row's +0x2c makes its gimmick solid (a rigid body: its body in `<area>p.phys`, named as it) -
rocks, boxes, check objects, people - a wall while it stands and is shown.
`cr3view --input goods:<n>` (a goods button), `near:<rock>`.

### Random encounters (CR3)

Fld2TaskEncount, in a dungeon's areas (`dDDAA`):

- `data\enc.mbe` "Encounter", 12-byte rows: u32 the dungeon (d01 = 1; MbGetEncounterInfo takes
  Fld2TaskMap::GetDungeonNo - 4, the towns t01..t05 being 0..4), then chars the area (1-based,
  the name's last two digits), the battle field (battle_field.mbe), the steps between rolls and the
  chance to start with (%), then u32 the music (`m<NN>`). Dungeon 1's chance is 0: no encounters.
- `data\mon_enc.mbe` "MonsterEncounter", 132-byte rows: ints the dungeon, an index, the coupling,
  its base level, its max level (-1 none), -1, an event flag (-1 none); shorts the player's and the
  enemy's first-strike chances (10, 5); then 100 signed chars, a weight per area (area - 1).
  Setup keeps the dungeon's couplings whose level band holds (difficulty - 1) x 10 + 1, whose
  event flag is set (or -1), weighed above 0 in this area. (`ace_coupling.mbe`, the ace couplings
  met past dungeon 1, below.)
- SM_Main: the player's X/Z distance walked adds up; each 1.7 is a step; every `steps` (over
  CrxGetEncounterUp - the party's first three's worn genes' skills' kind 0x7c constants, the
  highest, 1 at least: skill 207's 2 -, at least 1) Pickout rolls rand() %
  100 <= the chance: a battle, the coupling by weight (rand() % the weights' sum, the first whose
  running sum reaches it); else the chance + 5. The chance is the area's again on each entry
  (SetInterval). Not counted while the encounters are off - the field's `feBtnEncount`, the
  scripts' SetEncountEnable -, flag 1040 or 4105 set, unless flag 1037 says count anyway. (CR3-U
  counts the place 0.05 at a time, so the walker's shiver in a corner isn't walking.)
- SetupBattle: the monsters' level from CalcAveLevel (the party's - every character at the team
  level) + (rand & 7) - 5, held to [d x 10 - 9, d x 10] for a difficulty d of 1..10 (d >= 11:
  d x 10 - rand % 10), at least 1; d is Cr3System.SetDungeonLevel's (DAT_014bde04) - CR3-U takes
  the world select's level + 1 where no script set it. The field's music stops over a second, the
  boot param gets the field, the coupling, the level, the music (and 32, the music after), and
  Fld2SaveData(1) marks the field as left for a battle.
- The field's `feBtnBattle` (ForceBattleIn) meets one at once, the chance not asked (ForceEncount);
  in a town, where there's none, CR3-U keeps it the VS mode.
- Aces (`data\ace_coupling.mbe` "AceCoupling", 56-byte rows: ints the id, -, -, the coupling, its
  level by CalcEnemyLevel (else the next int, its own), the level, a level-up step and cap
  (AceCouplingLevelUp - never called), the band's base and max levels, an event flag (-1 none), -,
  the chance %; shorts the first strikes). CreateAceCoupling sets them afresh on every area;
  Pickout, a roll met outside dungeon 1, first draws them (DrawingAceCoupling): each the band holds,
  its flag set, passing rand() % 100 < its chance, then one of those at random - SetupAceBattle,
  else the area's coupling. ForceEncount draws too but always ends on the area's coupling. The 24
  rows: couplings 501..509, 513..515 by bands of 30 levels, 5% each, and again at 100% once flag
  1511 is set.
- The first strikes (BtlSystem::Init, the boot param's +0x1c / +0x20): rand() % 100 under the
  party's chance + the best unit's skill kind 0x5e constant (GetFirstStrikeChanceCorrection: each
  unit's highest; skill 205, +50) is start mode 1, else under the enemy's + the lowest unit's kind
  0x5f sum (GetSurppriseAttackChanceCorrection; skill 206, -100) mode 2. BtlSysStateStart's
  phaseStart moves the break gauge +-500 and announces it - `message\AnnounceBattle.dat` 1 (2 for a
  party of one), its `{source}` the leader's name, or 3 - for 2.5 s in the battle's OneHelpMenu
  line (BattleAnnouncementMenu: btHelpMenu). phaseFirstStrike: mode 1 clears the monsters' actions
  for the turn (BtlStatusList::ClearRatioToEnemy - +0x1dc, a unit's actions a turn), so the party's
  first turn is its own; mode 2 goes straight to phaseCalculate, the party's commands none. A
  script's battle has no chances.

## Interface (CR3)

The menus (CRXPartsBase) are laid out in a 960 x 640 space at 100 pixels a unit - ten times CR2's
units, the same HUD camera. A menu figure is placed at a Position figure's `call_<menu>_fitN`
joint: N a numpad anchor (1..3 the foot, 7..9 the top, 1 4 7 left, 3 6 9 right) moved by the
screen's room beyond 9.6 x 6.4 (16:9: +-0.88 across; 4:3: +-0.4 up and down -
CRXPartsBase::GetFitX/YOffset). Text sizes (SearchTextPosition): `typeM` 30, `typeS` 28, else 64 -
but the windows' SetStringData ask their own: the vista's lines 32, its name 28; the
conversation's lines 32, its name 30. The joint's letter after `type?_` aligns: L 0, C 1, R 2,
else 3. Placing a line (the 64-bit ProvisionalMenuText, s its size in pixels, 200 half-pixels a
unit): the window's Pose moves the joint (s / 2) / 200 right and down; SetTextOffsetData /
SetPosition centre a quad W = width + s wide, the text at its left - L at the joint + (W - s) / 200
+ 3s / 1600, C on it, R at (s - W) / 200 - its middle (s - height) / 200 - 3s / 1600 off the joint;
a bordered text (Initialize type 2: the vista's name) 0.01 back up and left. The vista's two lines
are one block: the narrower's +0x4c8 is minus half the difference, so both start where the wider
does. Against the playthrough (which is scaled 1% about its centre) lines and names land within
~2 px. The event windows (EvtSystem::CreateWindows, CR2's order): 1 the vista's `comMsgVMenu` (two
lines at `typeM_C01` / `C02`) at `comMsgVPosition` - 0.03, its speaker's name in
`comMsgVNameMenu`; messages `comMsgMenu`, narration `comMsgNMenu`, system `comMsgSMenu`. The page
cursor (PageSendCursorButton, the vista's): `comMsgPBtnMenu` looping `comMsgPBtnMenu_loop` (slot
1) at `comMsgPBtnVPosition`'s `call_comMsgPBtnMenu_fit3`, reopened once the page is typed and faded
in over 1/6 s. The conversation's button `comMsgBtn` at `comMsgPosition`'s `call_comMsgBtn_fit3`,
rendered while the page waits for a tap (MessageWindowMenu +0x62), typing or not. Speaker tags: 144 (CR2: 21), in
EvtWindowMessage::GetNameTagNumber's order (`tools/gen_nametags.py`). The font: `F0001.bin` (iOS,
Android) / `font/TBGB_0KP.TTC` (Vita) - TB Gothic B: face 0 TBGothic-B, 1 TBPGothic-B, its Latin
proportional. The releases take face 0 (iOS and Android by name or file, the Vita scePvfOpenUserFile);
CR3-U draws every language in face 1, and in face 0 when 1 has not even ASCII: the Chinese
translation for the Vita brings its own font as face 0 with a two-character stand-in as face 1.

### Cut-ins (CR3)

`EvtFace.Create(n)` makes interface 0x3a - n (InterfaceMain::SetCutInMenu): 0 the right portrait,
1 the centre (CutInCenterMenu), 2 the left. CutInMenu: a Position figure
(`comMsgCut<R|L>Position`) slid in by its `_io` animator in slot 1 - relative to its base (the
PartsBase's +0xc4 = 1: ChangeAnime puts it in the figure's slot 1 rather than 0) - so the right
anchor ends at 10.24 - 10.56 = -0.32, the left at -10.24 + 5.44 = -4.8, then fitted (`_fit6` /
`_fit4`); `comMsgCut<R|L>Menu` at its `call_` joint; the portrait `comMsgCut<R|L>_id00` (a 5.08
square, its material the face: `EvtFace.SetTexture(image, id)`, `ChangeTexture(n, id)`) posed by its
own animation, which for the right one turns the image joint 180 degrees about y - the left-facing
faces mirrored. `SetColor(n, v)` its brightness. The conversation's box (EvtCutinWindow:
MessageWindowMenu) is `comMsgMenu` at `comMsgPosition`'s `call_comMsgMenu_fit2`, its panel's parts
placed by its own animation (absolute, played as it opens), the name at `typeM_L01`, three lines at
L02..L04, drawn dark on the light panel. Both portraits fit the playthrough at the same 1.01 scale
(the video's own) and mirrored 4 px offsets.

The centre one (CutInCenterMenu, scripts' `Cutin_Start_C`: an item's picture): `comMsgCenterPosition`
places `comMsgCenterMenu` at `call_comMsgCenterMenu_fit0` (0, 0.88); InterfaceOpenAnimeSet plays its
`comMsgCenterMenu_in` (absolute: its user channels flash the screen-sized `flash` mesh, and hold
`call_comMsgCenter_id00` at scale 1 - the base pose has 3); the portrait `comMsgCenter_id00` (a 2.52
square, `mat_cutIn001_C01` the picture) sits at that joint at its scale (GetScaleSize), hidden for
the menu animation's first 1/6 s, then faded in over the next 1/6; `comMsgeff_01`, ten times its
size, bursts over it from 0.367 s until its animation ends. Closing takes four Poses, a quarter of
its alpha each.

### The gene lab (CR3)

Talking to the clerk (t0108's `c115_00` - a person is a `ragdoll_c<id>_<nn>` joint of `<map>p`,
its function so named) runs `c115_GeneSynthesis`: InterfaceWindow.CreateGeneSynthesisMenu(the
clerk's cut-in image: `cutIn115_L06`, `_L99` before flag 2401), then a loop while
CheckEndGeneSynthesisMenu, running `c115_talk` when CheckSelectTalkGeneSynthesisMenu says Talk was
chosen (back with EndTalkNextGeneSynthesisMenu). InterfaceMain::CreateGeneSynthesisMain makes
GeneSynthesisMain (0x9f: `shBgMenu` at `shBgPositon`'s fit0 - a faint light wash over the field),
the clerk as the left cut-in (SetClerkCutIn: CutInMenu +0x40 set - ChangeCutInPosition(true) -
puts the portrait 0.87 lower), HeaderMenu (0x42), GeneSynthesisFutter (0xa0) and comBtnMenu (0x2c).

- HeaderMenu: `comHePosition` opening on its own animation (the `_io` animator closes it),
  `comHeMenu` at its fit7 with `comHeTitle_fr00` at frame 30 (37 in VS: the area's name),
  `comHeIconMenu` (battery), and - its content 0 - `comHeInfoAMenu` (fit9): money in
  `comHeMlPanel`'s seven `comHeNum_fr00` digits (frames 0..9), the clock in `comHeTimePanel`'s four
  (HHMM, frames 30.., the hours' tens hidden under 10 - SetHourTime), Oz coins in
  `comHeCoinPanel`'s five (frames 20..); content 1 has `comHeInfoBMenu` with GP instead of the clock.
  InterfaceMain::SetViewNumbers: the value capped at its places, the leading zeros hidden.
- comBtnMenu: the arc's panels 004 .. 007 (the slots 4 .. 7 of its scrolling list) - Talk (17),
  Combine Genes (28), Sell (21), Gene Repository (29), the last three dimmed while flags 3613 / 3614
  / 3615 are set (SetGeneSynthesisTopButton); `comBtnText_fr00` / `comBtnIcon_fr00` at the id's
  frame, `comBtnBg_fr00` at the slot's.
- GeneSynthesisFutter: `comFtrMixMenu` at `comFtrPosition`'s fit4; content 0 the genes held of 50
  (`comFtrMixGenesPanel`) and the stock of its room (`comFtrMixBoxPanel`) - `comListNum_fr00`
  digits 0.19 apart from `call_comListNum_fr00_001` / `_002`; content 1 (a list) the tabs
  `comFtrMixTabTap_fr00` frames 0 .. 3 (ALL, N, R, SR; + 6 the one chosen - a radio, ALL to begin
  with) instead. Its back button (ComBackButton: `comBackMenu` at `call_comBackMenu_001_fit6`)
  closes the lab.
- The help line: SetHeaderSentence's text at `comHeMenu`'s `typeM_L01` - Cr3UtilGetMnlCmpAnnounceData,
  `message\AnnounceMenuName.dat` (u32 the records' offset, the texts', the count; a record two
  u32s, the Japanese text's and the English's, by number from 1; `\r\n` a line break).

Combine Genes (GeneSynthesisMain 9 ..): its own two buttons - Combine (30) and Enhance (31), Friends
(32) only with friends - from slot 004; Combine takes the clerk away (EndCutInMenu(2)) and the
footer, and:

- The base gene (GeneChangeMenu 0xa5; title frame 31, help 0x18e): `geneCngStsMenu` at
  `geneCngStsPositon`'s `call_geneCngStsMenu` (-4.59, 2.19; its own animation slides it in from
  2.8 to the right) - the eight commands and skills at `typeM_L01` .. `L08` (those its levels still
  teach after them, dimmed), the element `btStAtbIcon_fr00` (frame its kind), the lock
  `geneCnglockBtn_fr00` (1 locked), `camEquJenePanel` at `call_ccamEquJenePanel` with the name
  (`typeM_L01`), the level (`camEquNumLv_num00`: `comNum04_fr00` x 3, "MAX" frames 10 .. 12), the six
  numbers (`geneCngStsNum_num00` at `call_camEquNumSts_num00_000` .. `005`: `comNum00_fr00` x 5 - HP,
  MP, attack, defence, speed, luck: gene_para's base + (level - 1) x growth / 100, the items'
  additions to the last four) and the HP / MP bars. The cards: `geneCngListMenu` at
  `geneCngListPosition`'s fit6, its nine `call_geneCngListPanel` joints an arc - the card in focus
  at the fifth (the arc's left-most) at 4 x, the others at 3 x, (x, y + 0.25); the focus and count
  in `geneCngListNum_num00`'s `geneCngNum_fr00` digits. Tapping the card in focus chooses it.
- CardModel: `card_default` with materials `picture` (`card_<series:03>`), `rarity`
  (`card_rar_<grade:02>`), `attribute` (`card_att_<kind:02>`), `star_1` .. `star_5` (the first
  `stars` at full diffuse, the rest at a tenth); its sheen `card_eff_<min(grade, 2):02>` (a looping
  figure) at its place and scale; half bright where it can't be chosen. gene_para Gene +0x58 is the
  stars.
- The material (state 0x10 ..; help 0x177): GeneSynthesisListMenu (`comListMenu` at
  `comListPosition`, its `_io` in) - the merges PreviewMergeGene offers with genes neither stocked
  nor locked, by the footer's tab (the result's grade), three rows 1.24 apart from
  `call_comListPanel`: `comListLPanel`, at its `call_comListLMixing` a `comListLMixing` with the
  result's picture (`comListGeneIcon_id00`'s `mat_card_001`), element, grade (`comListRare_fr00`),
  stars (`mixStar_fr00`, frame stars - 1), dark name (`typeM_L01`), level (`comListLv_txt`'s
  `comListNumUn_num00`: `comListNum_fr00` + 10, "MAX" 40 ..) and gold (`comListNumUn_num00` at `_001`:
  `comListUnIcon_fr00` frame 2, seven digits + 30) - dimmed where unaffordable. NormalSynthesisMenu
  beside it: `mixMtrPositon`'s `call_mixMtrMenu_001` / `_002` a MaterialGenePanel each (`mixMtrMenu`:
  `mixMtrText_fr00` 0 / 1, `mixMtrPanel` with picture, element, grade and name at `typeM_L00`,
  `mixMtrLvPanel`'s level, `mixStar_fr00`) - the base and the row's partner; `mixBtn_fr00` at
  `call_mixBtn_fr00` swaps them for the result's card (9 x, at `call_GeneCard` - (0.25, 0.02)).
- Choosing a row (again) asks: the list and footer gone, the two at `mixOkMtrPositon`'s joints, the
  system window (`comMsgSMenu` at `comMsgSPosition`'s fit2, lines at `typeM_L05` .. `L07`:
  AnnounceMenuName 0x175) and YNChoiceButton (interface 0xf: `comBtnMenu`'s buttons from its joint
  10 on - slots 005 / 006 - OK, icon and text 10, and Cancel, 11). OK merges (DBEmu MergeGene: 100
  gold a level of the two) - the header away, GeneSynthesizeEffect, then the new gene.
- GeneSynthesizeEffect (0xb2; the field hidden, SE `com_031`): the scene through `Cam_ue002jene01`'s
  camera `EV1000` (8.33 s; a tap ends it) - `c115_ue002jene01` (the clerk on her bed) and
  `ue002jene01` (the stage: `g_1` .. `g_20`, `g_d`, `g_result`), each on its own animation;
  `ue002jene02`, a gene's light, at stage joints with their whole transform - a merge's two at `g_4`
  / `g_5` (SetParamNumber 5), an enhance's fed genes from `g_1` and the base at `g_d` (6, 7); the new
  card at `g_result` (its scale and turn; SetCardModel's move offset (-0.087, 0, 0) - the strings and
  the offset are in the executable, lost in the decompile) from the clerk's animation's end - 2.4 s.

Combine and Sell want more than five genes held (CheckSynthesisGeneCount(0); else AlertwindowMenu -
`comMsgSMenu` with `comMsgBtn`, gone by itself - says AnnounceMenuName 0x31e), and each gene picked
must leave five.

- Enhance (31; title 32, help 0x176): the base from the cards (those at their top level can't be
  chosen - SetLevelLockSynthesisListMenu), then the genes to feed it (help 0x177): the rows the held
  genes but the base and the locked, by grade (InitializeL 2: the level's bar `comListLv_per` at its
  share of the top level and `comListNumL_num00`'s digits + 10), a tap checking one
  (`comListCheck`; 20 at most); IntensificationSynthesisMenu (0xaa) at `mixMtrPositon`'s
  `call_mixUpMenu`: `mixUpMenu` - Components, Additional EXP, Total Cost (0x184 .. 0x186) at
  `typeM_L01` .. `L03`, the count and 20 in `call_comListNum_fr00_001` / `_002`, the EXP in `_003`,
  the gold in `_004` (SetNumbers: 0.19 apart from the joint, leading zeros blank) - the base's
  `mixMtrPanel`, `mixMtrLvwPanel` (the level now and after; "MAX" 40 ..) and stars; the mix button
  shows its card. The footer's second ComBackButton (`call_comBackMenu_002_fit6`, `comBack_fr00`
  frame 1) is OK, dim with nothing checked. Asked (0x178, {basegene} the base's name) with the cards
  over it (SynthesisCardListMenu: `mixOkCardMenu` at `mixOkCardPositon`, 3.2 x and 1.1 apart from its
  `call_GeneCard`), then DBEmu EnhanceGene and the base's card.
- Sell (21; title 34, help 0x273): the rows the held genes but the locked, with their price
  (gene_para price + (level - 1) x its rise); GeneSellPanel at `call_mixSelMenu`: `mixSellMenu` -
  Genes to Sell, Additional ML (0x17a, 0x17b), the count / 20, the gold (+ 30). Asked (0x182) with
  the cards, then DBEmu SellGenes and the lab's buttons.

- Gene Repository (29; title 35): its own row (SetGeneSynthesisArsenalSecond) - Store (33: room in
  the stock), Retrieve (34: genes stocked, fewer than 50 held), Expansion (35: the stock under 250,
  GENE_STOCK_PRICE coins). Store / Retrieve list the held / stocked genes (help 0x17c / 0x17d), the
  row in focus's card at `call_GeneCard` (SetSynthesisParameterCardView), the footer's counts and OK;
  OK moves the checked ones (DBEmu MoveGene each; Store keeps five held). Expansion asks 0x17e
  ({price}, {storehouse_max} - GENE_STOCK_CAPACITY_ADD -, {stocksize}) and buys (BuyGeneStock).

`cr3view --area t0108 --flag 2001 --input call:c115_00,lab:talk|combine|sell|repository|back`
(call:<function> runs an area function as if tapped); after Combine `lab:enhance`, and `lab:normal`, `lab:card<n>`,
`lab:row<n>`, `lab:tab<n>`, `lab:mix`, `lab:ok`, `lab:yes` / `lab:no`, `lab:up` / `lab:down`. `--gene
<id>[:<level>]`, `--gold <n>` and `--coins <n>` give genes, gold and Oz coins to begin with;
`lab:store`, `lab:takeout`, `lab:expand` the repository's buttons.

### The field's buttons and the camp (CR3)

CampFieldMenu - the field's buttons: `feBtnMenu` at `feBtnPosition`'s fit9, `feBtnPanel` at its
`call_feBtnPanel` (`feBtnPanel_in`: 0 .. 0.133 s opening, .. 0.3 closing), on it `feBtnOpen` (its
`feBtnIconOpen_fr00`), `feBtnSave`, `feBtnEncount`, `feBtnBattle`, with flag 27 `feBtnCamp` and
`feBtnMypage`, with 26 `feBtnShop`; `feBtnTown` at fit7 but with flag 1001. Camp (Fld2Main::SM_Camp:
SetCampWindowParameter, EndCheckCampWindow):

- CampTopMenu (0x33): `comBgMenu` and `camTopFramMenu` at `camTopPosition`'s joints;
  `camTopCharaMenu`'s five `camTopCharaPanel` - a party member's worn gene: `cutin_<series>` on
  `camTopGene_id00`'s `mat_cutin_001`, offset (SetMaterialOffsetSet1, param 0x5e) by
  InterfaceMain::GetCardOffsetParameter(series, 0 / 1) - `UI_cardUV.dat`, six floats a series -, and
  `camTopStatusPanel` (the character's `camTopIcon_fr00`, the grade, the level / HP / MP bars and
  numbers); empty slots `camTopNoEntory_fr00`. The card is (0.11, -2.76) from its joint
  (`CampCharaPanel::Pose` `0xa32554`). The panels are drawn from the left, each 0.05 nearer
  (`CampTopMenu::Pose` `0xa384fc`): a card's `mask` keeps its art off the panel before it. Without a
  gene (`SetPanelParameter` `0xa33768`): `cutin_000`, level 0, no `camTopStatusPanel` nor grade.
- CampcomBtnMenu (0x5d): `comBtnSMenu` at `comBtnSPosition`'s fit6, buttons 0, 1, 2, 5, 4, 3, 6 from
  slot 004 (`comBtnSPanel`, `comBtnIconS_fr00` at the id's frame: Items, Equipment, Gene Swap, Fuse
  Gifts ...); 2 off in VS or with flag 21. CampFutterMenu: `comFtrTeamMenu`, the back.
- Gene Swap (InterfaceMain::Update 0x1d, 2): GeneCharaListMenu (0x50 - `comListMenu` rows of
  `comListLGene`: the character's icon and name, its gene's picture, name and level), then
  GeneChangeMenu in the camp's mode - the held genes' cards, those worn marked by the wearer's
  `camEquChr_fr00`; the focused card tapped again is worn (taken from any other).

A character wears a weapon, armour, accessory and gene (CrxCharacter; CR3-U's `cr3weapon`, `cr3armour`,
`cr3accessory` and `cr3geneof` lines, a gene by its uid - CrxGeneData +0x5c); Cr3System.GeneSet(gene,
character) - the starting kits' - puts on a held gene of that kind no one wears, GetEquipGene /
UnequipGene and GetEquip* / Unequip* read and clear them. In battle a party member who is no guest
fights with its gene's level, commands, skills and numbers (and the items' additions). The lab never
offers a worn gene as a partner, food, sale or store (SetEquipLockSynthesisListMenu).
The buttons dispatch by their place (InterfaceMain::Update 0x1d): 0 Items, 1 Equipment, 2 Gene Swap,
3 Fuse Gifts, 4 Quests, 5 Status, 6 Options. Each opens with the header (HeaderMenu 0x42: `comHeMenu`'s
`comHeTitle_fr00` at the screen's frame - 1 Items, 2 Equipment, 3 Gene Swap, 4 Fuse Gifts, 5 Quests, 6
Status, 7 Options - its line at `typeM_L01`, the gold, clock and coins) and the footer
(CampFutterMenu / ItemFutterMenu: `comFtrTeamMenu` - the team's name at `typeM_L01` - and the back).

- Items (CampItemMain 0x61): `comListMenu` with its category buttons (CategoryBtnPanel:
  `comListCategoryBtn` 0.57 apart from `call_comListCategoryBtn`, six shown, the focused raised
  (-0.072, +0.057), `comListCBtnIcon_fr00` at the value's frame, the focused's name - AnnounceMenuName
  value + 0x29 - at its `typeM_C01`): 0x13, 0x14, 2, 0, 0x15, 0x16, 0x17, 1, 3, 4, 5 -
  CreateCampItemListItem's categories 0 all, 1 Items of type (item_para +8) 0, 2 gifts, 3 type 0x12, 4
  type 1, 5 type 0x13, 6 type 0x14, 7 event items, 8 weapons, 9 armour, 10 accessories. A row
  (`comListPanel`, 0.76 apart, five in the mask): the icon - comListIcon::SetIconPattern: icon n is
  frame n % 36 of `icon_panel_<n / 36 + 1>` (and its `..A` alpha) -, the name at `typeM_L01`, the count
  in `comListNumI_num00`; an Item without a field effect (MbItemInfo::HasFieldItemEffect) dimmed; a
  worn weapon / armour its wearer's `camEquChr_fr00`; the help across the header. The focused row
  (comListItem::SetSelectFlag) and all on it 1.1 x; an enabled one (AddListItem's bool - a battle
  row's usable) also its `comListCursor` and its name white, 1.1 x - not enabled, only the row.
  comListMenu::Pose / PresentGetMenu::Pose: the focused row 0.25 to the left, those after it 0.076
  lower. The scroll bar: `comListBarPanel` (the short list's `comListBarSPanel`) at the menu's call,
  its `comListBarCursor` at rest at `call_comListBarCursor` while the list fits (AutoScroll returns
  first, leaving it where it was), else 0.2 up and down `barLimitUp` .. `barLimitLow` as far as the
  list is scrolled. Chosen: a gift -
  ItemizeGift asked (0x1d0), "Obtained: %s" (0xfb); an Item by its field effect (`field_item.mbe`'s
  FieldItem: the id, four (kind, value) - 1 .. 4 attack / defence / speed / luck, 5 levels, 6 MP, 7 a
  command, 8 a skill): how many first (CampItemMenu 0x60: `camItemPosition`'s two digit reels -
  `camItemReelMenu`'s `mat_num_01/02` the tens, `03/04` the ones, a digit 0.14 of the strip's V offset,
  digit d at 0.14 x (2 - d), the second strip 0.7 the other way, U 0.13 - and the count held in
  `camItemStock_num00`, with the system window's 0xdc; Yes only for 1 .. held), then the target: a
  gene's card (1 .. 4 EnforceGene mode 9, 5 the levels' EXP - mode 6 -, 7 / 8 the command or skill in
  slot 6, else 7 - mode 4) or a character (6, CreateGeneCharaListMenuListOnly: its MP up to its most).
  CrxUtilGetItemEfficacyTarget (libcrx 0xe428b4, items 2 ..): 3 a gene, 1 a character.
- MP is kept between battles (InterfaceMain::SaveCharacterMp; CR3-U's `cr3mp` line - a character's
  MP left, none full; Cr3System.MPFullRecovery clears it). A character's numbers
  (Cr3BattleRules::playerStats): its char_para row at level 1, its gene's at the gene's level and the
  seeds' additions, its accessory's; its worn weapon / armour / accessory (CR3-U's lines, else the
  row's - j001's armour 83) - the battles' now too.
- Equipment (CampEquipMenuMain 0x68, CampEquip2Menu 0x6d, CampEquipFutterMenu 0x69): the three slots
  (header line 0x18b), then a slot's candidates - the held ones of its kind the character may wear
  (item_para +0x2c: a bit a character), the worn one in focus, an accessory's "none" last; one only
  others wear is taken and each given the old one (SetEquipPartsDirect); nothing put on yet is the
  starting kit (char_para +0x10 .. +0x18, j001's armour 83). `camEquPosition` (its own animation
  slides it in over 5 frames) holds `camEquWepPanel` (weapon, armour) / `camEquJewPanel` (accessory):
  `geneCngCahaIcon_fr00` (frame the character - 1), the name and the gene's name at the first two
  `typeM_L`, and the numbers (CampEquip2Menu::SetEquipParam / SetEquipParamID) - the worn's
  (ChangeOriginalParameter) in `camEquNumSts_num00` (five `comNum00_fr00`, leading zeros hidden) and
  the change the item in focus makes in `camEquNumUp_num00` (SetNumberOfUpDown: `comNum03_fr00` - 20 /
  21 the up / down arrow, the digits + 10 down, 22 / 23 a percent sign; nothing at 0). The weapon
  panel: weight (CrxCharacter::GetWeight: Weapon +0x34 + Armor +0x40, each above 0), power, hits, then
  the resistances not 0 (four at most, `camEquZok_fr00` at frame 0 physical, 1 magic, 2 .. 7 the
  elements 1 .. 6 - libcrx 0xe6310c -, their values as changes with the percent sign): a weapon's
  lowered ones from `_010`, an armour's own from `_014`. The accessory panel: HP, MP, attack,
  defence, speed, luck, the HP / MP bars at the new most's share of the old (100 at most).
  `camEquBtnPanel`'s button (`camEquBtnText_fr00` frame 0 Model, 1 Parameters) shows the character's
  model (+0x440; SetCharaModelID: its CrxModel in the item in focus - body by the armour, the weapon
  on DummyWP -, bb01 looped, at (-2.8, (scale - 2) x -0.7 - 1.54, 9) in the interface's space, scale
  2 .. 3, faded in over 0.3 s, lit by `camp_light`): the panel plays back out and the button stays; a
  drag across turns it (a radian each 100 of 960), up and down sizes it (TouchSimpleMove). The
  footer's `comFtrEquipMenu` has the party's `comFtrCharaBtn_fr00` - the frame 0 .. 4 the chosen
  character, 5 .. 9 the others, 10 / 11 past five (libcrx 0xe63198 / 0xe631d4). New armour
  re-dresses the field's player (its body model).
- Fuse Gifts (GiftSynthesizeMain 0x71): `data\mergegifts` (category, gene_id, items - the gifts'
  codes, available - a flag or -1) by the buttons 6, 7, 8 (categories 0, 1, 3); a gift's code is its
  gift_color + gift_number (item_para's Gift +0x40 / +0x44). Rows `comListLPanel` + `comListLMixing`
  (the gene), those missing a gift dimmed; the focused one's gifts on `camConpoListMenu`'s six panels
  (dimmed where not held) and its card at `mixMtrPositon`'s `call_GeneCard` + (-0.5, -1.17, +1), 4.5 x.
  With GENE_CAPACITY genes held - 0x232; else asked (0x118) and MergeGift.
- Quests (QuestMenuMain 0x6a, mode 1): FindQuests, then the buttons 9, 10, 0x12, 0x10 - Main Quest
  (rank 0), Sub Quests (the drawn), Tutorial (rank 6), Current (begun, not ended); a row (CopyQuest:
  id, rank, level, item, count; CreateQuestListItem) its icon rank + 0xae, its title
  `message\Quest_Title` by the id, ended ones `comListClear`, else `comListmapLv` ("Recommended LVL")
  with the level in `comListNumL_num00`; one whose goods aren't held not enabled. Its detail
  (QuestDitailMenu, interface 0x7d - CreateQuestDetailMenu; no background, the list gone under it,
  the footer kept): `spQstMenu` at `spQstPosition`'s `ragdoll_call_spQstMenu` - the title at
  `typeM_C01` (dark), "No." with the record's +4 (`spQstNumPanel_num00`'s three `spQstNum_fr00`, zeros
  kept), `Quest_text`'s lines - the reward - at `typeM_L01` (white, the red bar) .. L03, and
  `Quest_message`'s ("{item_cnt}" the goods' count; FilterMessage's `{name}`) white on `spQstText`'s
  ten bands (`typeM_L01` .. L10, 0.34 apart), the window masked from y -0.75 down (SetMaskSprite: a
  10.15 x 2.5 quad) - five shown; `spQstBar` and its `spQstCursor`; `spQstClear` (its _loop) once
  ended; `spQstBtn` (OK); with two quests or more `spQstArrow` (its _loop) at
  `ragdoll_call_spQstArrow`, going round the list. Interface 0x7e is the clear's (CreateClearQuest
  DetailMenu: `comBgMenu`, `spQstTitleT/BMenu`, `spQstClearPosition`).
- Lists (comListMenu: Items, Equipment, Quests, Status, the battle's): DummyAddListItem's rows at each
  end - a blank (type 1, never shown) and an arrow row (type 2 / 3: `comListArrowPanel`, its
  `comListArrow_fr00` - frame 0 up, 1 down - 1.475 across and 0.135 down from it; shown with four rows
  or more) -; the focused row held at the third place, the list moving past it (comListMenu::Pose),
  five places in the mask; the bar (AutoScroll: from two rows, `barLimitLow` 0.15 lower). A row not
  enabled (AddListItem's bool) coloured (0.549, 0.549, 0.655), its name half as bright, without the
  cursor. The category buttons not in focus 0.8 x and coloured the same (ChangeCategoryPanel),
  between `comListCArrowPanel`'s arrows (on its _loop).
- Status (StatusMain 0xbc, StatusMenu 0xbd): `camStaCut` (the character's picture, frame its id - 1)
  at `camStaPosition`'s `call_camStaCut` + (1.92, -2.56); four categories (StatusMain::Update's
  SetCategoryBarWithText: icons 0xe, 3, 0x15, 4, texts 0x42 .. 0x45; SetStatusParameter) - the status
  (`camEqustaJPanel`: the gene's name, HP and MP - the MP left - bars and five-digit numbers
  `camEquNumSts_num00` / `comNum00_fr00`, attack, defence, speed, luck), the equipment's numbers
  (`camEqustaWPanel`: weight, power, hits, the weapon's lowered resistances and the armour's), Skills
  (the gene's slots), Equipment (the worn three); the characters' buttons below. The panels hang off
  statusEquipMenu's own `camStaPosition`, which plays only its first 4 frames ("motion" - their
  joints' parent - slid in from x 6 to 0); StatusMenu's plays on (frames 4 .. 10: "motion" leaves to
  -6, the picture's joint moves from -5.87 to -4.67). StatusMenu looks for `ragdoll_call_camEquMenu`
  to offset them (+ (4.76, -2.24)), a joint `camStaPosition` doesn't have.
- Options (OptionMain 0xac, OptionMenu 0xad): `optTopPositon`'s `optTab_fr00` (Sound, Controls, Other),
  Sound's three `optSltPanel` (BGM, Sound Effects, Voiceovers) with `optSltBar_fr00` at the volume's
  frame and `optSltBarCursor` along the bar (SetBarControlPoint), Controls' `optHnd_fr00` pair, Other's
  Resolution (`optSltLRPanel`); the volumes saved on the way out. CR3-U adds two tabs, Cheats and Graphics: the
  three-tab bar drawn three times a tab apart (the left one without its right end - `bg_03`, `bg_06`, `frame_03`
  -, the middle one its middle tab alone, the right one without its left), so its dividers fall at -1.5, -0.5,
  +0.5, +1.5 tabs, the chosen tab's highlight (`tap_*`) from the copy that has it, the bar narrowed about its
  middle where five tabs would pass the screen's sides; their cheats and settings as the Other tab's Resolution - `optSltLRPanel` rows, as many as fit over
  the footer (four on a phone or tablet; on a desktop the tabs and rows scaled about the tabs' height to about 78
  pixels a unit), the focused one tinted, its help on the header's line (one line, smaller to fit). A Reset left
  of the back: comBtnSPanel's round button with comBtnIcon_fr00's circling arrows (frame 1), asking with the
  gene lab's system window, then the open tab's settings back to their defaults. The game has its Options in the camp alone; CR3-U
  opens the same screen over the title (its own button: comBtnSPanel with comBtnIconS_fr00's Options
  frame at the lower right - or O / G -, while the title waits for the tap) and over a battle (the
  get-set menu's Options, which the game leaves to the camp), back returning there.

`cr3view --input camp:open,camp:button<n>,camp:cat<n>,camp:row<n>,camp:card<n>,camp:reel<n>,camp:chara<n>,
camp:yes,camp:no,camp:ok,camp:back,camp:model,camp:turn<px>,camp:zoom<px>` (or `camp:genes`,
`camp:field<n>` - a field button: 0 open / close, 1 Save, 2 encounters, 3 Battle, 4 My Page
(feBtnCamp), 5 the SpShop (feBtnMypage), 6 Camp (feBtnShop), 8 / 10 the town; Tab the Equipment's
model; C opens the camp with flag 26); `--cr3-party a,b,c` and `--item id:n` set a test's party and items.

### The VS mode (CR3)

VSMain::OnUpdate: `vs`'s `evt000`, GetVSTournaments (request 0x66) and the day's mission, the banner
and voice `c121_701`, then VsModeMenu (VsModeMain::Update): its figures all hang off `VsPosition`
(`call_VsMainBlack`, `call_VsHeMenu` - VsHeInfoAMenu's coin / ML / clock panels in `VsHeNum_fr00`,
suffixes `_001` -, `call_VsFtrMenu` - VsFtrTop's week score, `VsFtrNumL_fr00` x 10, and the
tournament's, `VsFtrNumS_fr00` x 7, suffixes `_01` -), by its screen:

- A: `VsMainLsideA` (the banner, the team level) and `VsMainRsideA` - `VsMainBtn01_fr00` BATTLE! (to
  B), `VsMainBtn02_fr00` Sp Shop -; B: `VsMainLsideB` (three `VsMainParty`: a worn gene's card and
  its level / HP / MP in the camp's `camTop*` digits) and `VsMainRsideB` - `VsMainBtn03_fr00` Normal
  Battle, `VsMainBtn04_fr00` Special Battle (the tournaments of mode 0 / 1).
- The list (VsModeListMenu: `VsMainRsideC` - `VsListTitel`, `VsListList` rows 1.4 apart: the name -
  `message\VSmode_name.dat`, by the tournament's _id - at `typeM_L00`, its level at the right-aligned
  `typeM_R00`, `VsListBoss_fr00` at its icon, `VsListClear` once cleared).
- The detail (TournamentDitailMenu: `VsContMenu`'s `VsContBase` - the name at `typeM_C01`,
  `VSmode_help`'s lines in `VsContTxt`'s `typeM_L01_001` .., `VsContItem_fr00` at its prize icon,
  `VsContOk`). OK: BeginVSTournament, PickWildcard, then `VS_BattleIn` (s910_t01_99999's event:
  Cr3System.VsBattleIn - FldUtilReserveVsBattleIN: the tournament's mapId, level and music, its
  couplings in turn).

A VS battle's score is the party's damage to the monsters (BtlStatus::TakeDamageToDirection,
9999999 at most); won, VsColosseumResultMenu shows it and the bonuses (`clVsPositon`, in over 5
frames and out from 15: `clVsNumLPanel` the score, three `clVsNumSPanel` with `clText_fr00` 0 .. 2 -
the MP the party used as a percentage of the score, the lifeline items', the wildcards'), and
EndVSBattle(score with them, the mission's tally - by its type: the score, or a battle count -
CR3-U the monsters killed -, lost). The last won, or one lost (no game over): EndVSTournament, the
results, the prizes, back to B.

- Lifeline items (the list screen's `VsMainLsideC` - `VsListItemMenu`): the eight of
  `data\vsboostitems` (by _id: icon, type, const, price) as `VsListItemB_fr00` (frame id - 1) with
  `VsListStock` (three `VsListNum_fr00`: the count held - digits from 10 -, `VsListTxt_fr00` frame 1
  "Left"; else the price, frame 0), up to four chosen as `VsListItemA_fr00`, the focused one's name
  (boost.mbe's BoostItemName) at `typeM_C01`; the footer `VsFtrList`'s `VsFteCoin` - the coins the
  chosen cost (one held of each used, else its price). Entering asks 0x2bf (with the coins) or 0x306,
  then BeginVSTournament(the chosen). In battle (BtlBoostItem) type 0 gives the party its status
  effect for the battle (110 critical +50/256 - kind 44, 111 the four stats x1.5, 112 MP cost x0.5 -
  kind 129, 113 the score's bonus +10 - kind 130, 115 30% HP a turn, 116 damage taken x0.5, 117 rare
  drops); type 1 (79, Format) cures the party's passing effects at each turn's end.
- The lifeline lesson (vs.nut's `s910_t01_00705`, flag 3508): its "8 Lifeline Items x2" is only a
  message (`ItemGet_Msg(500107, 0)` - no `GetItem`); the original's server kept the counts. CR3-U
  gives two of each once flag 3508 is on, once a save (`cr3vslifeline` - an older save past the
  lesson gets them too). Until four are chosen (flag 3618 - `VsModeListMenu::Update` 0xb5bddc) no
  tournament can be entered, and tournament 1 not again before the tutorial's end (flag 3620): dimmed,
  `com_004`. An item neither held nor affordable is at 0.5 and refused (`com_004`; CR3-U also tells
  0x100, "not enough coins").
- Wildcards (BtlSysStateSelect::phaseOpenWildCard, at each VS battle's start before the first turn):
  the five picked (PickWildcard) as WildCardMenu's cards - `VsWildNull` (`_in`), `VsWildTouch` 1.86
  apart, each `w_card_default` with `w_card_<id>` on its `picture` material (4.6 x) and its bonus on
  `VsWildBonus`; AnnounceBattle 0x31 told. One chosen a battle (BtlWildCard::Select: three slots),
  then Apply by its effect (wildcard.mbe's WildCard: +4 bonus %, +8 target - 1 the party, 2 the
  monsters, 3 everyone, 4 / 5 characters with char_para +0x0c bit 1 / 2 -, +0xc effect - 1 status
  effects (its constants: the pointed-at array), 2 the break gauge set, 3 the targets' HP to that
  percent, 4 a first-damage effect -, +0x28 bit 0 that battle only, else the later ones too).
- The score's bonuses (phaseColosseumResult): MP - the MP used x score / 100; lifeline - (BoostItemBonus
  by how many chosen: 0, 2, 4, 8, 10, + the party's most kind-130 effect) x score / 100; wildcards -
  the chosen ones' bonuses summed x score / 100.
- B's four small buttons (`VsMainBtn05_fr00` x 4 at frames 0, 2, 4, 6): the gene lab (VsModeMain 10:
  CreateGeneSynthesisMainToVS, the clerk `cutIn115_L01` - GeneSynthesisMain +0x2c8 false: Talk off,
  the header title 37 - CreateGeneSynthesisMenu's 0x25 while GameMain's VS flag, +0x24b, is on; its
  `vs` VS_Recombine_* functions only print), the camp (its Gene Swap off), MP recovery (0x2a9 - BuyMP,
  VS_MP_PRICE coins: the party's MP full), My Page. The party's MP carries over from battle to battle
  (and the camp's).
- Sp Shop (A's Btn02 - PiuComMenu, header title 9): `data\shops`' "com_1" goods (GP or coins), a
  `comListPanel` each - the goods' icon, its first item and count, its price on
  `comListNumUn_num00` (`comListUnIcon_fr00` 0 coins, 1 GP, 2 ML); tapped again 0x123, BuyGoods -
  or not enough (0xfe / 0xff / 0x100).
- The results (VSMain 0xb - VsAchieveProductionMenu, `call_VsResultMenu`): the tournament's score
  (`VsResultNumL_fr00` x 7), the week's (`VsResultNumMPanel` x 9), how far vsscore's next total is
  (`VsResultNumSPanel` x 7) with the bar from the last; `VsResultDayPanel` - the day's mission
  (`message\vsmission_name`, {score} its goal), its tally's bar, `VsResultComplete` once done;
  `VsResultMonthPanel` the season's. A tap: the prizes.

`cr3view --input vs:open,vs:battle,vs:normal,vs:boost<n>,vs:row<n>,vs:ok,vs:yes,vs:wild<n>,attack,t0,
...,vs:next,...,vs:results,vs:prizes` (also `vs:shop`, `vs:goods<n>`, `vs:side<n>` - B's small
buttons -, `vs:unboost<n>`, `vs:no`, `vs:told`; My Page's Battle Mode opens it, as in the game - the
field's Battle button is a dungeon's, ForceBattleIn).

### Invoke, Invoke2, the team level (CR3)

`Cr3System.Invoke(n)` (utils::Invoke): 0 the team level, 1 the collection count
(UpdateProfileCollectionCount: collection_book's lines with a gene ever had), 4 the profile value,
13 the friends (0 offline), 11 / 12 a counter; the rest server requests (3 PutProfile, 7 SyncWait,
10 SetTeamName, 15 ShowGeneResult, 16 GetVSMission + GetVSTournaments, 17 BeginVSTournament, 19
ExchangeGem, 21 SyncMP). `Invoke2(n, v)`: 2 the team level, 5 the profile value, 8 BeginQuest, 9
EndQuest (the quest count My Page shows), 14 EarnQuestRewards, 17 BeginVSTournament, 18
GetDailyItem. The scripts' use: Invoke2 9 / 14 101 times each, 8 23, 18 25, 2 4 (t01's
c115_TeamLvCheck - the lab clerk's: the team level raised to the collection count + 1, the
level-up menu, RecoverBonusMP); Invoke 15 156 times. The team level is every character's level
(CrxCharacter::initialize sets +0x34 from it - MbCharInfo's numbers grow by it) and the footers'
`comFtrNumPanel_num00` (ItemFutterMenu::SetNumberOfLevel: three `comFtrNum_fr00`, zeros kept); 1
in a new game (the save's `cr3team`).

An equipment's help line is built (InterfaceMain::SetEquipHelp - every list's, GetItemHelp's), not
item_help's (a placeholder for weapons): a weapon "Weight: n/Power: n/Hits: n" (0x268 .. 0x26a), its
magic and elements' ATK up / down (0x278 / 0x27f, 0x279 + e / 0x280 + e), "/Phy skill MP cost:
xa.bb" (0x2a3, Weapon +0x44); armour "Weight: n" (0x288), physical / magic / elements' resist up /
down (0x289 .. 0x298), "/No burning" / "/No freezing" (kinds 45 / 46 in Armor +0x70's list); an
accessory HP, Attack, Defense, Speed, Luck (0x29b .. 0x29f) with "+ n" / "− n" (0x2a1 / 0x2a2), "/"
between. Checked against the reference video (part 7, 821 s: Dragon Tail's line, word for word).

### The Space Port (CR3)

SpacePortMain (interface 0x7b) from a town's ReserveSpacePortMenu (InterfaceWindow.
CreateSpacePortMenuMain: from black over 5 frames, Sally's portrait - `cutIn121_L01` - the left
cut-in at the shop's place, SetSugerCutIn). The header "Spaceport" (title 0x13; "Select command." 0x26e),
the buttons (comBtnMenu 0x2c, SetSpacePortTopButton): Talk 0x11, Daily Quest 0x12, Explore 0x13 - off
unless a flag of 1050 .. 1063 is set (the dungeons WorldSelect_NextTo opens) -, the footer
(SpacePortFutter 0x7c: the camp's team and back). The script loops while CheckQuestReturn
(InterfaceMain +0x9c) is 0: Talk - CheckSpacePortSelectTalk true until EndSpacePortTalk - runs
`c121a_talk` with the menu set aside; Daily Quest (SpacePortMain 9, 10): FindQuests (request 0x45),
none at all told (0x1a8), else the quests - the camp's list, title 0x14 "Get Quest", 0x271 - with Sub
Quests first the first time when there's no main one; a quest's detail with Sally away; its OK
(CheckOkButtonPermit: not the quest set off on, nor a Current one, its goods held) asks 0x124 with the
title; yes: Cr3FadeOut(0, 5), a second, the global work's 24 the quest, CheckQuestReturn 2 - the
town's `quest_check` (Invoke2 8, StartQuest, WorldSelect_NextTo and DungeonRoot by the quest, then -
without flag 1399 - ReserveWorldSelectMenu); no: the list again at its row. Explore asks 0x125; yes:
SelectFreeSpacePort true once (`quest_cancel`), then - faded out, a second - the world select
(Update 0x22; its back the Space Port again, 0x23). Back: faded out, a second, CheckQuestReturn 1. `cr3view --input call:ReserveSpacePortMenu,port:quests,port:row<n>,
port:ok,port:yes` (also `port:talk / explore / back / no / left / right / told / cat<n>`).

Shuffle Quests (comListMenu's `comShufflePanel` at `comListPosition`'s `call_comShufflePanel`, 4.4
left and 2.2 up - ViewShuffleButtonListMenu: on Sub Quests with fewer than ten): asks 0x313; yes -
CrxGameData::ShuffleQuest clears the day's draw (+0x2869c bit 2, the port's `cr3Daily & 4`), FindQuests
again, Sub Quests anew. `port:shuffle`.

A quest's progress (the scripts): the global work's 24 is the quest set off on - its database
`_id` (SpacePortMain: the list item's id; the detail shows the record's `no`), `quest_check` by it
sets the quest up - an item delivery (`item_delivery(item, count)`: the goods held - ItemCheck -
asked for at once, else told and cancelled), a dungeon (WorldSelect_NextTo, DungeonRoot), a town's
person (a town map hit flag 1171 ..). The quest's own steps set flag 1500 (cleared); entering the
Space Port's area with it runs `quest_report` (CompleteQuest, EarnQuestRewards, EndQuest).
DBEmu::EndQuest adds one to the global work's 25 - the quests cleared, which AfterQuestClearEvent
reads (two after flag 2121: flag 2095, main quest 1 - chapter 3; six after 2153: flag 2154, the
s141 scene); the Space Port's clerk (`c121_00`) opens main quest 3 (flag 2157) at nine with flag 6053.
Main quests list once their `flags` say (-600n not set - not yet cleared -, then the story flag: 2095,
2095, 2157, 2173 ..). `_id` is the scripts' `q<id>`; `no` only the shown number (Yae 53 is no. 20).
The quest tab last shown stays for the Space Port's next visit (the second visit after a delivery:
Sub Quests still, not the empty Main). Chapter 4's gate: twelve cleared with quest 71 (flag 6071)
- s160_00301, flag 2169 -, fifteen with 62 - s160_00401, 2170 -, the clerk (2171, s161_00401), j005
at work 12 = 15 (s161_00501, 2172), then twenty with 63 and 2074: the clerk sets 2173, main quest 4.
Rank 1 quests are drawn once a day, so one whose flags open later (62, 71 after main quest 3) shows
after a Shuffle. Kinds met: a talk at the Colosseum desk (`c121_00` in area 1) starting a quest battle
(71), a pickup (`cobj_24`, 62), a person whose talk starts a battle (150), a Terror Cube (`TerrorCube`:
yes, its battle, then `CubeBreak` - 165, 198), a kill count (`KilledSet(dungeon, monster, n)`: works
52 / 55 and flag 1496; each won battle's Battle_Victory_Base - with flag 1400 - CountKilledMonster
adds the fallen of that monster to work 56, a fallen unit having status effect 1, the KO
TriggerSkillToDirection gives it; KilledCheck in the field announces), deliveries. A quest battle's
SetBattleToVista may name a function no script has (q071_t01_00102_evt): VistaMain::LoadScript calls
nothing, so the vista ends at its next step and goes on as any. Team level (Invoke 0) follows the
collection book: the lines with a gene held (Invoke 1). Tests: `cr3tool db <release> quests` lists
the quests; `--input auto` / `auto:gene` / `manual` fights the later battles alone (attack the first monster
- auto:gene its first gene command on a foe first, where one is usable; a guard where a status
shuts both -, take the result), `wander:<seconds>` runs the player round a small circle (the encounters' steps).
A dungeon's town button
(Fld2Main::SM_TownJump) runs the area script's `DungeonExit`. The detail's "{item_cnt}" is the
goods held (GetQuestDeliveryOfGoodsNumber - GetShopItemHaveStock). Itemizing gift 600022 sets flag
28 (DBSystem::SM_ItemizeGift: Explorer Training's step). The tutorial quests (rank 6: Explorer
Training, Basic Combat - the Colosseum -, Using Coins - the Sp Shop's Lucky Box) are
among the Sub Quests. Explorer Training (56, d0212): three boxes (kbox_03 .. 05 - flags 1402 ..
1404, a weapon, armour and accessory), then all three worn by the hero (evt001 on the camp's
closing: 1405, and the area entered again), a box again with Tom Sawyer (1406) worn (1407), a box
with Gift: Tree of Knowledge (1408) itemised (1409), then the Microcommunicator - item 1 in the
camp's New or Field list, asked 0x2a6, CampItemMain's 0x21 exit: Fld2Main::SM_Camp 6, the area
script's DungeonExit - home, where the quest ends. Basic Combat (59): the Colosseum desk (`c121_00`)
calls SetBattleParty(0, 9) and (1 / 2, -1) - FldUtilSetBattleParty's three slots, the battle's party
where the first isn't -1 (BtlBootParam +0 .. +8) - and battle 175: Cremate (241), Electra (1768),
then a guard - RequestModeChange(monster, 1) lets it attack; its 1122 landing on the hero with
status effect 2 passes -, then Chocolate by J (526) and ForceVictory. A guard has no direction,
so no Battle_Direction_End. Using Coins (79): the coin girl (`c923_00`, t0107) gives 5 coins (CoinGet,
flag 2509); a Lucky Box opened (LuckyBoxMain 5: flag 39) - then 1402 -, Special Items bought
(ShopBuyCoreMain: flag 38), and the quest is announced (1403). Rank 2 / 3 quests met: 137 (d0203 -
GetAreaNum counts from 0, Fld2SaveData: GetAreaNo - 1 - its scene and battle 107), 54 (d0203's
evt112_00: battles 168 and 169), deliveries (310: five of item 115 - item_delivery asks, takes them,
fast_report2), Terror Cubes (234), 120 (Dorothy: item 331 delivered). A quest's title and request
(`message\Quest_Title`, `Quest_message`) are by its id, not its `no`. 267 (Marco the Collector)
reports at once with the three old types held (items 100012, 100112, 100212 - kept). The Nameless
Man's Lost Name 1 .. 4 (198 .. 201, each after the one before) are Terror Cubes: d0211's cobj_51
(battle 130), d0310's cobj_52 (131), d0405's cobj_51 through Winterborough (132), d0604's cobj_51 in
the random-floor ruins (133) - CubeBreak's ItemGet_Msg 500040 .. 500043. The hunts (rank 4: 416, 425) count kills (KilledSet) in their dungeon -
`cr3tool couplings <archive> <monster>` lists where a monster is met.

A save keeps the world select's level beside the dungeon (`select <dungeon> <level>`): a dungeon
resumed meets its band's monsters (it fell back to the first band).

The global work (Cr3UtilGlobalWorkGet / Set - the scripts' GetVar / SetVar) holds 100 values; 24 is
the quest set off on.

### The Sp Shop and its boxes (CR3)

The field's Shop button (Fld2Main::SM_Shop - CreatePiucomTop: HeaderMenu 0x42 title 9, SShopMenu
0x74) opens the Sp Shop's top: SshopPositon's call_SshopBg / call_SshopBox / call_SshopItem /
call_SshopVipPanel (the VIP days - SshopVipCount and SshopVipNum's digits, 0.3 left in English -,
or SshopVipDefault), the header's sentence 0x275. A panel tapped (+0x70: 1 the box, 2 the items, 3
VIP) goes on through SShopMenu's table (0x11, 0xc, 4): the boxes (0x12: CreateLuckyBoxMenu,
SetBoxNumberLuckyBoxMenu(0xc, 0x22)), Special Items (0xd: the goods - PiuComMenu's list in CR3-U),
VIP (4: below).

The boxes (LuckyBoxMenu, interface 0x44; its header title 0xb) - IBox's kinds, in order: the gene
boxes on offer (GeneBox: `cltList_gene_01`, `boxBg_gene_01`; constants GENEBOX_PRICES / _AMOUNTS,
coins), a Lucky Box for each item sheet with any entry won (LuckyBox: `cltList_<sheet>`,
`boxBg_<sheet>` - `boxBg_Colosseum_01` for a sheet named with e or v -; LUCKYBOX_PRICES /
_AMOUNTS, coins) and the GP box (GpBox: `cltList_gp_01`, `boxBg_gp_01`; GPBOX_PRICES / _AMOUNTS,
GP). mpBoxBgPositon's mpBoxBgMenu - mpBoxBg_id00's mat_boxBg_d02 the box's background,
mpBoxName_id00's mat_cltList_d02 its name plate -, mpBoxPositon (its own animation: in from the
right) with mpBoxMenu's three call_mpBoxImagePanel (the boxes before, in focus - 1.35 x - and after:
mpBoxImagePanel's mpBoxImage_id00, each picture with its `..A` mask), mpBoxNumMenu (the place and
the count: mpBoxNum_num00's mpBoxNoNum_fr digits) and mpBoxArrowMenu (looped). The box in focus
tapped: mpBoxBuyPositon's mpBoxBuyMenu with three BoxBuyPanels (mpBoxBuyPanel: Icon_fr the amount
- 1 / 5 / 10 frames 0 .. 2 -, Size_fr - its call_mpBoxBuyImage_id the box -, Num_num - Uni_fr the
currency, 0 coins, 1 GP, and four PriceNum_fr digits at digit + 10 x the currency -; Tap hidden, a
press's highlight). A panel tapped: asked 0x123; yes - LuckyBoxMain 5: DBSystem::OpenLuckyBox /
OpenGeneBox / OpenGPBox, flag 39, com_024, the coins again, what came out told.
`--input vs:box / goods / boxprev / boxpick / boxnext / buy<n> / item<n>`.

VIP (the top's third panel, SShopMenu 4 .. 0xb): SshopVipCard over the top, the header's title 0xc,
asked 0x316; yes - under 30 coins told 0x317, else BuyVIP (request 0x5e: VIP_PRICE coins, VIP_DAYS
more up to VIP_DAYS_MAX), com_024. SetVipPanelControl: at 90 days or more the panel is at half and
can't be tapped; the days' SshopVipNum digits from the ones at the first joint. `--input vs:vip`.
A VIP's battles (cr3VipDays 1 or more): the result's EXP and money x the month's vipbonus exp_bonus /
gold_bonus (BattleResultV2Menu, SetParamNumber 0xb27188 case 4: the plain title banners deleted for
btRsltTitleVipTMenu / VipBMenu; btRsltVipPanel at btRsltPointMenu's call_btRsltVipPanel_001 / 002 - "x
n.n", SetRsltVipMenu 0xb27990: comNum01_fr00 at its _002 / _001, the factor 9.9 at most). The base
totals shown first (Update 0xb23e1c state 0, 2.0667 s), then the panels fade out over 0.133 s as
the multiplied digits fade in (SetRsltPointMenuVip 0xb24fb0) and pulse 1/3 s (state 1: diffuse 1 +
p, scale 1 + p / 2, slid by p (x - the EXP row's middle) / 2). `--vip-days n` (tests). The login
bonus and the day used: dbutils::SendVIPLoginBonus below.

People turn (Cr3GimmickData.ChangeDirection(name, target, frames) - Fld2ChangeNPCDirection,
Fld2DirectionManager::SetDirection): about y toward "player" or another person (Cr3GetDirY:
atan2(dx, dz)), slerped over that many updates.

People walk about by their Field row's +0x30 (Fld2NPC::Create / Update): 4 / 5 roam the rectangle of
their `ragdoll_npc_<name>` joint (its place and turn; its scale x 0.1 the sides) - CheckMoveRect: a
point drawn at random, turned to over 4 updates, Fld2NPCAnimeNameTbl's ff01 / ff02 (fn01, fn02,
ff01, ff02, 01, 02, 03); MoveRect: straight ahead at SetMoveSpeed's 0.75 / 4.5 a second (0.5 / 3.0
for c553), set on the ground (a ray from 1 above to 1 below), there within 0.4 or after 10 s: fn01
and a wait of 5 + (0, -1, -2, 1, 2, 2)[rand % 6] s. 2 / 3 (MovePass) follow their own joint of
`<area>p`'s animation, run so they go that fast (SetMoveSpeed: the joint's way over the first
second), facing the way they go. The player within the row's +0x34 (Check: +0x1f0) stops them;
Cr3GimmickData.NPCMove(name, false) (Fld2SetNPCMove - SetMove: +0x1f1) holds them. A standing
person whose model is in Fld2NPCIdle2Name (j001 .. j005, c112, c127), not talking, plays fn02 once
every 10 .. 15 s (Build: +0x1e0 = 10 + 5 x rand; Update toggles +0x1e4 at 0 or at fn02's end);
NPCIdle2Enable(name, on) - Fld2SetIdle2Enable, +0x2a4 - switches it. Met: t0101's
c551 / c552 (4) and c553 (3), t0102's c555, t0107's three, t0302's three, t0303's c652, t0401's c559 / c560 (5).

### A town's shop (CR3)

ShopMenuMain from the scripts' `ReserveShopMenu(shop, clerk, talk)` (FadeOut 5, InterfaceWindow.
CreateShopMenu(shop, clerk), FadeIn; while CheckEndShopMenu: the talk while CheckSelectTalkShopMenu,
EndTalkNextShopMenu after it). `shBgMenu` (untextured, as in the gene lab), the clerk at the shop's
place, the header (0x1a T01_1, 0x1b T03_1, 0x1c T04_1; "Select command." 0x26e), comBtnMenu's Talk
0x11, Buy 0x14, Sell 0x15 (SetShopTopButton), the camp's footer. Buy / Sell (title 0xd / 0xe,
0x26f / 0x270): Items 8, Weapons 0x16, Armor 0x17, Accessories 0x18 (SetShopSecondButton - the
categories 0x14, 3, 4, 5) and `shTabPositon`'s `optSltBtn_fr00` (3 to the right; Buy 0x114 and Sell
0x115, the other tapped switches - SetBuySellTab). One chosen: the clerk away, the list - buying
data\shops' goods of the shop whose flag holds (GoodsAvailable) by their first item's category,
selling the items held (not those worn) at item_para's price - comListPanel rows (icon, name, x the
count, the price on `comListNumUn_num00` with `comListUnIcon_fr00` 0 coins, 1 GP, 2 gold), the
categories that have rows as buttons over it, the focused row's help the header's line. The
focused row again: an Item - how many (CampItemNumberSelect's reels; at most what's affordable and
99 held - none: 0x233 told; `camItemPrice_num00` the price for them, `camItemStock_num00` the count
held) - or equipment, one; asked 0x248 ({itemname}, {currency} 0x249 + the unit) / selling 0x210;
yes: BuyGoods / SellItem, com_024, the list anew. Equipment bought (0x1a): asked 0x20e
({itemname}) - not for character 5 while flag 1155 holds -, yes putting it on the list's character,
the party's first (SetEquipParts: the slot the category - 3), com_003. `cr3view --input
call:cobj_02,shop:buy,shop:second0,shop:row0,shop:up,shop:yes` (also `shop:talk / sell / back / no / tab
/ row<n> / cat<n> / chara<n>`). In an equipment category (GetListCategoryPanelStatus 3 / 4 / 5 -
weapons, armour, accessories): CampEquip2Menu's status (interface 0x6d, SetShopCampEquipStatusParts:
the slot 0 / 1 / 2) for the footer's character - its numbers with the row in focus in that slot -
and the characters' footer (CreateCampEquipMenuFutter: comFtrEquipMenu's buttons; a tap -
GetCampEquipFutterSelectChara - chooses who, com_002); equipment bought goes on that character.
In the others, EquipOwnMenu: comListEquip at comListEqPosition's call_comListEquip, the equipment
held - CrxGameData::GetWeaponCount / GetArmorCount / GetAccessoryCount - at its three
comListNumL_num00, three comListNum_fr00 digits each (leading zeros hidden), against 100.

The scripts' yes / no (EvtWindow.ShowYesNoButton - Cr3EvtWindowShowYesNoButton:
SetYNChoiceTWindowParameter, YNChoiceButton - interface 0xe): the screen dimmed (a black figure at
half the buttons' alpha), comBtnMenu at comBtnPosition's call with `comBtnMenu_io`, fading in over
0.1 s, its panels from joint 10 on - Yes (10) and No (11), com_003 / com_004. (CR2's `choice_io`
isn't in CR3's data: those buttons drew nothing.)

### The world select (CR3)

WorldSelectMenu (interface 0x2b): InterfaceWindow.CreateWorldSelectMenu - a town's
ReserveWorldSelectMenu, the end of `quest_check` - or the Space Port's Explore. From black over 30
frames; the header "Select Dungeon" (0x15; 0x128, 0x129 with the levels, 0x12a asked). The planet:
`t0100star01` - its `t0100star01`, `t0100star01_cloud` and `earth_eff` joints' worlds set outright
(SetJointWorldTransform: 2.3 x the zoom, the pitch about X after the yaw about Y - the game's Y turn
the other way about; the cloud on its own yaw, drifting 0.0007 a frame) - `t0100star00` (1.5 x across
and up on a screen wider than 3:2: Cr3UtilGetScreenType 2) and `t0100star02` (0.28 nearer, 1.5 x the
zoom, turning 0.001 a frame), seen through star01's camera (GetContaindCamera) in its lights, moved
across by the shift (0.15 and zoom 1.1 while a dungeon's levels are up, 0.03 / 0.1 a frame). The
points (libcrx's tables: World_Flag_Tbl 1050 .. 1064 open, Hit_Flag_Tbl 1080 .. "NEXT",
StarNameTable 2 .. 11, 13, 14, 15, 1, 99 - star01's `star01_D<n>`, through the planet's turn,
facing the camera, nearest last; the last at `spBtnPositon`'s `call_spIconMenu`): `spPointMenu`, its
ring (`spPointOff`, `spPointOn` the chosen's: their own animations looped), `spIconMenu` there with
`spIcon_fr00` (the point + 1), `spCheckBtn` (the gift: the dungeon's collection, below) and
`comListHit` ("NEXT"). At first the yaw turned until the first hit point faces the camera mid-screen
(GetDRotation). A point tapped: turned to its pitch and yaw (DAT_00f6af14 / aed8) a third a frame, its
name at `spMapName`, the levels listed (CreateListMenu: World_Level_Icon_Tbl's icon, 0x15 + n - the
first, then those whose flag 1100 + n is set); a level: asked (0xa4: the dungeon's name 0xe9 + the
point - 0xfa for the fourth with flag 6004 -, the level's); yes: Cr3FadeOut 30 frames, two seconds,
GetSelectDungeonNum the point + 1, GetSelectDungeonLevel the level, CheckQuestReturn 3 - the town's
WarpTask (EnterDungeon, SpacePortJump / ppJump). Back from the planet: the same with -1 (the town's
`quest_cancel` without flag 1398), or - from the Space Port - its menu again. Dragged: the yaw a 460th
of the screen's 960 each, the pitch too (a quarter past -0.785 / 0.523), spun on by an 800th, 0.95 a
frame. `cr3view --input call:ReserveWorldSelectMenu,world:point<n>,world:level<n>,world:yes` (also
`world:no / back / list / row<n> / gift<n> / help<kind x 10 + slot> / close`; `--cr3-sheet
sheet:entry[:1]` marks an item sheet's entry won - and new -, entry -1 its prize).

The dungeons' list (`spListBtn`: WorldSelectListMenu, Update 3) - each open dungeon a
WorldSelectListLItem (`comListImgPanel`) behind DummyAddListItem's blank at each end: rows 1.24 apart
(+0xc0) from `comListMenu`'s `call_comListPanel`, the focused one second - the one before it at the
panel's place, the one after it 0.124 lower (+0xc4), three in view (+0xc8) - 0.25 to the left, 1.1 x
and bright (SetSelectFlag: the others' parts and name 0.5). Above them `call_comListCategoryPanel`'s
comListCategoryPanel (Pose: CBg / CIcon / Ctext at its calls) at frame 0x11, Dungeons; the town
map's list (TwonMoveMenu) the same rows under frame 0x0f, Destinations. A row: its picture (`comListImg_fr00`
frame n + 1; from 14 on `sp_list_02`'s, frame n - 13), its ticket (`comListTicket_fr00` frame 1 with
`comListNumC_num00`: the sheet's entries won, a slash - `comNum00_fr00` frame 34 - and its count, two
places each, digit d frame 10 + d, a leading zero blank; frame 0 once all are won), `comListHit` with
its hit flag and the dungeon's name (size 29) at `typeM_L00`. Its item sheet is the dungeon's place
in the table (DAT_0141dae8 + n x 0x150) - wrong from point 13 on, as World_Dungeon_Tbl holds dungeon
14 twice (no d15 sheet), so each later ticket counts another dungeon's; the port counts
`worldCollectSheet(point)`, the sheet the row's gift opens (below). The planet turns to the focused dungeon, its ring on; the
map name hidden. A tap on the focused row: its levels - back (or no when asked) returns to the list,
its focus kept (Update 0xb / 0xc: 0x490 clear); on the next or the one before: scrolled to it
(com_002). Its back: the planet (SetReturnWorldMap). Its OneHelpMenu (btHelpMenu at btHelpPosition's
call: the focused dungeon's name) sits under the header.

The collection (CollectListMain / CollectListMenu): from the gift, Cr3FadeOut 5 frames with the
header hidden, half a second, CreateCollectListMain(World_Dungeon_Tbl[point]) - its sheet
DAT_00f63ad4[n - 2] where 0x1dfff has the bit (else n; past the sheets 0), its board
`cltList_d<DAT_00f63f98[sheet]>` on `mpListBg_id00`'s first material. `mpListPositon` slides down from
7 over a sixth of a second, `mpListMenu` at its `call_mpListMenu_fit0` playing its own animation (the
board in), `mpListBgPanel` there with the board, the badge and the close button. The sheet's entries
in order, each kind to its own places (their panels only anchors - never drawn): an item (below
100000, or 4xxxxx) at `call_mpListItemPanel_00n` (`comListIcon` - item_para's icon), a gift (6xxxxx)
at `call_mpListGiftPanel_00n` (`mpListGiftIcon`), a gene at `call_mpListGenePanel_00n` (its card at
`call_cradModel`, 0.01 nearer, 2.5 x, turned -15 degrees: CollectPanel::SetCardModel) and, once the
whole sheet is won (+0x140), its prize at `call_mpListGiftCmpPanel` (2.9 x). Only those won show,
fading in over 0.133 s (CollectPanel::Step); none held: dimmed (0.549, 0.549, 0.655 - a card half
lit); more than one: `mpListNumPlate` with `mpListNum_fr00` tens and ones. Those new (the entry's
+0x34 - cleared as the screen opens) a second later with `mpListNew` (its own animation, 0.02 nearer;
its material's alpha 0 in the file - SetAlpha sets it outright) and `mpListGetBgPanel_io` behind until
then; `mpListGetEffe` only for those a dungeon just added (CheckAddItem's list - none from here).
`mpListCollected` (`_in`, then `_loop`) with those won (`mpListColNumL_fr00` tens and ones) of the
sheet's count (`mpListColNumS_fr00`) - or, all won, `mpListCmpMenu`. A panel tapped: its name over it
(HelpSet: `mpListHelp`, size 22 at `typeM_C00`). The close button (`tapAreaCP01` / `AP01`) or back:
Cr3FadeOut 10 frames, a second, Cr3FadeIn, the planet.

The prize's first showing (CollectListMenu::Update 6 .. 0xb, the sheet's +0x148 - cleared): com_027,
`mpListCglMenu` at `mpListPositon`'s `call_mpListCglMenu_fit0` (`_in` 1.8 s, `_loop` until a tap
anywhere, `_out` 0.5 s - its own animation's first frame, every alpha 0, the animators' values added
to that, not to the file's 1), then the gene's window (SetGeneParameter(prize, 1, .., not owned)),
once it's closed the prize's `mpListNew` and `mpListGetEffe` (ShinePanel, com_026); a second later
`mpListCmpMenu` and the close button.

From a script (the treasure boxes' `CollectListDisp(dungeon, category, id)` - InterfaceWindow.
CreateCollectListMain, then CheckEndCollectList until it's closed): the same board over the field,
no fades, the entry just added (CheckAddItem: its category - 1 a gene - and id) with `mpListGetEffe`;
closed: slid out, a sixth of a second. `cr3view --input gene:collect:<dungeon>:<category>:<id>`.

The gene obtained window (GetGeneMenu, interface 0x41: InterfaceWindow.CreateGeneGetWindow, then
SetGeneParameter(id, level, .., new) / _attr / SetGeneParameter_Card(id, exp, new) - its level the
one its EXP reaches; CheckGeneGetWindow while it's up - the scripts' CardGet_Msg, OpenGBox_Gene ...):
`feGetPosition`'s `call_feGetMenu` - `feGetMenu` (`feGetMenu_in` to 0.2 s; on a tap on to 0.467,
out), its `feGetPanel` with `feGetName_fr00` frame 2, the gene icon 0xad, `feGetDeco` and the line
(FldAnnounce - message\AnnounceField - 0x11 with {item.name}, size 32 at `tyepM_L00`, so spelt),
fading in with it; `feGetGenePosition` 3 nearer, `feGetGeneMenu` 0.6 nearer (`feGetGeneMenu_in` to
0.267 s, backwards out), `feGetGenePanel` 0.8 back, the card at its `call_cardModel` 1 nearer, 8 x,
turned -17.2 degrees about its normal, then once about its upright (0.314 a frame); a new gene
`feGetNew` (its loop) from 1.5 x to 1 over a sixth of a second, above level 1 `feGetCardLv_fr00`
with `camEquNumLv_num00`'s three `comNum04_fr00` ("MAX", frames 10 .. 12, at its top level). These
parts' materials have alpha 0 in their files - PartsBase::SetAlpha sets it outright. Tappable two
thirds of a second after it's all shown; closed in 0.267 s. `cr3view --input gene:<id>[:level[:new]]`,
`gene:tap`.

### My Page (CR3)

CreateMyPageTop (the field's `feBtnMypage`, VS's fourth small button): MyPageNewTopMain 0xdd and
MyPageNewTopMenu 0xde, the header (title 8) and ItemFutterMenu 0x62 (the team, the back).
`comBgPosition`'s `comBgMenu` / `comBgMark_id00` behind; `mpTopPosition` (`mpTopPosition_in`: its two
joints in from -8 / +8 over 3 frames) holds `mpTopLog` and `mpTopMenu`.
- The log (SetListLogData): 12 `mpTopLogTxt` 0.48 apart on `mpTopLogList`, eight showing, scrolled 0 ..
  1.92 (`mpTopBarCursor` down `mpTopBarMenu`'s barLimitUp .. barLimitLow + 0.15): labels
  AnnounceMenuName 0x2c7 + n at `typeM_L01`, values at `typeM_R01` - play time (0x2c0), enemy kills
  (CrxGameActivities::KillMonster, 0x2c6), battle mode matches (CrxGameData +0x280c0), max damage
  (CrxGameActivities::Damage, 0x2c3), quests completed (CrxGameData +0x1e87c), genes obtained
  (+0x280c4), gene combinations (+0x280c8), gift fusions (+0x280cc; these 0x2c2), N / R / SR genes
  held, stock too (gene_para +8; 0x2c4), their mean level (0x2c5); Japanese in full-width digits.
  CR3-U counts them itself (GameState::Cr3Records, the save's `cr3records`).
- The menu: `tapAreaS0n` / `E0n`, n = 1 story mode (only in the VS mode), 2 the VS mode (only outside
  it) - `mpTopStoryOff` / `mpTopVSOff` over the one you're in, asked 0x2ee / 0x2ef, then GameMain::
  SetVS: VSMain (mode 0x19) or the field -, 3 the presents (`mpTopPresentOff` with none; `mpTopCome`
  with their count, two `mpTopNum` - the ones at `_001` -, leading zeros kept), 4 the picture book;
  `mpTopIcon` (frame n - 1) at `call_mpTopIcon0n`, the mode you're in's not drawn; the menu at frame n
  while pressed, SE com_005 where off. Over 80 presents: 0x2f5 on the way in.

- Get Gifts (PresentGetMain 0x92, PresentGetMenu 0x93 - the header kept, its line the focused row's
  help): `comListSPosition` (in from -5.5 over 5 frames) / `comListSMenu`'s `comListPanel` rows, 0.76
  apart, three above the system window - Accept All (icon 0xc0, 0x2db / 0x2dc) first with two or
  more, then the presents: an item its icon, name, count; a gene icon 0xad and 0x321 ({genename}:
  {generarety} - 0x242 + its grade). The window: the focused one (0x14c - {itemname}, {itemnumber} -
  or 0x2dc) with OK (off where GetBuyCanItemNumbers - an item's 99 - held - is 0) and Cancel (the
  screen closes). OK: ReceivePresent (with one left Accept All goes; none left, the screen closes)
  or ReceivePresents and close. A gene with 50 held (IsGeneFull, the stock not counted): 0x235, then
  a gene to discard - the present's own first (SetGeneDeleteListItem), then the held - on
  GeneChangeMenuCamp's cards, asked 0x236: the present's - RejectPresent -, else RemoveGene and
  ReceivePresent; told 0x237.
- Gene Index (PictureBookMain 0xc6 / PictureBookMenu; the header and footer gone): collection_book's
  lines (_id, available, five genes), six to a page, two pages a spread. All (the eighth
  `mpCatTopMat_fr00`, first chosen): every line, its highest gene ever had (else an empty card); a
  kind (tabs 0 .. 5 kinds 1 .. 6, tab 6 kind 0 - gene_para +0x30): those lines with one of that kind
  had. `mpCatTopPositon`: `mpCatTopBgMenu` (the title 0x21c, the collection rate - 0x21d, those had x
  100 / all lines, three `mpCatNum01_fr00` -, the spread's right page / pages in `mpCatNum02_fr00`,
  the tabs - the others at 0.75 x, half lit), two `mpCatTopCardMenu` of six `mpCatTopCardPanel`
  (card_default 3.6 x at `call_GeneCard`, then the line's _id - `mpCatNum03_fr00`, leading zeros
  hidden - and `mpCatTopNew` over it while not looked at), `mpCatTopArrowMenu` (the spread turned,
  with more than two pages). A card tapped is looked at (CheckTapCard - the save's `cr3seen`) and its
  profile opens: `mpCatDataPositon_in`, `mpCatDataMenu` - 0x21e right-aligned at `typeM_R01`, the
  name at `typeM_C01`, card_default 5.6 x, `message\collection_book<n + 1>`'s text of the line (the
  line's place + 1) at `typeM_L01` .. `L12` (broken at each `\` and the character after it -
  Cr3UtilNPrint), a `mpCatRarity_fr00` for N .. the gene's grade (frame 2n chosen, 2n + 1 not; n
  picks the file); the arrows step through the list's genes had (looked at too); a tap outside
  closes it. My Page's `mpTopNew` shows while any line's highest isn't looked at
  (GetGeneCardNewnumber).

`cr3view --input camp:mypage,camp:button<n>,camp:yes,camp:scroll<rows x 0.48>` (or the field's
`camp:field4`), `camp:row<n>` the presents' rows (`camp:row700 + k` a Gene Index card, `row500 + n`
a rarity), `camp:cat200 + k` a tab; `--present item:count` / `--present g<gene>:<level>` fill the
presents box.

The profile's card tapped (com_003): its page - GeneCardMenu (InterfaceMain::CreateGeneCardMenu,
interface 0xca; SetGeneCardStatus with the profile's gene). Not a server's: DBSystem::ShowCard
extracts from the database archive, into the temp folder, the gene's series' `NNN.jpg` (gene_para
+4; 938 x 640, the art turned on its side), its grade's `r_NN.png` (+8: the N / R / SR frame, 0 .. 2)
and its kind's `e_NN.png` (+0x30: the element badge, 0 .. 6) - both 938 x 640 with alpha, over the
picture - with `index.html`, `style.css` and `jquery.js`, and shows
`file://<temp>/index.html?c=NNN&r=NN&e=NN` (`&rot=1` turned the other way) in the web view: the
three fitted to the screen's height (or width, on a screen taller than 938 x 640), centred, from the
top, on black; a tap (`api://close`) closes it, and GeneCardMenu with it. A file missing, no page.
The pictures lie on their side for a landscape-locked phone turned upright to look: CR3-U draws them
so on Android, and on a desktop (whose screen isn't turned) stands the card upright - a quarter turn
anticlockwise, 640 x 938, fitted to the height.
`camp:row603` taps the card, `camp:row604` the page.

## Battles (CR3)

The battle reservation: `Cr3System.BattleIn(coupling, field, level, music)` /
`BattleIn2(.., music after)` (FldUtilReserveBattleIN; the scripts' wrappers name them `cup, lv,
map, bgm` but pass map second) become the BtlBootParam - +0 .. +8 the party (utils::SetParty's
slots: char_para ids), +0x10 the battle field, +0x14 the coupling, +0x18 the monsters' level, +0x1c
the music. `SetBattleNext(14)` with `SetVistaFuncName2` / `SetVistaMapName` (the scripts'
`SetBattleToVista`) sends the battle on to a vista; else back to the field, where
Fld2Main::SM_FirstEvent runs `evt000` as on any entry - `evt002` instead when the field was left for
the battle (Cr3FieldData's come-from 1: SetComeFromBattleToField, or an encounter's Fld2SaveData(1))
and the battle was lost (BtlSystem::s_ResultParam 1; won 0). CR3 never calls `evt100` itself. The ship's
`s000_d01_00401_evt` reserves coupling 1 on field 44 at level 3 and resumes in `s000_d01_00601_evt`.
That scene opens its vista dialogue panel at frame 0. The first alert subtitle starts at frame 162,
so the panel is initially empty in the original game.

BtlSystem::Init makes the units: the party (createParty: the characters' models - a party
member's CrxModel, GameMain::BuildUnitModel), then the coupling's monsters (CreateMonster:
`mon_cop.mbe` Coupling - id, then three (count, pointer to that many monster ids) slots, each
filled by one of its ids at random; empty where the first id is -1). `mon_para.mbe` Monster: id,
model, texture variation. `model.mbe` Model (64-bit layout `iippffiffii`): id, -, name, sub, width
and depth (/ 10), camera size (MbCameraSize), scale, -, -, flags - bit 0 a parts model, drawn as
two figures (CrxModel::Build): `<name>b<costume>` ("%sb%02d", b01 without one) and `<name>h01`,
each with its own animations. A texture variation replaces the textures' `a` with its letter
where that image exists (CrxModel::GetVariationTexture: `m234a00` -> `m234c00`).

Placement (BtlUnitList::Align, BtlUnit::initializeHome): each side along x in the order made, side
by side by width x scale, the side centred on 0; the party at z = Battle +0 / 10 + half its depth,
turned 180 degrees (facing -z), the monsters at Battle +4 / 10 - half theirs, facing +z (`battle.mbe`
Battle: 21.5, -21.5). The field: `battle_field.mbe` BattleField (id, figure, four floats) - its
figure, its animation looped, its `DirLamp02` the shadow light (BtlField). The units stand in their
type-0 motion, `bb01`, looped (BtlUnit::PlayStayAnimation), the monsters' started apart
(BtlUnitList::Standby: 0 / 1 / 2 s, plus up to 0.5 at random).

The cameras (BtlCameraSystem): every battle camera is a joint of one figure, `Cam_bt` (in
CRDBcam01; 90 cameras, one 30 s animation they all run on from 0) - or a figure of its own where
the name lacks "Cam_bt" (`Cam_human_getset`, `Cam_colosseum_getset`). BtlCameraMotion poses the
figure at its time and takes the named joint's world position (x its scale, 1) and rotation, and
the field of view of the camera the figure holds on that joint (GetContaindCamera); BtlCamera's
own planes are 0.1 and 7000. BtlCameraActor puts it on an actor: position + rotation x the
motion's position, rotation x the motion's rotation. The camera set is the largest unit's camera
size's `model.mbe` Camera row (size, the get-set's end time, then ten names: 0 the get-set, 1 the
command, 2 the party's attack, 3 the monsters', 4 all-attack, 5 / 6 combos, 7 all, 8 chain, 9
up; a name list is separated by newlines).

The start (BtlSysStateStart): phaseStart plays the glass break and PlayBattleIn - the get-set
camera at the origin over the row's end time (size 4: `Cam_bt_getset_M_00`, 2 s); phaseBattleIn
waits for the glass and that camera (or a tap), then PlayGetSet - the same camera seeked to its
end and held - and the battle's start script. The command camera (PlayCommandSelect) is
`Cam_bt_command_PC_00` looped over 26.67 s (one turn round the unit) on the unit's camera point -
its figure's `DummyCP` joint (BtlUnit::VGetCameraPoint) - turned as the unit is, and the picture
moved left by a sixth of the screen (BtlCamera::SetScreenOffsetX(-width / 3): Camera::Render
adds offset / width to clip x).

The way in (GameMain::SetGlassEffect at the reservation, StartGlassEffect as the battle starts:
Framework::PostEffectGlassFragment): the frame as it was caught and held, then broken -
GlassFragmentParam pattern 0 (RadialCenter, what the scripts' BattleIn sets; the patterns' table at
lib 0xf3ca78): the screen's four corners and 230 points at random on its half size, Delaunay
triangles (fixEdge only snaps hull points between corners to the border), each flying from the
middle at 8.7 + 0.06 d pixels a frame (d its distance from the middle), gaining 1.1 + 0.4 d a
second, turning (0.18 + 0.0003 d) x random about each axis, growing from 1 + up to 0.004 by 0.08 a
second; the whole fading out over 0.8 s (+0xe0), SE 0x253. CR2's had other gains (0.55 + 0.02 d,
0.004) and lasted 1.5 s.

The scripts (BtlScriptSystem): `battle_<coupling>` where the coupling's +0x44 bit 0 is set, else
`battle_0000`, run through the event system: Battle_Boot_Base as it boots (battle_0001's gives the
hero status effects 40, 65, 66, 67), Battle_Start_Base once the get-set camera holds (battle_0001's
Battle_Tuto_051: the combat tutorial in the field's tutorial menu - the reference's 286-296 s),
Battle_Victory_Base when won. battle_2006's Battle_Start_Base calls a Battle_Start it lacks (the
game's call fails the same way). 470 of the 471 boot / start / victory calls end
(`cr3tool battlescripts <release>`).

The rules (battle/cr3rules.hpp): a character's numbers from char_para (+0x48 HP, +0x4c MP, +0x50
attack | defence, +0x54 speed | luck as s16 pairs, +0x58.. their growth: base + (level - 1) x
growth / 100; +0x0c bit 0 a guest; +0x10 / +0x14 / +0x18 its weapon, armour and accessory, +0x1c
its gene - a guest's GuestGene row -, +0x20 its attack command: BtlCharacterStatus::
VGetAttackCommandId), a monster's from mon_para (+0x14 its level where set - Gunner's and Axer's
50, the target list's "50" -, else the reservation's; +0x18 its element; +0x1c HP .. +0x28 speed |
luck, +0x2c.. growth; +0x3c / +0x40 EXP and money, +0x44 / +0x46 their growth).

Equipment (CrxCharacter::initialize): a guest's is its char_para row's; anyone else's the save's
(where nothing has been put on, the row's). A character's weapon is drawn (CrxModel::LoadWeapon):
Weapon +0x30 is model.mbe's AttachmentModel (`ipp`: id, the figure - w001_01 -, its texture
variation), its figure and own animation on the body's `DummyWP` joint (j001's at the right hand). item_para Weapon: +0x38 the constant
(VGetWeaponConstant), +0x3c the hits (VGetWeaponHitNum), +0x44 the MP consumption %, +0x48 / +0x4c
lowered physical / magic resistance, +0x50 + 4e an element's. Armor (64-bit layout 13 ints, `_p`,
11 ints, `_p`): +0x44 physical, +0x48 magic, +0x4c + 4e an element's resistance. Accessory: +0x30
HP, +0x34 MP, +0x38 attack, +0x3c defence, +0x40 speed, +0x44 luck, added. A guest's gene
(CrxGene(int)): GuestGene +4 the gene, +8 its level, then eight (type, id) pairs from +0x0c - 0 a
command, 1 a skill; gene_para Gene adds +0x34 HP, +0x38 MP, +0x3c.. s16 attack, defence, speed,
luck at the gene's level (+0x44.. their growth). The prologue hero: weapon 501 (constant 90, 1 hit,
200%), armour 202 (20% physical), accessory 100 (+1 defence), GuestGene 1 - gene 453 (nothing
added) at level 50; attack 400, defence 291.

A command (command_para Command, 64-bit layout `iiiiiiffiii` + `_ip` x 7 + 15 ints + `_pi`): +0x04
its type (0 an attack, 1 a physical skill, 2 magic, 3 support, 4 special, 7 a guard), +0x10 its
target kind (BtlStatusList's collectCommandTarget table: 0 self, 1 an ally, 2 all allies, 3 an
enemy, 4 all enemies, 5 everyone, 6 a random enemy, ...), +0x14 power (below 0: the unit's weapon
constant - VGetWeaponConstant; a monster's its attack command's), +0x18 multiplier, +0x20 its
attacks (the "magic number": Rakshasa Lotus 3), +0x21 each one's hits (below 0: the weapon's -
VGetWeaponHitNum), +0x24 its attack element, +0xa8 spread (a percentage either way), +0xac / +0xb0
HP cost, +0xb4 / +0xb8 MP cost (MbCommandInfo::GetMpCost - kind 0 the value, 1 / 2 a percentage
of the max MP, 3 x the weapon's consumption factor, Weapon +0x44 / 100, at least 1: Rakshasa
Lotus's 20 is 40 with weapon 501, as the reference's MP shows at 505 - 509 s), +0xc0 its formula
row (CommandFomula: action, damage, chain - BtlCalculator's table: 1 physical, 2 magic, 3 / 4 their
chain bonuses, 5 an HP heal, ...); its direction (direction.mbe CommandDirection: +4 the kind, +8
the motion - an AnimCommon type: 10 bi01, 15 bs01). The prologue hero's gene commands: Rakshasa
Lotus, Augmented Electra, Augmented Aquinas, Augmented Healing (All) - 40 / 18 / 36 / 24. A
monster's MonsterCommand row (one a mode): +0x08 element, +0x0c card (a gene), +0x10 actions a
turn, +0x14 attack, +0x18 Last Attack, +0x1c Finest Arts, eight (command, action cost, uses - -1
unlimited) at +0x20, picked by the enemy AI (BtlStatusList::addCommandByAI: think points by the
command's select type +0xc8, its weight +0xcc, a preferred target - BtlStatus::IsSelected); its
skills are the row's eight ids at +0x80 (Gunner's, Axer's and Heterocera's 304: element 4
resistance -50).

Skills (skill_para Skill): +0x20 the condition (0 none), +0x2c the chance, then two (kind,
constant) effects at +0x30 - at +0x40 / +0x44 with the gauge's advantage (MbSkillInfo). Kinds: 1
physical resistance, 2 lowered physical, 4 magic, 5 lowered magic, 3 + 4e / 4 + 4e an element's
resistance / lowered one (BtlElement's table: element 4's 19 and 20), 0x23 percent damage
resistance, 0x24 attack multiplier, ... (BtlSkillUtility).

Damage (calculateBasicDamage, after BtlBasicDamageParam's bonus, status multiplier, the target's
resistance and the attacker's lowered one - calculatePhysicalDamage / calculateMagicDamage), a
hit's: clamp(attack / defence, 0.2, 5) x (power + bonus) x 0.5, then "Status" (x 1.5 with the
gauge's advantage), "Element" (battle.mbe Element: the attack element's row, the target element's
column; + the same-element correction, skill kind 103, and the attacker's status effects of kind 131 + the
element, each constant x its stack / 100), "Resistance" ((r + 100) / 100, r = the
attacker's lowered element resistance - (the target's physical or magic resistance + its element
resistance) + the attacker's lowered physical or magic one, at least -100: each its skills' and
its equipment's; an attacker's skill kind 88 counts the target's resistance skills only where they
lower it, an absorbed element has no element resistance, a target's skill kind 87 leaves the
attacker's lowering out), "Level" (the attacker's gene level / 20 + 1 - VGetGeneLevel: a monster's its
level, a character's its gene's), "Command" (+0x18), "Status Effect" (the target's kind 34),
"Cooperation" (MbBattleInfo's cooperation scales 0 / 1 / 3 / 5 by how many act together), "Damage
Multi" (physical hits: the target's skill kind 112 constants / 100 multiplied - skill 403's 33),
"Team Play" (the attacker's skill kind 115: x 1.3 with two living units of its model, 1.5 with three -
its skill 407 on no unit), "Target Skill" (element 4: the target's skill kind 113 - skill 415's 33, at
the attacker's gauge advantage), the potions' buffs (the Cheet items'), "Critical Damage Percent"; (int), x 10 where the
coupling's +0x44 bit 3 says; then the spread (calculateHpFluctuation: x ((random - 0.5) x spread
x 2 + 100) / 100 - the low end exactly for an automatic command) and the chain bonus (magic: x (1
+ the target's combo value x 0.001); physical: also x the attacker's +0x78 virtual). Attack and
defence carry status-effect multipliers (kinds 36 / 38: GetAttackMultipliers,
GetGuardMultipliers); physical / magic damage the attacker's kinds 54 / 55. A heal (formula 5,
calculateHpHeal): clamp(defence / attack, 0.5, 2) x power x (gene level / 20 + 1) x (1 + the
skills' heal correction).

Criticals and downs: calculateCriticalHit (only where the command's +0xbc bit 4 allows, always
with bit 5): a random byte under the attacker's luck / the target's mapped 8 / 13 / 18 / 24 / 29 /
34 / 39 at 0.5 / 0.7 / 0.9 / 1.1 / 1.3 / 1.5 (+ skills, status effects, the target's bonus); a
critical adds 0.5 to "Status". calculateDown: a hit downs its target where the element's rate is
above 1, on a critical, where the command says (bit 6) or where the target is already down (its
combo chance - BtlBasicStatus +0x6d, set by TakeDamage from a downing hit); a down adds 0.1 to
"Status" and counts the target's combo (+1: the magic chain bonus, x (1 + combo x 0.001)). The
downs last while one side acts (BtlCommandManager::resetChance: the other side acting clears all -
ResetAllChance; the same side's next keeps them unless the last action began with one and did not
carry it on); every hit of an action plays, past the target's death.

The break gauge (BtlBreakGaugeUI, a BtlBreakPoint at -1000 .. 1000: above 0 the party's advantage
- "Player" -, below the monsters' - "Enemy" -, 0 "Even"; HaveAdvantage gives "Status" x 1.5 and
the bigger break bonus): each hit adds its points after its action is calculated
(BtlDamageChunk::AddBreakPointToCalculation, a damage record's +0x50). A hit's points
(calculateBreakPoint, BtlDamageTarget::SetBreakPoint): the command's +0x22 (s16; below 0 none) -
with +0xbc bit 1, the unit's weapon break constant instead (Weapon +0x40: 501's 100; a monster's
its attack command's +0x22) and +0x22 into the bonus -, plus a share of the action's bonus
(battle.mbe Battle +0x60 without the advantage: 100, a critical 50, a down 50; +0x50 with it: 0,
25, 25; status effects' bonus), split over its targets, then each target's landed hits; a kill
adds +0x6c / +0x5c (100 / 50: BtlDamageChunk::addKillBreakPointBonus) to its target's last; a
monster's negative. BtlBreakPoint::Add: the battle's first nonzero points jump to
+-500 whatever they are; from above 0 to 0 or below another -500 first (a break), likewise from
below; held within +-1000. Even() resets it only after a Continue. The side with the advantage acts
first. The HUD (btBrkGauge posed at ((v + 1000) / 20) / 30 s; btBrkName_fr00 0 Player, 1 Enemy, 2
Even, 3 at +-1000) follows the hits as they land.

Misses (calculateHit): a target with a kind 123 effect always evades; +0xbc bit 2 always hits;
else a random byte under +0x1c x the speed ratio's 192 / 213 / 233 / 251 / 269 / 290 (at 0.5 /
0.9 / 1.1 / 1.3 / 1.5; + the target's taken bonus) x the attacker's kind 48 multipliers, less
evasion. A miss does no damage, no points, no down; its popup is MISSED!.

Status effects (skill_para StatusEffect: +0x14 / +0x18 its turns - one between, -1 until removed -,
+0x1c its stack, +0x30 / +0x34 its chance - with the advantage -, four (kind, constant) from +0x38;
BtlStatusEffectList, the visitors multiplying constant / 100 or summing): given by a script
(BattleStatus.GiveStatusEffect - battle_0001's Battle_Boot gives the hero 40, 65, 66, 67) or by a
landed command (its +0x40 / +0x48 list: Guard's 51 gives 2 - kind 34 at 50, damage taken x 0.5
for the turn) where a random byte is under its chance + the luck ratio's -52 / -26 / -13 / 0 / 13
/ 26 / 52 - the target's resistance (a monster's s16 at mon_para +0x48 + 2i, i its index in
battle.mbe Battle +0x70 / +0x78's list: 13, 14, 15, 16, 1; Gunner's 999) - always with +0xbc bit 3.
Kinds: 31 no action, 34 damage taken, 36 / 38 / 40 / 42 attack / defence / speed / luck, 45 / 46
HP healed / lost a turn (a percentage of the max HP: calculateStatusEffectHpChange), 48 hit chance,
54 / 55 physical / magic damage dealt, 123 always evades; the menu's (BtlStatus::OpenMenuInterface:
140 no Attack, 47 no Gene, 66 no Item, 65 no Guard - the first battle's tutorial leaves Attack
alone, battle_0551's Gene; a button forbidden is drawn with diffuse (0.549, 0.549, 0.655) -
comBtn::SelectableSet). At the turn's end each loses a turn (BtlStatusEffect::Update).

A downed unit's command still to come waits (BtlCommandManager::delayCommandByDown: to the back).
The popups (BtlDamageUI::Draw, DamageInfoMes: btBonusMenu with its in, btBonus_fr00 at
call_btBonus_fr on frame kind - 1, btBonusBg_fr00 at call_btBonusBg_fr - frame 1 for kinds 4 / 5;
kinds 1, 3, 6 raised 1.2): 1 MISSED! (the damage's +0x6b), 3 blocked (+0x6e, SE bt_093), 4 (+0x6d),
5 CRITICAL! (+0x6c), after its number.

CR3-U has the base, element, resistances (skills, equipment), level, command multiplier, spread,
criticals, downs and combos, misses, status effects (their numbers, turns, menu, no action, HP a
turn, triggers and end timings, stacks and icons), the delay of the downed, the break gauge, heals,
conditional skills (all their conditions: 9 .. 14 the hit's element, 16 the effects taken away, 26 the bolt
damage taken, 27 the MP changes summed - round 32), evasion, items' effects, cooperations, "Damage Multi",
"Target Skill", the element absorbs (FUN_007e3214: the target's skill kind 6 + 4e, or 125 on any element but a
weakness, unless the attacker's kind 90 - the HP change turned into a heal) and kind 117 (the KO, status effect 1,
held back at 0 HP: the Mimics' 432 - BtlStatus::TriggerSkillToCalculation 0x9b3488); not yet "Team Play" (no
unit has it) or the Cheet items' potion buffs.
Against the reference (part 1): the hero's
first hit 352 at Even (CR3-U: 400 / 170 x 90 x 0.5 x 3.5 = 371, spread 352 - 389), a later one
576 at Player (x 1.5: 528 - 584); Gunner's four 34 and Axer's 40 (32 - 36 and 38 - 42: the
armour's 20%); against a Heterocera (436 - 450 s) Rakshasa Lotus 758 for two - one a critical, 284
+ 474 (CR3-U 282 - 311 and 450 - 498) - then 331 on the downed target (x 1.1: 310 - 342), and at
Player Augmented Electra (multiplier 0.95) 265 / 256 / .. / 265, 1049 for four (CR3-U 251 - 277
each); Heterocera's command 242, 12 - 13 a hit (CR3-U 12 - 14).

Scripted battles: the battle's script (battle_NNNN) runs Battle_Direction_End_Base after each
action's direction and Battle_Turn_End_Base at a turn's end; BattleStatus.GetHp reads the HP as
shown (the direction status, BtlStatus +0x88 - the turn's sums are ahead of it). The spider
(battle_0002): Battle_Boot gives both sides status effect 40 (kind 53, 1: an endure - TakeDamage
never below the least HP, BtlStatusEffectUtility::GetLeastHp: kind 53 a number, kind 121 a
percentage) and the hero AddExtraSkill 430 (condition 28 - every foe's HP at or under 1 -, effect
kind 100: add command 126, all foes, power 80, 3 hits, sure); Battle_Direction_End plays
s000_d01_00801's cut-in once the spider's HP shows 1, then the hero's added command finishes it
(CR3-U lets a skill's added command past the endure - the reference's 1276 kills it; how the game
does is not found).

A turn (BtlSysStateSelect): the get-set menu (EntryGetSet: Battle, Escape - not where the
coupling's +0x44 bit 1 forbids it -, Options; SE bt_001 the first time; the get-set camera held),
then each party member's command (6 Attack - its target -, 7 Gene - the gene's commands, a list -,
8 Item - the items, a list -, 9 Guard - command 51 on itself), then the party's actions and the
monsters' (each side's list in order: BtlCommandManager - the side ahead on the gauge first, the
party at even). Escaping (BtlSystem::Escape): sure with the gauge's advantage, else a random byte
under 240 (the party's level below the monsters'), 244, or 252 (twenty levels above). The win
(BtlSysStateAction::phaseVictory): the result music, the victory, a half-second fade, then the
result - unless story flag 5051 (byte 0x14cfb67 bit 3 of Cr3FlagWork at 0x14cf8f0) is on:
s000_d01_00301_evt sets it, so the ship's battles go straight on.

The interface (BtlInterfaceSystem, CRXParts at 100 pixels a unit): the party's status (btStMenu at
btStPosition's call_btStMenu_fit1: a btStPanel each - the portrait btStChara_id00 with
bt_chaIcon_j<char>, the HP / MP bars btStHp_per / btStMp_per posed at percent / 30 s, the numbers
SpriteNumId - set 1 of SpriteNumberParamPackTable: com_num_01's digits, v from the sheet's foot -,
HP reddened under 20%); the break gauge (btBrkMenu at call_btBrkMenu_fit7: btBrkWinPanel looping,
btBrkGauge at ((v + 1000) / 20) / 30 s, btBrkName_fr00's frame 0 Player, 1 Enemy, 2 Even, 3 a full
break); the commands (comBtnMenu, InterfaceMain interface 0x2c - comBtnPosition's
call_comBtnMenu_fit6, comBtnMenu_io as it opens; EntryCommandSelect's four buttons 6 Attack, 7
Gene, 8 Item, 9 Guard on panels 004..007, each comBtnPanel with comBtnBg_fr00 (its slot), and
comBtnIcon_fr00 / comBtnText_fr00 at the button's frame - the labels images, images_eng's in
English); the targets (btTgtMenu, btTgtMenu_in, a btTgtPanel each: the name at typeM_C01, the bar
btTgtBar_per, the icon bt_targIcon_<model><variant> masked by bt_targIcon_<model>_a); the damage
(DamageInfo: btNumMenu with btNumMenu_in over 0.53 s, the layout btNum_num0N for N digits, a
btNum_fr00 frame each - digit + 10 x the set); the lists (comListMenu, interface 0x2d:
comListPosition with its io, comListCategoryPanel - comListCBg / CIcon / Ctext at frame 0 Genes,
1 Items -, rows of comListPanel 0.76 apart from call_comListPanel - the name at typeM_L01, the cost
in comListNumM_num00 - and comListCursor on the focused; the focused one's help across the top in
btHelpMenu at btHelpPosition's fit8, command_help.mbe's); the result (BattleResultV2Menu:
btRsltPosition with its in, btRsltBgMenu, the titles, btRsltPointMenu - two btRsltPointPanel_numNN,
the EXP's and the money's, btRsltPointNum_fr00 digits -, btRsltInfoMenu, btRsltCharaMenu's
btRsltCharaPanel a member - its shadow, call_GeneCard, btRsltCharaIcon_fr00, btRsltLv_per and
btRsltLvPanel_num00's three btRsltLvNum_fr00 places. The background and the position's own meshes
stand at z 0.03 .. 0.05, in front of the menus' 0 .. 0.02, so the parts are drawn in order over it
- with depth tested they vanish. CR3-U draws them all; walkthrough
Part 7 shows a result).

The cameras of an action (BtlCameraSystem::PlayPlayerMelee: the target's size's attack_PC riding
(target x, 0, 0) unturned, turned 0.2 of the way toward its actor target; PlayEnemyMelee: the
attacker's size's attack_<size> at the target's front (x, 0, Battle +0 / 10), 0.4 of the way).

`cr3view --battle <coupling> [--battle-field <n>]` (44 unless given) plays one: Up / Down, Return
(or a click on a button), Backspace back from the targets; `--input attack,t0,guard,...` chooses
for captures. `cr3tool cr3battle <release> <coupling> <field> [party]` prints its set-up and
simulates it; `--input battle,escape,attack,gene<n>,item<n>,t<n>,guard,result` chooses for
captures.

### The result's EXP (CR3)

The battle's EXP (BtlStatusList::AcquireRemuneration: the fallen monsters' alone - each its mon_para
EXP + (level - 1) x its growth, x (1 + (the monsters' average level - the party's highest gene
level) x 0.02) held to 0.5 .. 2, at least 1 (VAcquireExperience) -, + what the battle's script added
(Battle.AddExperience), x its factor (SetExperienceFactor); then x (1 + every unit's
skill kind 0x6c constants / 100) - GetExprienceCorrection, skill 201's 10 -, the money likewise by
0x6d - 202 -; the Apples' factors - BtlResult::GetExperienceFactor -: `cr3UsedApples`)
goes into
the genes (BattleResultMenu::Update - CrxGene::AddTemporaryExp, SaveExp): each party member's worn
gene, in party order - the first three slots' standing members the whole of it, the rest and the
fallen half - learning its new commands and skills as it levels (gene_command_skill). The gene's level is the highest its EXP reaches (MbGeneInfo::GetLevel); at its top
its EXP is held at that level's. A level up plays com_018. Each card (SetCharaCardData): the
character's icon at frame (character - 1), the gene's level, its bar at (1 - CrxGene::GetExpRate)
x 100 / 30 s - the share of the level done. (EffectGeneUp's card and gene model want the panel's
call_btRsltCharaCard / call_btRsltUpEffe, which btRsltCharaPanel doesn't have.)

### The battle scripts' Battle natives (CR3)

`battle_NNNN` (BtlScriptSystem) is called at its boot, its start, each direction's end
(Battle_Direction_End_Base), each turn's end (Battle_Turn_End_Base), the victory and the defeat
(Battle_Defeat_Base - CR3-U ran no defeat script before). Its `Battle`: GetTurn (BtlResult +0,
counted as each turn's command selection starts - BtlSysStateSelect::phaseStart - a surprise
attack's turn too), GetNumberOfKilledNonPlayer, AddExperience / AddMoney (BtlResult +4 / +8),
SetExperienceFactor / SetMoneyFactor (+0x28 / +0x2c, multiplied), ForceVictory / ForceEnd
(s_ResultParam 0 won / 3 over - CR3-U checks them after the direction, or while choosing; a defeat
script's ForceEnd ends a story's lost battle as over, not lost), HasAdvantageToPlayer / ToEnemy and
GetBreakPoint (the gauge as shown), AddBreakPoint, GetFiledId, AddFieldStatusEffect (battle_0000's
boot: fields 23 / 24 effect 45, 25 / 26 effect 46 - BtlSysStateStart::phaseStart gives them every
unit for good, but one with a skill of kind 0x6a). SetFieldVisualEffect, StopAuto, OpenUI /
CloseUI and AddFieldObject are bound too. Battle 9 grants 100 EXP and 200 ML
and forces the win after turn 5; the ace battles (503, 506, 509, 515) triple EXP and money when
all three fall; battle 3's defeat plays its event and ends.

BattleCommand.SetId(id) / SetIdAndTarget(id, target) queue commands of no unit's
(BtlSysStateAction::VUpdate, states 0xc and 0x12): after the defeat script, any queued are played -
AllEndEffectToCalculation(0xb), the command manager cleared, each added with source -1 and
calculated - instead of the defeat, and the battle goes on; after the turn-end script likewise.
Every battle's Battle_Defeat_Base with flag 5053 (chapter 1's stretch from d02's s101_d02_00101_set
to t01's s102_t01_00101_set) queues 72 - target 11, the party's side, power 100, taking KO (status
effect 1) away: the party back whole, with the voice j005_338. CR3-U plays them so, with their
directions (KO gone, HP its power's percentage of the max).

BattleCoupling.SetId(id) in a victory script brings the next wave: at the victory event's end
(phaseVictoryEvent - its state 4) AcquireRemuneration takes the fallen monsters' EXP and money, then
reinforceByCoupling - BtlSystem::CreateMonster: the monsters gone and the coupling's in their place;
BtlScriptSystem::Initialize loads its script (no boot); the units aligned, the camera's size,
FadeInNonPlayers; then phaseCallTurnEndEvent (its Battle_Turn_End) and the next turn. The party as
it stands, the gauge and the turn carry on; one result at the end has every wave's. Battle 15
(d05) goes on to 16, then 17. Without a next wave phaseVictoryIn plays the result's music
(PlayResultBgm) - after the victory event, not with it.

An item's battle command is item_para's +0x30 (Chocolate 511, Chocolate by J 526; -1 none - field
items as the Microcommunicator aren't listed); +0x0c names no command. BattleStatus.
RequestModeChange(unit, mode) is queued (BtlStatusList +0x150) and applied in phaseStatusEffect
(BtlStatusList::ChangeMode -> BtlMonsterStatus::VChangeMode): that mode's MonsterCommand row - the
attack command, commands, skills and its +8 element.

Tests: `CR3_TRACE_NATIVES=<text>` logs every script native whose name holds the text (`.` all);
`cr3tool event` takes `CR3_TRACE_RESULTS="Cr3Flag.Check(1401)=1;..."` to follow a branch;
`tools/nut.py dis` disassembles a script; `cr3tool texts <release> <message file>` prints one file.

### Monster scripts, triggered skills and cooperations (CR3)

Before a turn is worked out (BtlStatusList::CallMonsterScript) each living monster's
`Battle_Monster_NNNN` runs where its script has one, BattleArgument.GetSource the monster:
BattleCommand.Add(unit, actions, command) (BtlStatusList::AddCommand) gives it that command this
turn in place of its own pick (battle_0005's 1109 holds with 1507 while someone has status 43).
After a direction, BattleArgument is its action: GetSource, GetCommand, WasDown, WasCooperated
(BtlDamageChunk::IsCooperation). BattleStatus.GetIdByStatusEffect is the first unit with one.
BattleCommand.SetId / SetIdAndTarget queue commands of no unit's: after Battle_Turn_End_Base (or
Battle_Defeat_Base - flag 5053's 72, the battle then going on) end timing 11, then each worked out
and played with its own direction (battle_0005's 72 Special Support - BtlAssistDirection, kind 13:
the name 2.0 s, the heal camera Cam_bt_all_PC_00, effect 158 on every target, the popups at the
effect's first hit frame). Then the turn-end list - trigger 12's kind 100 / 101 commands, gathered
as the turn's commands were worked out (BtlCommandManager::TriggerTurnEnd: se 34's revive 1759,
skill 471's 1738) - with the get-set camera, then the turns, end timing 11 and the poison's HP.

A unit with a kind 31 status effect (held, asleep) gets no command menu
(BtlStatusList::InitializeMenu); one with a kind 32 effect (IsNonTarget) or kind 72
(HasProhibitedTarget, unless the command removes it) can't be a target.

A skill's trigger (skill_para Skill +0x1c) and condition (+0x20, its constant +0x24 - BtlSkill::Trigger):
trigger 7 is after a hit lands on the unit (BtlDamageTarget::TriggerAfterDamageToCalculation),
condition 3 its HP at or under the constant's percentage (IsHpPercentLessEqual); its effects kind
97 (AddInterruptCommand: the command next) and 100 (AddCommand: after it) - played even if the
unit is downed or can't act. Battle 5's 1109 has skill 425: at 60% its 1756, whose direction's end
turns on flag 5002 and the cooperation tutorial.

A skill is enabled (BtlSkill +0x14) by its trigger (BtlSkill::Trigger 0x9c60a0: its three uses - a
battle, a turn, a command: +0x10 / +0x14 / +0x18, -1 unlimited - not 0, the condition holding, the
chance - +0x2c / +0x40 of 256 - rolled; each use above 0 one less) and stays so until its end timing
(+0x28 - BtlSkill::End: every end-timing call ends the status effects and the skills alike); a skill
of no trigger is on from BtlStatus::Initialize's trigger 0. Only enabled skills' kinds are read
(BtlSkillVisitor): Critical x2 (1, trigger 3 on the unit's own attack - condition 4 - kind 69: a
critical's damage x 2, calculateBasicDamage's last step), Critical First Attack (2, once a battle),
the blocks (121 / 122: their chance rolled at trigger 4, the command's hits all blocked). At every
trigger the enabled skills' kind 60 status effects are given - one held gains an accumulation alone
- and their kind 61 ones taken away (452 / 454: the Death Mask's 78 / 79 by the gauge's side).
Trigger 5 is a command aimed at the unit, before its HP changes (+0x1c the total change: Narrow
Escape 134 - lethal at full HP, once a battle - and Blue-Moon Brave 132 hold it at 1 HP - kind 53 -,
status effect 109 then casts Braveheart 1525 at trigger 8); trigger 6 the break gauge crossing 0,
every unit, end timing 5 straight after (Emergency Guard 126: Guard for the side that lost the
advantage). The turn's uses are restored at its end, the command's at each command's start.

A cooperation (BtlCommandManager::calculateCooperation): a command with +0xbc bit 7 (gene
commands 241 ..), not a skill's, its unit free of kind 47 for a gene's (bit 0); a random byte
under 154 with the gauge's advantage, else 77, + the unit's skills' kind 80 (battle_0005's turn
end gives the party 431: +256). Then BtlCommandList::GetCooperation takes in every later command of
the side's that is the same command (on the same target where it takes one enemy), its unit
able: one action, each unit's hits in it, each damage x battle.mbe Battle +0x80 / +0x88's scale
by the units in it (0, 1, 3, 5). Battle 5 is won by one (Battle_Direction_End: flag 5002 and
WasCooperated - its scene, 25 EXP, 60 money, ForceVictory); its party needs two members wearing
genes with a command in common (the gene swap tutorial's), else its turn end's hint scene.

A command's +0x50 / +0x58 list is the status effects it takes away where it lands
(HaveRemovesStatusEffect - battle 5's 1756 lets go of the held hero, battle 7's 1844 of the
party); a kind 72 effect bars targeting but for a command that takes it away. Target kinds 10 /
11 are the player's side whoever uses them. Every unit's status effects count down at a turn's
end, a fallen one's too (battle 7's hold timer 161, read through GetIdByStatusEffect's first).
BattleStatus.LowHp(id, share): the HP as shown / the most at or under the share (a float,
IsDirectionHpLow). The command menu waits while the battle's script runs (a turn end's scene).

### The continue (CR3)

A defeat (phaseDefeatEventStart: the result 1, Battle_Defeat_Base), where the coupling allows it
(MbCouplingInfo::CanContinue: mon_cop +0x44 bit 5) and no script ended the battle, opens
BtlContinueUI - ContinueMenu, music 0x2f: btCtnPositon's call_btHelpMenu_fit8 the OneHelpMenu
(AnnounceMenuName 0xbe), call_btCtnJemCoinMenu_fit4 btCtnJemCoinMenu with the continue gems held -
item 400006, the count CreateContinueMenu passes (param 4), btCtnNumJ_num00's two btCtnNum_fr00 -,
call_btCtnBtnMenu_fit6 btCtnBtnMenu (_in) with two contBtns (btCtnBtnPanel at
call_btCtnBtnPanel_001 / 002): give up - comBtnBg frame 8, icon and text 12 - and revive - 1, 13,
its price btCtnbuyNum_fr00 frame 0 -, the latter dimmed with no gems (param 6, SelectableSet).
Give up asks `AnnounceBattle` 0x2a; revive asks 0x2b, or with none AnnounceMenuName 0x132's alert
("{jem}" the count). The buttons close while it asks. Yes to giving up - or a defeat that can't
continue - is the game over (BtlGameOverUI, GameOverMenu: btGameOverMenu at btGameOverPositon's
call_btGameOverMenu_fit0, its own animation to its end; then FadeOut(0.5) and the field's
`evt002` - EventBattleLose takes the story's flag back, the event box ready again -, never the
SetBattleToVista the win would go on to). Yes to reviving: one gem paid
(PaymentJem) and phaseContinue - command 59 (all the player's side, formula 18, 100: HP and MP
whole), the gauge even (BtlBreakGaugeUI::Even), the battle's music again, the next turn.

### The hit effects (CR3)

BtlDamageTarget::PlaySingleHitEffect, on every hit that lands (BtlUnitList::PlayHitEffect, at the
target): the command's CommandDirection +0x2c effect (direction.mbe column 9 - the attacks' 1 and
3, ...), and with +0x59 bit 0 the critical's (4, GetCriticalHitEffectId) and the element's (element
+ 4, GetElementHitEffectId). +0x58: bit 3 a random offset round an ellipse (a whole degree a: x
+0x60 sin a, y +0x64 cos a, unturned), bits 6 / 5 / 4 a random whole-degree turn about z / y / x
(getOffsetRotation 0x985c58: the quaternions multiplied in that order, then by the effect point's
turn - BtlUnit::PlayHitEffect 0x9de81c), bit 7 a random size (rand x 2 - 1) x +0x68 + 1, bit 2
times the target's effect scale (GetEffectScale: the Model row's +0x28 x the model's scale). The
attacks: 1 bits 3 (no offset), 6, 7; 2 bits 3 to 7 (0.5 / 0.5). `data\effect.mbe` "Effect", 56-byte
rows: the id, the figure (`be001hit01` ..: geom, skel, its own animation, some with `.sprk`
particles), two sounds (the first played with it), floats. The figures blend additively (SRC_ALPHA,
ONE) or take their dark parts off (REVERSE_SUBTRACT).

Shot and ShotMagic release a projectile at an animation marker. CommandDirection supplies the
projectile IDs (+0x18 count, +0x20 array on the 64-bit releases), source and destination effect
points (+0x30 and +0x34), speed and acceleration (+0x3c and +0x40), and waypoint spread and
fraction (+0x44 through +0x54). BtlBullet moves along a three-point Hermite curve. Arrival
dispatches the hit effect at +0x38's point, and its own timer delivers damage. The Ranged
direction has direct hits and can use the same shooting motion without a projectile.

Every motion of a unit brings its `AnimDirection` row's sound (+0x10) and up to five effects
(`BtlUnit::changeAnimation` `0x9dcc14`, `updateMotionEffect` `0x9e1484`; 0x20 bytes each on the 64-bit
releases, from +0x28: count, ids, first and last frame - < 0 till the next motion -, effect point,
flags - bit 0 follows the point, bit 1 kept into a motion with the same one). They are the weapons'
swings and trails, j004's staff's light, and all that surrounds a Last Attack or Finest Arts while
the stage is hidden (j006's bt02: effect 216, `be156chr01`).

MagicCast plays the source's motion, with bm01's card effect on the left hand. The row also names the caster
camera. At the motion's change marker, eligible gene casts show the equipped cards in caster
and partner order. The one-, two-, and three-card overlays last 35, 38, and 41 frames at 30 Hz.
If the caster camera ends during the overlay, the battle scene pauses until the cards finish.
The receiver then uses the camera kind in CommandDirection. It dispatches the effect on the
target, at the selected side's mean EP5 Z for group magic, or at the field origin for field
magic. These effects have their own damage timer and animation lifetime.
Locator rows in `data\\locator.mbe` supply the units' effect joints and offsets.

### The final battle (CR3)

Battle 69 (s484_t01_00101_evt's BattleIn(69, 1, 58, 50): monster 1798, HP 1,000,000) is won in
the battle script, not by damage:

- Battle_Boot gives the hero AddExtraSkill 473 and 476.
- Skill 476 (no trigger) has kind 127 with the gauge's advantage: command 128 at the top of the
  hero's command list (BtlStatus::OpenCommandList - BtlSkillVisitor(0x7f, HaveAdvantage)).
- Skill 473 has trigger 10 (after the unit's own command - BtlDamageChunk::
  TriggerAfterCommandToCalculation) and condition 19 (that command is the constant, 128). Its
  effects are kind 97 (interrupt with command 130) without the advantage, and kind 126 (a
  no-target interrupt - AddNoTargetInterruptCommand - with command 129) with it.
- Battle_Direction_End counts each 128 used with the advantage in var 67 (1 .. 7). At each count
  it names the vista (SetVistaFuncName / SetVistaMapName): s484_d16_00301_evt, s484_d08_00501_evt,
  s484_t01_00701_evt, s484_t03_00901_evt, s484_t02_01101_evt, s484_t01_01301_evt,
  s484_t01_01501_evt.
- On command 129, Battle_Direction_End plays the strike, and at var 67 = 7 it calls ForceEnd.

SetVistaFuncName sets Cr3ScriptWork's reserve 3. A battle that reserved a vista this way goes to
it when it ends (CR3-U: endCr3Battle, as SetBattleToVista's battle-next 14 does). That is
s484_t01_01501_evt, then s484_d16_01701 (MainQuestClear for quest 16 - flag 6016), the s490 /
s491 epilogue across every town and dungeon, and back to t0104 (no script reserves the credits
here). A skill's effect pair is chosen by its side's advantage: +0x30.. without it, +0x44.. with
it (Cr3BattleRules::skillEffects). Battles 67 (monster 1768, HP 600,000) and 68 (ended by its
script) come before it.

Test aid: `--input guard:party` makes hits on the party do no damage for the rest of the run
(Cr3BattleRules::partyUnhurt). With it the final battle plays out as scripted: seven 128 / 129
calls, then ForceEnd. Its 67 still needs `win`.

### The area scripts' camera, quake, motions and scroll (CR3)

These natives were stubs in the 3D areas; they are now bound through the area runtime:

- Cr3FieldMapCamera.SetScriptCamera(eye xyz, target xyz, frames) (Fld2SetFieldScriptCamera,
  Fld2CameraScript::SetupCamera / Update) moves the camera's eye and target in a straight line
  from where they are to there, over frames x GameSystem +0x148 (1/30 s), at once for 0.
  SetScriptCameraPosition / SetScriptCameraTarget(x, y, z, frames) move one and keep the other.
  ResetScriptCamera brings back the field's own camera.
- Cr3System.StartQuake(width, from, to, frames) / StopQuake shake the picture (QuakeControlTask).
- Cr3GimmickData.SetMotion(name, motion) (Fld2SetGimmickMotion) plays a person's animation by its
  name (Fld2NPC::SetEventAnim, blended over 1/6 s). A block's or check object's is
  `<model>_<motion>` (Fld2Block / Fld2CheckObject::SetMotion). Both are looped.
- Cr3GimmickData.SetMapScrollSpeed(material, u, v) (Fld2TaskMap::SetScrollSpeed) sets the map
  material's ScrollSpeedSet1 (0x55). d16's lifts (Lift_Down / Lift_Up: cobj_17, cobj_34,
  cobj_47) use all of these.

d16 (Theia's Nerve Center) is a door puzzle:

- d1602's step switches fswc_00 / fswc_01 set 4024 / 4025.
- d1604's m227_00 (battle 1875) sets 4026, and the next area entry sets 4175, which opens cobj_06
  to d1606.
- d1610's m311_00 (battle 1879) sets 4041 and then 4177, which opens d1609's cobj_27 to d1612.
- The lifts take the party on: d1606 to d1607, d1612 to d1613, d1618 to d1619.
- d1619's cobj_49 leads to d1620.

### The battle's announcements (CR3)

BtlAnnounceUI puts one line at a time in InterfaceMain's BattleAnnouncementMenu - a OneHelpMenu
(btHelpMenu at btHelpPosition's call, white text), up for its seconds (below 0: until the next),
then closed. What CR3-U shows of them:

- Each action's (BtlDirection::openAnnounce, 1 s - 1.5 for a few directions): the command's name
  (command_name.mbe), an item's own if one was used; "{source}" the actor's name, "{assistant}" the
  partner's. The plain attacks (commands 1, 2) have none.
- The start (BtlSysStateStart::phaseStart): the first strike or surprise attack, 2.5 s (Random
  encounters, above).
- Escape (phaseEscapeStart): `AnnounceBattle` 4, the question, held, with the button list's two -
  BtlInterfaceSystem::EntrySelect: buttons 10 (OK) and 11 (Cancel) on panels 006, 007. Cancel - or
  the back key, com_004 - goes back to the get-set; OK escapes (BtlSysState::escape) - 5 for a
  second and away, else 6 for a second and the monsters' turn.

- Status effects given (BtlDamageTargetList::openStatusEffectAnnounce, after the last hit): those
  with lines - StatusEffect +0x74 / +0x76 for a monster target (one / several targets), +0x78 /
  +0x7a for a character; -1 none. One effect on one target: its line, "{target}" the target's
  name; several on one: the command's +0xe8 (Command column 41's low short), else 99 / 0x6a; the
  same one on several targets: the several-targets line.

- A drop (BtlMonsterStatus::vDrop, once, as the monster falls): mon_para Monster +0x70 and +0x7c,
  (kind, id, chance) each - kind 1 an Item, 2 a Weapon, 3 Armor, 4 an Accessory, 5 a Cheet item,
  6 an Event item, 7 a Gift, 8 a seasonal one (only during its event); rand() % 256 under the first's
  chance its first, under the two together its second, else none. Announced (vAnnounceDrop:
  `AnnounceBattle` 0x1d, its "{item.name}"; com_013) and, at the result, one of it in the bag
  (VAcquireDrop, MbDropInfo::AddToSaveData). The frogs: item 234 at 39 / 256, item 3 at 6.

The assists' (OpenAssist), Analyze's HP (OpenHpAndMaxHp), the field effects' (AddById), stolen
gold and the drop-rate bonuses (skill 85, kind 0x83) are in too.

The target kinds (Command +0x10, MbTargetType - BtlStatusList::collectDamageTarget*): 0 self, 1 a
party member (the actor's side), 2 all of them, 3 an enemy, 4 all enemies, 5 everyone, 6 a random
enemy, 7 another, 8 / 9 either side's one / all, 10 / 11 the player's one / all, 12 / 13 the other
party members' one / all. A command whose CommandFomula is -1 does no damage - its status effects
alone (the crabs' defence up, 312).

## Parameter tables (`data\*.mbe`, EXPA)

`MbParameterManager::structParam`: `EXPA`, u32 table count; per table a u32 name length, the name
(NUL-padded to it), u32 row size, u32 rows, then the rows. Then `CHNK`, u32 count, and per entry a
u32 file offset, u32 size and the bytes (a NUL-terminated string): the pointer slot at that offset
is pointed at them (`0xcccccccc` until then). The 64-bit builds start each table's rows and each row
8-byte aligned (4 bytes skipped where not) and their pointer slots are 8 bytes; the Vita's are
packed, 4-byte slots (`char_name.mbe`: rows 0x18 against 0xc). The columns' types are not in the
file - the game reads each table with its own code, by its name; the CHNK entries show which slots
are strings - or arrays: mon_cop's slots point at their monster ids. A table whose rows are a
multiple of 8 long reads either way, so the layout is the release's (64-bit for iOS / Android),
the other only if that fails. 63 files, 109 tables, 27,884 rows, the same in every release
(`tools/mbe.py`; in the engine `assets/mbe.hpp`, rows read by a column layout - `i`, `f`, `p` a
pointer slot, `_` the pointer alignment alone).

## The game database, offline (`data\*.bson`; db/cr3db)

CR3 was an online game: DBSystem::Request(id) queues a request, its SM_<name> sends JSON to the
game server and reads the answer into CrxGameData. Every release also carries the server's rules
(DBEmu) and its tables (48 `data\*.bson`; the iPhone's and Android's byte-identical, the Vita's a
little different). The Vita turns emulation on (GameSystem +0x1af; Android's +0x1b3 is a debug
menu switch, "Emulation"): DBSystem::AddRequest queues only the requests CheckEmulation lists, and
each handler calls its DBEmu function and finishes with the code it returns (FinishRequest, +0x1bc
= utils::GetSyncResult: 200 done, 0x192 full, 500 none such, 1000 an error); the rest are dropped
unqueued. The port plays every release that way and never contacts a server.

The requests: ids 0 .. 0xa3, named by the Vita eboot's table after the handlers (0x815e8a80: 5
state-machine entries, then a handler per id; the names 165 x 8 + 19 x 4 on). 77 are played
offline (`cr3Request(id).offline`): Auth, Save / LoadPlayer, AddItem, the genes (Add, Remove, Move,
Enforce, Enhance, Merge, Sell), the boxes (PickTreasureBox, OpenTreasureBox, OpenGBox,
OpenItemSheet, OpenPrizeBox, the GP / lucky / gene boxes), the presents, quests, tickets, gifts,
BuyGoods / SellItem / UseItem, the VS tournaments, missions and battles, VIP, Sync / Sync2. The
dropped: friends, visits, messages, the bazaar, colosseum matching, research, rankings, payments,
EnterDungeon (the server's gems), and the debug DB tools.

MVGL "BSON" is not MongoDB's: `BSON\n` and 3 bytes, then chunks - a type byte, the size (byte 1 x
0xffff + the u16 at 2, its 4 header bytes counted), the name at +4 (an offset into the text
chunk), the value at +8. The first chunk is the root; type 0x20 the text (NUL-ended strings from
+4 - its size falls short of the last few, which the game reads to their NULs regardless); 3 ends
a list. 1 an object, 2 an array: the count at +8, the chunks from +0xc to the list's
own end (an empty one is followed directly by the next chunk); 0x10 an i32, 0x11 an f32 (both read
as either: BsonMarshaller::GetI32 / GetF32), 0x14 a string (+8: its text offset). No other types
occur. CrxGameTable::Load reads them by Declaration tables of (type, count, name, offset): the
constants (`constant`'s one row, 162 fields - GOLDKEY_MASTER_ID 400005, GOLD_MAX, the seeds'
monthly ids ...) from libcrx's 0x011aa158.

Full item ids (CrxGameData::AddItem_Sub): an Item its own id (item_para Item 1 .. ); 1xxxxx a
weapon, 2xxxxx armour, 3xxxxx an accessory (100000 x the category + the table's id); 4xxxxx,
5xxxxx other goods (tickets, the gold key 400005, gems 500001), 6xxxxx a gift. 99 of one at most:
dbutils::EarnItemPrize sends the rest to the presents box (SendPresent, from PRESENT_FROM_SERVICE).

Item sheets (`bingos`, CrxItemSheetTable 0x150 bytes): a dungeon's treasure prizes - `_id` (d02
..), up to 17 `items` (category "gene" a gene, else an item by its full id; item_id) and the
`result` for winning them all. DBEmu::DoOpenItemSheet draws from the entries not won yet (all of
them once the sheet is done, or with `all`), shuffled, the first won; with a key one gold key is
spent, with a flag that flag set; the first time every entry has been won the sheet's result is
given too. MarkItemSheet / UpdateItemSheet keep each entry's "new" mark (won since the last
open) and the sheet's newly-done flag; _PickTreasureBox draws n entries not marked (any, with all
or the sheet newly done; any at random once they run out). The scripts: Cr3GimmickData.
OpenItemSheetRequest(sheet) (Fld2OpenItemSheetRequest: OpenItemSheet, no key, no flag),
SetItemSheetName, GetOpenItemSheetItemNo / Type (the prize: its id, 1 a gene). `cr3tool db
<release> [sheet]` lists the tables and plays each rule once from a new game.

The rest of DBEmu (libcrx 0x71b350 .. ; the Vita's Sync2 at 0x8107a1b0 reads cleanest), each a
`Cr3OfflineDb` call that finishes the request with its code:

- Login (Auth offline): CrxGameData::CheckDateChanged, then GetThisMonthMaster. A new day (it
  turns at DATE_LINE_HOUR): the day's marks cleared (CrxGameData +0x2869c: bit 0 the ticket, 2 the
  quests drawn, 3 the VS mission), a LOGIN_BONUS_COIN_MASTER_ID present, DATE_CHANGED_GP_BONUS GP,
  DATE_CHANGED_CHEERPOINT_BONUS cheer, DATE_CHANGED_CLEAR_FLAGS cleared. GetThisMonthMaster: rows
  whose `sdate` .. `edate` (MMDD, this year, the end day whole, never wrapping past December: a
  0701 .. 0531 row never holds) hold today - `vipbonus` (exp / drop / gold bonus), up to five
  `geneboxschedules`, `flags` (their flag set), the VS reward sheets.
- Money: gold (+0x1ebc4), Oz coins and GP (+0x1e76c / +0x1e774, each with a spent count after
  it), the gene stock's room (+0x1e768) - a new game's all 0. utils::GetGold / GetCoin add
  (GoldGet / CoinGet), SetGold sets, Check* read.
- Shops (`shops`: _id "T01_1" .., `goods` - _id, gold, GP, coin, up to 3 items, flag): BuyGoods
  (coins short 0x3f2, GP 0x3f3, gold 0x3f1); SellItem pays item_para's +0x18 (column 6: a fifth of
  the buying price); UseItem; UseContinue (CONTINUE_GEM_MASTER_ID); ExchangeGem (99 GEM_MASTER_ID
  for a continue gem); BuyGeneStock (GENE_STOCK_PRICE coins, the room + GENE_STOCK_CAPACITY_ADD to
  _MAX); GetDailyItem (`dailyitems`, once: its flag; 0x193 had).
- Boxes: OpenGPBox(n, GP) - a sheet won from (+0x14a) at random, n of its entries, any;
  OpenLuckyBox(sheet, n, coins); OpenGeneBox(box, n, coins) - `geneboxes`' baskets by `prob`, a gene
  of the basket at random (masterId, exp, commands); OpenPrizeBox("ocean") - 16 (item, count) at
  libcrx 0xf30fe0 by the draw's low 4 bits, flag 4026 set.
- Genes held (CrxGeneData 0x74: masterId, exp, 16 command slots, +0x5c its id, +0x70 locked): 50
  (GENE_CAPACITY) plus the stock's room, then the presents box. utils::GetGene(id, level) - the
  first free of the 50 -, CheckGene (a count), CheckNewGene (never had: the gene book).
- Presents (100, the oldest dropped): ReceivePresent(s) (a login-bonus coin is LOGIN_BONUS_COIN
  coins; some left 0xce), Reject / DropPresent, EarnPresent(1 .. 4: genes 10, 13, 11 at 1239, 2869,
  27674 EXP; a gold key), ClearPresents.
- Gifts: MergeGift (`mergegifts`: its gene_id for the gifts given), ItemizeGift (`itemizegifts`:
  the gift for its item).
- Quests (`quests`: the Declaration's _id, `_no` - absent, read at text offset 0, which is `no` -,
  stime, etime, flags x 6 (< 0 one clear, > 0 one set; their `expr` JavaScript is not read), lv,
  rank, item_id, item_count): FindQuests - rank 0 all listed (20 at most); ranks 1 .. 4 shuffled
  into ten slots, 4's up to 10 from slot 0, 3's up to 6 from 4, 2's up to 3 from 7, 1's up to 10
  from 9 downward, the later over the earlier, once a day; then 5 / 6's up to 10. Begin / End /
  SetQuest; EarnQuestRewards (`questprizes`: item, gold, genebox, luckybox, else a gene; taken
  already 0x3f9). utils::SelectQuest is a menu (DBSelectQuestTask) the port has not yet: none chosen. No shipped
  script reaches it: the `select_quest` helper is defined in 36 scripts (twice in d10) and called by none, and the
  library names only the debug `test_select_quest` script.
- Tickets: GotTicket (today's had), ReceiveTicket (item 118, once a day; 0x3ef).
- Sync2(event): an event's gifts - the tutorials' genes, quest56's, s100_t01_00702's two gold keys,
  s272_t01_00401's pairs of gifts, c140's, t02_kbox_03's item 59.
- Genes (gene_para.mbe Gene, 13 ints a row the same on all three: id, series, grade, top level,
  EXP curve, rank, type, -, worth at level 1, worth a level more, price likewise, kind; ExpTable:
  a level, then each of 5 curves' EXP, -1 past its end - level 1 has none, 0; gene_command_skill:
  gene, level, type 0 a command / 1 a skill, id). A gene's level is the highest its EXP reaches
  (MbGeneInfo::GetLevel); its slots 0 .. 5 its own, learnt in the rows' order as it levels (a free
  slot, else over 0 .. 5 in turn), 6 and 7 inherited (CrxGameData::InheritSkill - the Vita's: 6,
  else 7; Android's decompiles as both). InitGene relearns a gene with no slots from its level.
  Rarity: a gene's place in its collection_book line.
- MergeGene: the pair in mergeGene2 (ids a, b, result), else - one series - the lower grade's,
  else the gene of kind kMergeKind[a][b] (libcrx 0xf31060, 7 x 7), the lower grade of the two, not
  type 1, whose rank is the least above half the two's (else the most no higher than half + 1);
  both at their top level and its rarity under 2: the next gene. EXP: (a's worth + its per-level x
  (level - 1) + b's likewise) / 4, to its top. Two of the parents' commands and skills (slot by
  slot, a's command, b's, a's skill, b's; once each; none the child's own) at random, kept as
  inherited. 100 gold a level of the two.
- EnhanceGene (InterfaceMain::StartIntensificationSynthesis): the fed genes' worth at their level,
  1% more for each of the target's kind; 100 gold a fed gene x the target's level before.
  EnforceGene: mode 1 a seed (*_SEED_MASTER_ID, 27, and its *_AMOUNTS x n to attack / guard /
  speed / luck; GENE_ADD_MAX in all; the seed not used up here), 2 the EXP, 4 the slots the menu
  worked out (items: MbItemInfo's field effects 1 .. 4 stats, 5 levels, 7 / 8 skills), 2 .. 8 use
  n. SellGene: price + per-level x (level - 1). MoveGene: the 50 and the stock.
- EnforceItem(item, material, level, gold): the material attached to the equipment at that level
  (CrxItemData +8 / +0xc), used up. BuyMP: VS_MP_PRICE coins. BuyVIP: VIP_PRICE coins for VIP_DAYS
  (to VIP_DAYS_MAX); BuyVIPTrial: VIP_TRIAL_DAYS, once. A new day uses a VIP day, then (still VIP,
  daily bit 4) dbutils::SendVIPLoginBonus: a gold key and item 106 as presents. PollMessage: the
  `news` rows whose dates hold today (their text ids); the emergencies are the server's (the table
  is empty in every release).
- The VS mode's rules (the Vita's DBEmu; their state a block of the save - CrxGameData +0x28550 ..,
  the Vita's 0x81641b38 ..; CR3-U's `cr3vs` lines): GetVSTournaments lists `vstournaments_cli`'s
  rows (_id, mode 0 / 1, ghost, icon, level, bgm, flags, clear_flag, exp, mapId, three couplings,
  count - the battles to win -, rule, prize_gold / _icon / _category / _id / _count, season_item_id,
  season_prob, perfect_flag, banner, sdate / edate: up to five MMDD windows) whose window holds today
  (none: always) and whose flags are set, with their rule's wildcards (`vsrules`: 22 flags) and
  whether cleared. BeginVSTournament(k, boosts): its window still holding (else 0x7d6); the boost
  items chosen (`vsboostitems`: _id, type, const, prob, price, icon) used, one each, or bought with
  Oz coins at their price where none is held (0x3f2 short); the score and battles cleared; the
  week's score cleared on the first Monday since it began (CheckVSScoreReset); the season
  (`vsseasons` in its dates: a new one's points from 0, its count the points a level) and whether
  its item may drop (season_prob %, or certain with boost VS_BOOST_DROP_RATE_BONUS_MASTER_ID).
  EndVSBattle(score, mission, lost): a won battle adds its score (VS_SCORE_MAX at most) and mission
  tally. EndVSTournament: the score to the week's (999999999 at most), the tally to the day's
  mission - its goal reached: a boost item (the mission's: 1 .. 8; VS_BOOST_ITEM_COUNT_MAX), its type's
  rank up -; a draw from the month's `vsscorerewards` sheet for each of `vsscore`'s totals the week's
  score passed; then EarnVSTournamentReward - its count of battles won: OBTAIN_GP_VS_END_TOURNAMENT GP,
  its prize (category 6: one of `vsprizes`' items at random; 3: its gene box; prize_gold is shown,
  not given by DBEmu), the season's point (a level per its count: a draw from
  `vsseasonscorerewards`' sheet), the tournament cleared and its clear flag set. GetVSMission, once a
  day (daily mark 8): an undone mission's rank down (to its best - 5, 1 at least), then one of
  `vsmissions_cli` (_id, count - missions done it needs -, type, level, 150 (low, high) goal pairs by
  rank) not the last, its goal drawn from its rank's pair. PickWildcard: the chosen tournament's
  wildcards shuffled, PICK_WILDCARD_NUM of them. `vsscore` is one object, not an array. `cr3tool db`
  runs a tournament on a fixed day; the VS mode itself: "The VS mode (CR3)".

## Scripts (`script\*.nut`, `script64\*.nut`)

Compiled Squirrel 2.2.4, as CR2's. Every release has the 32-bit `script\` set (194 files); iOS and
Android also carry a 64-bit `script64\` set of the same scripts, which a 32-bit VM can't read -
CR3-U runs `script\` everywhere. iOS and Android's are identical; the Vita's differ in 36 (the
dungeon and town scripts, `chapter_jump`), and the fan translation replaces 20 of those.

Unlike CR2 (a script per event), CR3 keeps an area's events in one script: `t01.nut` defines 1,946
event functions, named for their message files (`s212_d08_01501`, `q066_t01_00201`,
`c111_s102_t01_00510`), with the shared helpers (`Msg`, `Cutin_Start`, `FadeIn`, `PlayBGM`, ...)
before them. Also `battle_NNNN` (per battle), `vs`, `chapter_jump` and debug `test_*` scripts.

The natives: 600 functions in 32 tables, from the Android library's `Cr3Bind*` functions (arm64:
`Sqrat::Object::BindFunc(table, "Name", &fn, 8, closure, false)`; `tools/sq_bindings.py --base
0x100000`, `tools/gen_native_api.py` -> `engine/src/script/native_api.inc`). Beside CR2's tables
(Cr3System 127, EvtScene 50, Cr3GimmickData 59, EvtWindow 26, ...) CR3 has `InterfaceWindow` (106),
the battle classes (`Battle`, `BattleUnit`, `BattleStatus`, ...) and `LunchEvent`.
`cr3tool events <release> [script | all] [seconds]` plays every event from its start through the
event runtime: all 4,127 end within 600 s of game time on iOS, the Vita, and the Vita with the fan
translation (Android's scripts are iOS's). `vs.nut` repeats 731 of the areas' events without the
helpers they call (`NPCTalkReset`, `quest_complete`): the game loads it only to run `VStuto_Clear`
(`DBSystem::SM_SkipVSTuto`) and runs every event from its own area's script (`EvtSystem::LoadScript`
with the area's name, even the debug event list), so those copies are not counted.

CR3 natives the runtime answers so far (`engine/src/event/runtime.cpp`, `script/gamestate.cpp`):
`EvtFace.CheckInScreen` (a cut-in on screen: `!InterfaceMain::CheckCutInNoScreen`),
`Cr3System.WaitSync` / `GetSyncResult` (`DBSystem::IsIdle` and its last request's result: the port
has no server - idle, 200), `Cr3FieldMapCamera.SetPos` / `CalcParameter` / `GetPos_X` / `GetPos_Y`
(the field camera as an event moves it), the gift synthesis effect (over when its figure
`ue003gift01`'s animation ends), the staff roll's "to be continued" (true with no staff roll menu,
as `InterfaceMain` answers - its scrolling is the UI's to come), the two- and three-way choice
menus (`GetTapSelect...ChoiceMenu` -1 until tapped) and the text entry (`ShowInputDialog`,
`CheckInputDialog`, `GetInputDialogText`, `Set...NameFromInputDialogText`). Headless runs answer
questions as a player confirming would (`askYesNo` with `autoPage`): yes, the first choice - then
the next each time the same menu is asked again (the quizzes) - and the text entry as given.

The choice menus (`Msg_Choice2(file, a, b)` / `Msg_Choice3(file, a, b, c)` in the scripts:
`CreateSelect<Two|Three>ChoiceMenu`, `SetTextDataSelect...ChoiceMenu(file)` - an event message
file -, `SetTextSelect...ChoiceMenu(a, b[, c])` - its messages -, then `GetTapSelect...` each frame
until one is tapped, kept as `GetVar(4)`; `DeleteSelect...`, then `GetAliveSelect...` until it has
gone). `SelectTwoChoicesMenu` / `SelectThreeChoicesMenu`: `comMsgC<n>Position`, `comMsgC<n>Menu` at
its `call_comMsgC<n>Menu` (fitted), all fading in over 0.1333 s. Each option's text is its message
less the speaker's tag (`\d001`, 5 characters); the two-way menu splits it at `\n` into two
lines at the menu's `typeM_L01`/`02` and `03`/`04` (size 32; a line alone 0.24 towards the middle -
`SetTextHeadPosition`), the three-way puts one at each of `typeM_L01`..`03` (size 28); both from
the joint plus (size / 2) / 200 right and down. The `comMsgC<n>Panel`s at `call_comMsgC<n>Panel`
are hidden - their tap areas only (the menu's `tapAreaS0k`/`E0k` are the same rows) -, and a tapped
option's `comBtnEffe` (at its panel's `call_comBtnEffe`) plays to its end before the menu goes
(`SetParamNumber 2`, `Update`). No dimming. `--input` `choice:<n>` answers one (from 1); keys 1-3.

Message parameters (`EvtWindow.PutParameterI(window, key, n)` / `PutParameterS(window, key, text)`
- `EvtWindowMessage::PutParameter`, a number as `%d`): the window's next message has each key
(`{next}`, `{count_A}` ...) replaced, after the names (`FilterMessage`), and then they're gone.
`CR3_STUBS` also logs a `{key}` left in a message.

The cleared quest's detail (the scripts' `ClearQuestMenu(id)`: `CreateClearQuestDetailMenu(id)` -
`InterfaceMain::SetClearQuestDetailMenu`, `QuestDitailMenu` as interface 0x7e -, then
`CheckAliveQuestDetailMenu` until it closes): the quest's detail as the Space Port shows it, its
clear mark on (`SetParamNumber 8`); its OK closes it (`--input` `questok`, Return). The fast-forward
window (`CreateFastForwardWindow` / `SetVisibleFastForwardWindow` / `EndDeleteFastForwardWindow`,
interface 0xd0: a `FastForwardButton`, whose hold `Cr3EvtSkipButtonCheckTouch` counts with the
skip button's) is the vista's skip button here; `EvtWindow.SetVistaSkipButtonEnable(on)` the
vista window's own speedUp, as `SetSkipButtonEnable(1, on)`. `Cr3System.CheckPoint`
(`utils::CheckPoint`): after the event the field syncs (`Fld2Main` state 0xd) - a save here.
`Cr3FieldMapCharacter.PauseMove` holds the touches' walking for the event (`Fld2TaskTouch::
SetIsEventPause`; the field lets it go when the event ends) - the port takes none while a script
runs anyway. `Cr3System.GetPlatform` (`platform::GetPlatform`): 1 on iOS, 2 on Android (quest 273's
notice: `AnnounceField` 34 or 113). `CheckWeaponFull` / `ArmorFull` / `AccessoryFull`
(`CrxGameData::IsWeaponFull` ...): more than 94 kinds held besides those the seven wear (quest 56
is cancelled then). `StartQuake` / `StopQuake` shake a vista as they do the field. `Cr3TabMenu.AddTabMenu` /
`DelTabMenu` (`Fld2TabMenu::AddTabButton`: bit 0 the encounters' switch, bit 1 Battle - kept in
`cr3_field_data` +0x34 and CR3-U's `tabs` line; the scripts mirror them in flags 4107 / 4106, a
dungeon's `<dNN>_gim` re-adding them - `MenuTabAddALL` -, a town's dropping them - `MenuTabDelALL`).
`Fld2TabMenu::Open` shows the two only in a dungeon and not riding (flag 4105); an older CR3-U save
takes them from the flags.

Treasure and gold boxes (Fld2TBoxList, `Fld2Box`): drawn as the field is set up in a dungeon
(`Fld2TBoxList::Drawing(dungeon, level - 1)`; the dungeon's number is its `dNN` + 4, d02 6).
`data\tbox_table.mbe` TBoxTable (0x4c rows: id, flag - -1 none -, dungeon, level number -
`MbDungeonLevelNo`, the level's index x 10 + 1 -, fourteen kinds, 30) gives the kinds; the
dungeon's `ragdoll_tbox` rows of `field_dNN.mbe`'s Field table (all its areas, by area) are
shuffled (a hundred swaps) and the first fourteen get one each from `data\tbox_item_table.mbe`
TBoxItemTable (0x1c rows: id, kind, -, category, id, weight, unique - not twice in a draw), by
weight: an item by category (0 items, 1 .. 6 weapon .. gift, 10 gold) or 8 a box of monsters (the
id a coupling: `TBoxBattleIn`). Gold boxes: one more for each `GBOX_PROBS` constant met (rand x
100 at or under it), the `ragdoll_gbox` rows in order. A box not drawn is not there. Tapped, a box
is the one being opened (`SetOpenBox`: `Cr3GimmickData.GetOpenBoxName`, `GetItemType`,
`GetItemID`) and its event runs - `OpenTBox` (the item: `GetItemWithCategory`, then
`EvtWindow.SetItemMessageWithCategory` - AnnounceField 0x11 `{item.name}`, 0x13 with
`{item.count}`, 0x12 `{gold}`; the name item_name.mbe's) or `OpenGBox` (a gold key, `GOLDKEY_
MASTER_ID`: `OpenGBoxRequest` - `DBSystem::OpenGBox(dungeon - 6, d16 - 7)`, `DBEmu::OpenItemSheet`
with the key - then `OpenGBox(true)`: the dungeon's collection shown with the prize marked,
`Fld2Main::SM_OpenGBox`; no key: AnnounceField 47 and the key shop, `CreateFieldKeyBuyMenu` -
`FieldBuyMenu`, interface 0xcd: AnnounceMenuName 0x23b asked (`{itemname}`, `{coin}` the coins
held), yes - how many on `CampItemNumberSelect`'s reels with the price in coins and the keys held,
`CreateShopBuySelectYN`'s 0x248, OK within the coins and the 99 held - then `BuyGoods` from shop
`com_1`; `GetAliveFieldKeyBuyMenu` until it's done; `--input key:yes` / `key:no` / `key:<n>`). iOS's `utils::FilterMessage` fills `{goldkey}` with the keys held. The draw is not
saved (the field draws again as it's set up). `GetCollectCount` / `GetCollectMaxCount(sheet)`: its
entries won / with a prize. Window 7 in CR3 is `GetItemMenu` (`EvtItemWindow` -
`SetGetItemWindowParameter`, interface 5): `feGetPosition`, `feGetMenu` at `call_feGetMenu` on
`feGetMenu_in` (0 .. 0.2 s), `feGetPanel` with `feGetName_fr00`, the item's icon
(`comListIcon_fr00`; gold 0xc2) and `feGetDeco`, the text at the panel's `tyepM_L00` (so spelled),
size 32, dark (0.17, 0.18, 0.18). `--input check` taps the check object the player is by.

The alteration shop (t01's `cobj_03` after quest 73: `ReserveReModelingMenu(cutin, talk)` -
`CreateReModelingMenu`, `CheckEndReModelingMenu`, `CheckSelectTalkReModelingMenu`,
`EndTalkNextReModelingMenu`, the town shop's way; `RemodelingMain`): the header's 0x1d, Talk (0x11)
and Alter (0x29) - AnnounceMenuName 0x163 -, then Weapons / Armor / Accessories (0x16 .. 0x18,
0x164); the slot's equipment held or worn that the footer's character can wear
(`CreateReModelingListItem`) beside its status (`CampEquipStatusMenu`); one chosen, the items held
whose attachment fits the slot (`CreateReModelingAttachmentListItem`: `data\attachment_para.mbe`
Attachment, 0x1c rows - the item's id, group, the equipment it fits as bits 1 weapon 2 armour 4
accessory, category, amount, levels, gold), the status showing it attached
(`SetCampEquipItemAttachment`). Chosen: `GetAttachItemPattern` - 0 the equipment has none (0x314
`{attachname}` `{itemname}`), 1 another (0x315), 2 the same, levels under 50 (0x169), 3 the same at
50 (0x16a told) -; yes, `SetAttachment` - `DBSystem::EnforceItem(equipment, item, the item's
levels + the same one's had, at most 50, its gold)` - and com_024, then "Equip it?" (0x20e) where
the character doesn't wear it. An attachment's effect (`MbItemInfo::GetConstant(category)` added
by `CrxWeapon` / `CrxArmor` / `CrxAccessory`): category 0 weight, 1 break power, 2 .. 7 a weapon's
element e lowered (e + 1: `BtlElement`), 8 .. 13 an armour's resisted (e + 7), 14 .. 19 an
accessory's HP, MP, attack, guard, speed, luck. Its levels never fall in the shipped game
(`CrxCharacter::DecreaseAttachmentDurability` is empty in all three). The port keeps attachments
by equipment kind, not by piece. `--input shop:alter`.

Quests 191-197, 399 and 400 are unused: number 0, level -1, flag 6999 needed (never set) - and
191-197's `quest_check` branches call `q191_t01_00101`, which no script has.

## Sound

Files `sound\<name>.<ext>` in the sound archives (iOS `CRDBbgm_mNN` / `CRDBse_*` / `CRDBvo_*`,
Android's asset packs, the Vita's `bgm/`, `se/`, `voice/*/`). `audio/cr3sound.hpp`.

| | iOS | Android | Vita |
|---|---|---|---|
| music (54, m01..m54) | `.snd`: AAC in MP4, 44.1 kHz stereo | `.snd`: Ogg Vorbis, 44.1 kHz | `.snd1` (an SXD header, its wave streamed) over `.snd2` (`SXDS`, ATRAC9 48 kHz) |
| voices | `.snd` AAC in MP4 (3,550: s000..s180 only) | `.snd` Ogg Vorbis (5,877) | `.snd1` / `.snd2`, ATRAC9 48 kHz mono (5,877) |
| effects (1,033) | `.sndl` s16 mono 22,050 Hz; `.sndm` s16 stereo 22,050 Hz; `.snds` s16 stereo 44,100 Hz | the same | `.snd3`: one SXD each (HE-VAG), its own rate, channels and loop |

- `data\bgm.csv` (name, volume, pitch1, pitch2): "pitch1" / "pitch2" are each track's loop start and
  end in 48 kHz frames - the Vita's own WAVE entries hold the same numbers; the iOS and Android
  streams are the same length at 44.1 kHz, so the points scale by 44.1 / 48 (the loop's end lines up
  with its start at offset 0, +-1 frame, on 53 of 54 tracks in every release; m53 loops whole).
  `data\se.csv` gives the effects' volumes, `data\voice.csv` only a master volume. The first row of
  each, `master`, is the kind's master volume.
- MP4: the first track's `stsd` (`mp4a` + `esds`: the AudioSpecificConfig), `stsz` / `stsc` /
  `stco`; the encoder's priming (2,112) and the valid frames are in iTunes' `iTunSMPB` tag (the edit
  list says nothing).
- SXD (CR2's, docs below): CR3's files end with an `SXDS` block holding the streams - not a chunk;
  the chunk walk stops there. A streamed wave's offset counts from that block's start: a `.snd2` is one
  alone, a `.snd3` (its waves flagged streamed too) has it after its own chunks.
- 6 Vita voices (`j004_147`, `s203_t01_00201001`, `..._003`, `s250_t01_00201001`,
  `s250_t01_00301002`, `s271_t01_00101009`) have no ATRAC9 config in their WAVE entry (1 or 3);
  their streams are the same mono 48 kHz ~72 kbit/s as the other 5,871 (config `fe 70 05 f0`), and
  decode with it to the Android voices' lengths.
- What plays them (utils::Sound*, the scripts' `Cr3Sound`): effects and voices by name - PlaySE,
  PlaySE_Repeat (looping), PlaySE_Fade(name, frames, loop) (up from silence), StopSE(name, frames),
  StopSEAll, PlayVoice, StopVoiceAll, IsPlaying(name); the music by number, `m%02d` - PlayBGM(n,
  frames) looping, PlayOnceBGM once, StopBGM(frames), GetPlayBgmNo. Fades in the game's frames, 30
  a second. GetState(0) is 2 while the music plays, else 1 (GetState(2): a voice) - the scripts'
  PlayBGM wrapper plays on 1 and releases first on 2. The engine's own numbered effects
  (CrxSound::PlaySE(int)) index `crx_se_name_table`: the 1,033 effect names, sorted - the same
  order as the files'.
- CR3 message files can end in a table of 32-byte voice names, followed by `voi2` and a u32
  entry count (EvtTextData::Init). EvtWindow::ShowMessage uses the current message's name for
  automatic voice and respects the window's skip state and SetAutoVoiceEnable. A cue can name
  a clip absent from that release.
- A battle (BtlSystem::Init) plays its boot param's music; the victory (phaseVictoryIn) the music
  after (32 unless BattleIn2 said), faded out over a second at the result (phaseResult). The
  field's music is the area script's (`PlayDungeonBGM` from `evt000`, run again on the way back).

### The fighters' voices in battle

`data\char_voice.mbe` (`CharVoice`, 460 rows) and `data\mon_voice.mbe` (`MonsterVoice`, 765 rows, 29 monsters): the
clips a fighter can say, by category. `battle/cr3voice.hpp` (Android's BtlVoiceManager / BtlVoiceUtility).

| 64-bit offset | |
|---|---|
| +0x00 | the character's or monster's id |
| +0x04 | the category |
| +0x08 | the clips' count |
| +0x10 | an int a clip: -1, or the story flag it needs |
| +0x18 | the clips' names, one a line |

A character's row has two more such blocks, +0x20 and +0x38: its lines turned to fruit (status kind 63) and to a pig (64).

| Category | |
|---|---|
| 1, 2, 3 | hurt; hurt with a quarter of the HP or less left; killed |
| 4, 6, 7 | dodged; blocked; blocked by a skill |
| 5 | its own attack reflected |
| 8, 9, 10 | healed; healed to the full; revived |
| 11, 12, 13, 15 | attacks: a hit, a critical, a finishing blow, the battle's last blow |
| 14 | its attack missed or was blocked |
| 0x10 .. 0x15 | called into a cooperation by character 1 .. 6; 0x16 the leader's answer |
| 0x17 | a combo |
| 0x18 .. 0x38 | the commands' own (`CommandDirection` +0x6c; +0x70 what the target says instead: -1 nothing) |
| 0x39 | a gene switch |
| 0x3a, 0x3b | the battle's own command line and victory line: `j001_{command}`, `j001_{victory}`, the number the `Coupling` row's +0x4c / +0x50 (-1: none), three digits. Not every character has a clip of every number |

- One clip of the category at random, never the last one again where there are others. A unit says nothing while any clip of
  its own still plays, but 3, 0x18 .. 0x1c, 0x33, 0x36 .. 0x38 and 0x3b cut it off; 0x31, 0x32 and 0x34 are not said again
  while the last one said of them, by anyone, is remembered.
- A command of 0x1d .. 0x2b says the battle's own line (0x3a) instead, once.
- 0x18 .. 0x1c and 0x39 are said by one unit a direction.
- After the last blow the victory waits for the voices, 10 s at most; the result waits for the victory line.
- None of this in the arena: there the commentators speak (`data\commentator.mbe`).
- CR3-U doesn't draw a cooperation's own effects, which time the partners' calls: it puts them half a second apart.

---

# Chaos Rings II formats (CR2-U's notes, kept as the base CR3 builds on)

Notes on the game's data as read so far. "iPad" is 2.1.0 (`ChaosRings2enHD.app`), "Android"
2.1.2 (`com.square_enix.chaosrings2gp`), "Vita" PCSG00498.

## The releases

| | iPad 2.1.0 | Android 2.1.2 | Vita |
|---|---|---|---|
| data | `CRDB.ios.mvgl` (371,582,259 B) | `main.212.com.square_enix.chaosrings2gp.obb` (391,618,202 B used of 1,011,429,376) | `CR2/resources/CRDB.psp2.mvgl` (567,313,685 B) |
| files | 12,001 | 11,711 | 12,233 |
| sound | `Sound.ios/sound/`: `bgm01..` `.caf`, `sndeff.bin`, `voice.bin` | (in the OBB / APK: not yet looked at) | `Sound.psp2/sound/`: `sndeff.sxd`, `voice.sxd2` |
| code | `ChaosRings2enHD`: fat armv7 / armv7s Mach-O, decrypted (cryptid 0), 463 symbols (Squirrel's) | `lib/{armeabi-v7a,x86}/libChaosRings2.so`: ~18,400 exported names | `eboot.bin`: fake-signed SELF |
| text | `*.lproj/Localizable.strings` (8 languages: system dialogs) | | |

The OBB is itself an MDB1 archive; its tail beyond the archive's own size is not read.

## MDB1 (`.mvgl`)

Media.Vision's archive (MVGL's `Utilities::Database`). Little-endian.

| Offset | Size | |
|---|---|---|
| 0x00 | 4 | `MDB1` |
| 0x04 | 2 | tree entries (T) |
| 0x06 | 2 | names (= T) |
| 0x08 | 4 | data entries (D = T - 1) |
| 0x0c | 4 | data start |
| 0x10 | 4 | the archive's total size |
| 0x14 | 8 T | tree: i16 compare bit, u16 data id, u16 left, u16 right - a Patricia trie over the names for lookup; entry 0 is the root (data id 0xffff) |
| | 64 T | names: a 4-byte extension (NUL or space padded: `img `, `nut `) then a 60-byte name; tree entry i's name is name i |
| | 12 D | data: u32 offset from the data start, u32 size, u32 stored size |

Names use `\` for folders: `images\`, `message\`, `shaders\`, `script\`, `data\`; most files
are at the root.

A file whose stored size is below its size is **doboz**-compressed (Attila Afra's LZ77 variant):

- a header byte: bits 3..5 = the size fields' width - 1 (so 1, 2 or 4 bytes), bit 7 = stored as is;
  then the size and the compressed size, each that wide;
- then 32-bit control words, read low bit first, 31 flags each (the top set bit marks the end):
  a flag of 0 is one literal byte, 1 a match;
- a match is 1..4 bytes picked by the low 3 bits of the next 32-bit word:

| low bits | bytes | offset | length |
|---|---|---|---|
| x00 | 1 | (w & 0xff) >> 2 | 3 |
| x01 | 2 | (w & 0xffff) >> 2 | 3 |
| x10 | 2 | (w & 0xffff) >> 6 | 3 + ((w >> 2) & 15) |
| 011 | 3 | (w & 0xffffff) >> 8 | 3 + ((w >> 3) & 31) |
| 111 | 4 | w >> 11 | 3 + ((w >> 3) & 255) |

The offset counts back from the end of the output so far (no -1). Every file of the three
archives decodes to its size (`tools/mvgl.py check`).

## File types

Counts are the iPad's (Android / Vita alike unless noted).

| Type | Files | What it is |
|---|---|---|
| `anim` | 3514 | an Edge Animation animation; magic `EA04` (`40AE` as bytes) |
| `img` | 1873 (Android 1605, Vita 1950) | a texture: the iPad a legacy PVR file, Android PVR v3, the Vita GXT (below) |
| `geom` | 1724 | a figure's meshes and materials (below) |
| `skel` | 1724 | an Edge Animation skeleton; magic `ES02` (below) |
| `name` | 1259 | a figure's names: u32 joints, u32 materials, then an offset per name (not terminated: each runs to the next) - the joints' and materials' names, whose hashes the figure uses |
| `dat` | 880 | tables: `message\*.dat` (874) the text (below), `data\*.dat` (6) |
| `shad` | 466 | a GLSL ES shader's source (`shaders\<4 hex words>_fp` / `_vp`) |
| `phys` | 419 | a Bullet scene: the fields' walls and floors, their triggers (below); magic `SYHP` ("PHYS" as a u32) |
| `nut` | 139 | a compiled Squirrel script: `0xfafa`, `SQIR`, char / int / float sizes, then `PART`-separated parts; the source name (`D12_01_0206_evt.i`) and `main` |
| `emta` | 3 (Android 2) | `eff267`, `eff280`, the two figures with a particle system (below): u32 1, f32 2, then a short list of values. Nothing in the game reads them (no `emta` in the library, as text or as a word) |

## Textures (`img`)

`engine/src/assets/image.cpp` decodes all of them (`cr2tool images`: 1873 / 1605 / 1950, none
failing); the same texture decoded from the three releases differs by 0 to 5 levels in 255 on
average (each release's own lossy compression), orientation and alpha alike.

| Release | Container | Formats (count) |
|---|---|---|
| iPad | legacy PVR: 52-byte header (u32 0x34, height, width, mips, flags, data size, bpp, masks, `PVR!`, surfaces); flags' low byte the OGL pixel type, 0x10000 = rows bottom-up | PVRTC 4bpp 0x19 (1629), RGBA4444 0x10 (64), RGBA8888 0x12 (54), RGBA5551 0x11 (50), AI88 0x17 (34), A8 0x1b (33), I8 0x16 (5), RGB888 0x15 (3), RGB565 0x13 (1) |
| Android | PVR v3 (`PVR\x03`, u64 pixel format: 4 channel names + 4 bit counts, or an enum when the high half is 0; metadata key 3 = orientation) | ETC1 = enum 6 (836), rgba 5.5.5.1 (518), 4.4.4.4 (153), la 8.8 (33), 8.8.8.8 (22); legacy PVR A8 / I8 / AI88 / RGB888 (43) |
| Vita | Sony GXT (as CR1 / Omega's Vita releases: data offset 0x20, type 0x30, format 0x34, size 0x38), swizzled (Morton order, y bit lowest, square tiles of the smaller side; per 4x4 block for the BC formats) | UBC2 / DXT3 0x86000000 (1858), U8U8 GRRR 0x07002000 = luminance + alpha (44), U8 R000 0x00006000 = alpha (38), UBC1 / DXT1 0x85000000 (5), U8U8U8U8 ARGB 0x0c001000 (2); legacy PVR (3) |

PVR v3's channels of 8 bits each are stored byte by byte in order; its packed ones (4444, 5551)
from the top bit down.

Alpha-only textures (legacy PVR A8 0x1b, PVR v3 `a 8`, GXT U8 R000) decode black with their alpha:
PvrLoad2 uploads A8 as GL_ALPHA, which samples (0, 0, 0, a). The camp top's panel masks
(`cam_parts_02`, additive with an alpha test) so draw nothing and only write depth - each panel
drawn right to left clips the art of the one before it.

Row order: every Android PVR and all but 2 of the iPad's are stored bottom row first (the GL
releases upload the rows as stored, so texture v = 0 is the picture's bottom); every GXT top row
first. The meshes' texture coordinates are the same in all three releases, so the decoder turns
the GXTs bottom-up: the same coordinates then reach the same texels everywhere.

How a texture is sampled is the material's (its texture entry's flags, below), not the file's.

## Meshes (`geom`)

`tools/geom.py` (`info`, `check`, `render`) and `engine/src/assets/geom.cpp` (`cr2tool models`):
every file parses in all three releases, all indices within their meshes' vertices; the textures
the materials name are all in the archive but 10 references on the iPad (3 names). From `MVGL::Draw::Figure::Build`, `BuildMesh` and `DrawMesh`.

The iPad's files are version 0x3c, Android's and the Vita's 0x50: the newer header is 0x10 bytes
longer, so every offset moves by 0x10; the records are alike. The Vita's keep Android's layout
but in GXM terms: index type 0 (U16) and primitive 0 (the indices are still the same strips),
attribute types SceGxmAttributeFormat (0 U8, 1 S8, 2 U16, 3 S16, 4..7 their normalised forms, 8
F16, 9 F32): positions F32, normals / tangents / binormals / texcoords / weights F16 (texcoords
final, not 1024ths), colours and joints U8. Some say a vertex stride 2 bytes over what their
attributes use and pack their vertices at the used size - the 427 proxy meshes (`p` files: 24 for
22) and one more - while 347 others are padded to the stride they say; only the positions tell
(read at the wrong stride they leave the mesh's bounding sphere). Decoded (`cr2tool
compare-models`), the iPad's and Android's agree exactly in the 1716 files where both have the
same meshes, Android's and the Vita's to 0.0005 in normals; Android's texcoords wrap at the 16-bit
range (±32) where the Vita's don't (a whole number of repeats: the same sampling).

| Header | |
|---|---|
| +0x00 u32 | version (0x3c / 0x50) |
| +0x04 u16 | meshes |
| +0x06 u16 | materials |
| +0x08 u16 | lights (below) |
| +0x0a u16 | cameras (below) |
| +0x10 u16 | relocations (the list at +0x48: offsets of pointers to make absolute) |
| +0x18 | the bounds |
| +0x30 u32 | the meshes (0x54 bytes each) |
| +0x34 u32 | the materials |
| +0x38 u32 | the lights (0x34 bytes each) |
| +0x3c u32 | the cameras (0x24 bytes each; 0x30 in CR3's 64-bit geoms - the same fields, padded) |
| +0x40 u32 | the inverse bind matrices, one per skeleton joint: 3x4 row-major (0x30 bytes) on Android / the Vita, 4x4 column-major (0x40) on the iPad |

| Mesh | |
|---|---|
| +0x02 u16 | attributes |
| +0x04 u16 | vertex stride |
| +0x06 u16 | index type: 0x1403 (u16) in all |
| +0x0a u16 | primitive: 5 (triangle strip) in all; degenerate triangles join the strips |
| +0x10 u32 | material |
| +0x14 u32 | vertices |
| +0x18 u32 | indices (all of them drawn; some skinned meshes have more vertices than indices) |
| +0x24, +0x28 | vertex data, index data |
| +0x00 u16 | the matrix palette's size |
| +0x2c | the palette: that many u32 joint indices (a rigid mesh: one) |
| +0x34 | attribute descriptors, 8 bytes each: u8 semantic, u8 normalised, u16 components, u16 GL type, u16 offset |
| +0x38 | bounds: centre (3 floats), half extents (3; not exact), radius (+0x50) |

Semantics (the shaders' attributes): 1 Position (3 floats), 2 Normal, 3 Tangent, 4 Binormal (3
normalised shorts each), 5 / 6 Texcoord0 / 1 (2 shorts, divided by 1024 in the vertex shader),
9 Color (4 normalised bytes), 10 / 11 blend indices / weights (bytes). Skinning: a palette of 56
joints (`MatrixPalette[56*3]`). The weights, normalised bytes, fall short of 1 (two 127s: 254 /
255), and a vertex short of its joints is pulled towards the world's origin by that much: unseen
near it, plain far off (an event's j001 37 units out: his hair drawn out behind him, his collar and
eyes askew) - CR3-U makes each vertex's sum 1 (GeomMesh::resolveJoints). The releases store a vertex's joint differently, and the vertex
shader says how it reads it:

- Android: blend indices as MatrixPalette's rows (slot x 3; `idx = Indices`), on every skinned mesh.
- The iPad: blend indices as palette slots (`idx = Indices * 3.0`); a mesh on one joint a vertex
  has no blend indices but a four-component Position whose w is the slot (`idx = Position.w * 3.0`;
  3 shaders take `Position.w` as the row). Meshes on the built-in figure shader (key 0) store slots.
- The Vita: as the iPad's meshes, but the stored values are rows (slot x 3) - its programs are
  compiled.

Read so, the three releases' 714 skinned meshes all index inside their palettes (107 on the
iPad and the Vita through the position's w: the interface's masks, as the HP / MP bars' that
uncover the gauge, and figures' rigid parts).

A material: u32 hash, +0x04..+0x13 its **shader key** (4 u32: below), +0x14 u8 parameters, +0x15
u8 render states, then 0x14-byte entries: u8 parameter, u8 kind (0 texture, 1..4 that many
floats, 100 a render state), u16, then the texture's name (12 characters: `images\<name>.img`)
and at +0x10 its sampler flags, or the values. The parameter ids index MVGL's shader parameter
table (48-byte entries of a name and its size, in the library): 0x32 ColorSampler, 0x33
DiffuseColor, 0x35 NormalSampler, 0x36 Bumpiness, 0x38 SpecularStrength, 0x39 SpecularPower,
0x3e SurfaceColor, 0x3f FuzzySpecColor, 0x40 SubColor, 0x41 RollOff, 0x42 VelvetStrength, 0x43
LightSampler, 0x44 OverlayColorSampler, 0x47 OverlayStrength, 0x48 CLUTSampler, 0x54 Time, 0x55
ScrollSpeedSet1, 0x58 ScrollSpeedSet2, 0x5e OffsetSet1, 0x61 OffsetSet2, 0x64
DistortionStrength (and, set by the engine, 0x09 / 0x0b DirLamp01Color / Dir, 0x2e AmbientColor,
0x2f SkyDir, 0x31 GroundColor, 0x53 CameraPosition, 0x65 FogParams, 0x69 FogColor, 0x6a
AlphaRef). The UI is figures too: the title screen is `title.geom` (7 textured quads, its own
skeleton) played with `title_in` / `title_wait` / `title_loop` / `title_out`; its colour comes
from LightSampler (an A8 mask beside an opaque colour texture: `hud_logoTtlC` + `hud_logoTtlA`)
and its DiffuseColor from the animations (user channels, below).

A texture entry's sampler flags (`Texture::Build` copies them to the texture; `FinishInitialize`
sets them): bits 0-2 wrap S, 3-5 wrap T (the table at 0x53b6a4 in the Android library: 2
GL_MIRRORED_REPEAT, 3 GL_CLAMP_TO_EDGE, else GL_REPEAT), 6-8 the min filter's function
(`AdjustTextureFilter`: 1, 3, 4 nearest, else linear; with mips, the mipmapped forms), 9-11 the
mag filter (the table at 0x53b688: 1 nearest, else linear). All three releases agree: 1579
repeat / repeat, 1359 mirrored / repeat (the characters: their meshes mirror the left half's
texture coordinates past u = 0), 123 mirrored both, 117 + 97 clamped both, 26 mixed.

A render state's entry holds 4 u32 GL values; the ids are `RenderContext`'s table (its names, in
order from 0x78): `alpha_func` (func, ref as a float - GREATER), `alpha_test_enable`,
`blend_func` (src, dst), `blend_equation`, `blend_enable`, `cull_face`, `cull_face_enable`,
`depth_func`, `depth_mask`, `depth_test_enable`, `polygon_offset`, `polygon_offset_fill_enable`,
`color_mask`, `stencil_func`, `stencil_mask`, `stencil_op`, `stencil_test_enable` (0x88). Those
a material leaves out keep the defaults: no alpha test, no blending, back faces culled, depth test
and writes on. The textures' alpha is not transparency unless the material tests or blends (the
characters' carries other data).

### Lights

A figure can carry lights (`Figure::SetupLights`, `RenderContaindLights`), records of 0x34 bytes
(0x40 in the 64-bit builds: the same fields, padded - read at 0x34, a figure's later lights, the
maps' and events' fog, come out as garbage): +0 u32 the joint whose name hash it is (that joint
places it), +4 u16 type (0 point, 2 ambient, 3 directional, 4 fog), +6 u16 which of its kind
(DirLamp01..03, PointLamp01..07), then floats from +8:

| Type | +0x08 | +0x0c | +0x10.. | +0x1c | +0x20.. |
|---|---|---|---|---|---|
| directional | intensity | | colour (4) | | |
| point | intensity | range (unused) | colour | | |
| ambient | intensity | | sky colour (3) | | ground colour (3; 0 in every map) |
| fog | far | near | colour (3) | alpha | |

The engine's uniforms: DirLamp01Dir = the joint's +Z axis, normalised (the direction towards the
light), DirLamp01Color = intensity x colour; AmbientColor / GroundColor = intensity x the colours,
SkyDir = the joint's position, normalised ((0, 1, 0) at the origin); FogParams = (far / (far -
near), -1 / (far - near), alpha), FogColor. Without a light figure, RenderContext's defaults: the
light (0.531, -0.758, 0.379) at 0.5 grey, ambient 0.5, ground 0.3, sky (0, -1, 0), fog (1.5,
-0.005, 1) white. The maps' lights are figures of their own: `<map>c` lights the characters (118
with ambient + directional + fog, ...), `<map>b` battles, `*_evt_light` events; a vista its map
figure's own (VistaMain::LoadMapData builds `<map>` and `<map>s`: e0009f's dark navy fog, far
2500).

### Cameras

`Figure::SetupCameras` / `GetContaindCamera`: +0 u32 the joint whose name hash it is (the camera
looks down that joint's -Z, its +Y up), +4 f32 the vertical field of view in degrees, +0xc near,
+0x10 far, +0x14 an orthographic half height, +0x18 u32 orthographic. The maps' `<map>c` figures
hold their field camera (`CAM_d0101c`: 13.2 degrees, 12 units away), with the lights, a
`defaultPos` joint (where the player starts) and the walls (`MTR_kabe`); `<map>p` the entrances
(`d0101_p1`, `ragdoll_d0103_p1`, ...) and boxes (`evt021_box00`, `c208_box00_scale080`).

Names are hashed with `MVGL::GenerateNameHash`: CRC-32 (reflected, 0xedb88320) from 0xffffffff,
not inverted at the end.

### Particles (never run)

The header's +0xe (u16) counts particle systems and +0x44 is the offset of their data. Only
`eff267` and `eff280` have one, a single system each and no meshes.

A system is 0xbc bytes, then its curves:

- u32 n, then n × (t, r, g, b): the colour.
- u32 n, then n × (t, alpha).
- u32 n, then n × (t, x size).
- u32 n, then n × (t, y size).
- u16 n, u16 stride (20), then n × 8 bytes: its vertex layout (position 3 floats, colour 4
  bytes, texture coordinates).

Each curve is linear between its keys (Particle::GetValue). Fields of the 0xbc bytes, as
`MVGL::Draw::Particle` reads them:

- +0x08: the emission's spread, 0 over a sphere, 1 about one axis, else none.
- +0x0c / +0x10: the distance from the emitter.
- +0x14..+0x1c: the direction.
- +0x24 / +0x28: the speed and its random part.
- +0x2c: the most alive at once.
- +0x34 / +0x38: the life and its random part.
- +0x40 / +0x44 and +0x48 / +0x4c: the size and its range.
- +0x58..+0x60: an acceleration added to the velocity each update.
- +0x68: the damping the velocity is multiplied by.
- +0x78: the sprite's twist (1 none).

The game never runs any of it. Figure::SetupParticles, Figure::RenderParticle and
Particle::Update are in the library, but nothing calls them: no branch, no pointer and no
relocation names them. MVGL's other effect system, Spark, needs a `.sprk` beside the figure, and
there is none. So `eff267` draws nothing. It is commands 252 .. 255's shot, the breaths of the
dragons and Wyverns, between their launch effect `eff266` and the mark `eff268`. `eff280` is only
named in the battle effect table. The port draws neither.

## Fields

`FldMap::ChangeArea` builds a map from a table in the **executable** (225 records of 0x18 bytes,
from `t0101`; the iPad's executable, the Vita's `eboot.bin` and Android's library each have one -
the iPad's and the Vita's set +0x17 on 8 maps where Android's doesn't). That is Chaos Rings II's
FldMap, which `cr3view --field` reads; CR3's releases have no such table - the iPad's and the
iPhone's 1.2.2 executables and Android's `libcrx.so` hold only Fld2TaskMap's 12-byte rows from
`t0101` (the name, then the camera type: "The camera" above) - so on CR3's data `--field` opens
the map as `--area`:

| Record | |
|---|---|
| +0x00 | the name (`t0101`, `d0101`, ...) |
| +0x08 i32 | the painting: 0 = `f1` (drawn at half scale), else `f2`; for the scroll, bit 1 = 2048 units wide (else 1024), bit 0 = 2048 tall, in units of a 960-wide screen |
| +0x0c u8, +0x0d u8 | a midground, a foreground layer |
| +0x10 i32 | 1: the foreground at twice the scroll, 1152 units to the left (one map) |
| +0x14 u8, +0x17 u8 | a 3D figure `<map>f` (and its animator) |
| +0x15 u8 | the painting is the shared `d5051f2_hdbg` (a sky: 0.4 of the scroll, not clamped) |
| +0x16 u8 | no painting (a 3D map: the camera unscaled, unscrolled) |

The painted layers are `images\<map><f1|f2>_hd<bg|mg|fg>.img`: 2048 x 2048 textures (the painting
in their middle, alpha for the foreground's cut-outs), each drawn as a 4096 x 4096-unit quad
(`CustomFigure`: the background at z -5000, the others -0.5, blending src alpha) with an
orthographic camera in MVGL's virtual pixels (`DisplayInfo`: 1920 wide, the height the screen's
aspect gives; `Camera::GetProjectionMatrix` with the half height = half the larger side) and
the painting's scale (+0x260 / +0x264: 1, or 0.5 for `f1`). The 3D figures use the `<map>c`
camera (near x 0.5, at least 0.1; far x 5, at most 5000; the aspect the virtual screen's),
magnified on screen by `2.13 x width / height` x the painting's scale: the painting's height is
the camera's field of view, the two line up by construction.

Draw order (`FldMain`): the background, the midground (half the scroll), the 3D passes (opaque,
alpha-tested, transparent), the foreground. Scrolling (`CalcNewScreenPos`, `SetScrollStop`,
`CalcScrollStop`): the offset = -(the player's NDC in the map camera) x the screen's size x the
scale, clamped to +-(the painting's size x width / 960 - the screen's size), and applied to both
cameras' screen matrices (`GetScreenMatrix`: offset / the screen's size, in NDC) - the player
stays centred until the painting's edge.

Collision (`PhysicsSceneLoader::LoadScene`, `<map>c.phys` the walls and floors, `<map>p.phys`
the exits' trigger volumes): a header (+4 version 1, +8 bodies, +0xc shapes, +0x10 surface names,
then the bodies', the shape pointers' and the names' offsets), bodies of 0x4c bytes (position,
rotation quaternion, friction / restitution, +0x2c the shape, +0x30 contact response - 0 a
trigger, +0x34 the name), shapes (u32 kind: 0 a box - half extents, surface; 1 a sphere - radius,
surface; 2 a triangle mesh - +4 vertices, +8 triangles, +0x24 / +0x28 / +0x2c the indices', the
vertices' and a surface id per triangle's offsets) and 64-byte surface names: the floors name
their footstep sound (`se02`), the walls `MTR_kabe` (0.5 units tall). The player is Bullet
2.81's `btKinematicCharacterController` (`MVGL::Physics::CharacterController`): a sphere of
radius 0.02, step height 0.01, Bullet's defaults otherwise (gravity 29.4, fall speed 55, 45-degree
slopes), the figure drawn 0.02 below its centre. `FldPlayer::Update` turns the stick (the touch's
drag from where it started, over the virtual screen's size, x 0.01: under 0.0002 idle, under
0.0005 walking, else running) into a direction along the ground from the camera and passes
`direction x speed x dt x 60` (walking 0.09, running 0.48) to `setVelocityForTimeInterval` for
0.05 s each of the game's 20 updates a second, and FldMain steps the world once
(`stepSimulation(dt, 1, 1/60)`: one substep of 1/60 s, the rest of the 0.05 s dropped) - so 0.09
and 0.48 units a second, the world's gravity at a third of real time. The engine takes that 1/60 s
of world time as three 1/180 s steps, one each 1/60 s of real time: the same speeds and gravity,
a position for each of 60 frames a second, and the walls met finely (at the game's one step of
0.024 units the sphere can wedge past a wall's plane in a crease: `cr2tool walk` finds 2 runs of
4032 that end beyond a wall, none in three steps).

Exits: `<map>p.phys`'s bodies, each named for the pop point it leads to - the destination map is
the name's first five characters (`FldMap::GetFieldMapNumFromPopPointName`), the arrival a joint of
that map's `<map>p` figure (`FldMain::ChangeAreaExecute`): d0101's `d0103_p1` leads to d0103's
point `d0103_p1`. They are solid (contact response on: the player stops at them) and the contact
(within Bullet's breaking threshold, 0.02 - the controller rests up to a step short of what stops
it) changes the area (`CollisionEventExec`: a sound, a fade). `cr2tool exits`: all 427 exits of
the 217 maps lead to a map that has the point.

Gimmicks (`FldGimmickDataManager::SetData`): `<map>p`'s joints, each placing one by its
position, rotation and scale, and saying by its name what it is - `ragdoll_*` an exit's marker,
`<map>_p<n>` a pop point, `c<nnn>` / `j<nnn>` an NPC (`FldNPC`: the figure `c<nnn>`, idling on
`c<nnn>fn01`), `obj<nnn>` an object (the figure), `eff<nnn>` an effect (the figure),
`tbox` / `fbox` / `obox` a treasure box (`obj011`, `obox` `obj012`), `sprint` (`obj151`), `hjump`,
`mystic`, `iai`, `aim`, `marts` the characters' field abilities, `spot<nn>` / `POP` / `JUMP`
spots, `evt<nnn>` an event box - and with `_scaleNNN` the figure's scale (NNN / 100), `_check`
a thing to tap, `_box` / `_ball` / `_cap` its collision shape: a solid body (NPCs, objects,
boxes) sized by the joint's scale / 100 (a box's half extents; a ball's radius, x; a capsule's
radius, x, and height, y). The scripts name a gimmick by its name's start (5 characters for NPCs and boxes, 7 for objects,
effects and event boxes) and the two digits after `_box` / `_ball` / `_cap`
(`Cr3UtilGetScriptFunctionName`): `c208_box00_scale080` is `c208_00`, `tbox_check_cap07`
`tbox_07`, `evt021_box00` `evt021_00` (its script function `evt021`). Some places hold a character more than once (t0101's `c003_check_cap00`
/ `_cap01` / `_cap09`): alternative spots the story chooses between. Across the maps: 503 pop
points, 427 exit markers, 310 objects, 244 spots, 178 effects, 123 event boxes, 96 sprint spots,
93 NPCs, 130 boxes.

The player (`FldPlayer::CreatePlayer`): `c<id>` with the motions `c<id>` + `fn01` (idle), `ff01`
(walk), `ff02` (run), `fj01..03` (jumps), `fp01..06` (the character's own).

## Shaders (`shad`) and shading

Every material with a non-zero shader key draws with the GLSL ES 1.00 pair
`shaders\<%08x_%08x_%08x_%08x>_vp.shad` / `_fp.shad` (`Figure::SetupMaterials`: the key's words
printed in order; Android 219 keys, the iPad 204 (233 pairs in its archive), the Vita the same
219 as Android, compiled - its files are GXP programs). Key 0 (668 materials) uses MVGL's
built-in `Figure<attributes>` shaders, in the library: texture x vertex colour x DiffuseColor.

The pairs are generated from the key, so they share one vocabulary: about 60 distinct fragment
lines in 103 distinct fragment programs. `engine/src/gfx/shaders/shading.glsl` is all of them as
one, chosen by bits (`shade_flags.h`), the same formulas in the same order:

- colour = ColorSampler (or 1) x DiffuseColor; LightSampler's alpha replaces the texture's
  first; the vertex colour tints rgb or rgba
- lit (130 keys): colour x (light x obscure + ambient) + specular, with light = N.L (clamped) x
  DirLamp01Color, or a CLUT: CLUTSampler at (N.L / 2 + 1/2, N.H) gives the light (rgb) and the
  specular's power (a); ambient flat (AmbientColor) or a hemisphere: mix(GroundColor,
  AmbientColor, (N.SkyDir + 1) / 2); specular = SpecularStrength (or the vertex alpha, or on the
  iPad the normal map's alpha) x Schlick's d / (SpecularPower (1 - d) + d) of d = N.H x the light;
  velvet: light x SurfaceColor + SubColor x VelvetStrength x (smoothstep(-RollOff, 1, N.L) -
  smoothstep(0, 1, N.L)), and with specular a rim (1 - N.V) x FuzzySpecColor x VelvetStrength
- **obscure**: the vertex colour's red, on the light only (and the specular where the key says) -
  the characters' vertex colours are this, ambient occlusion, not a tint
- the normal map bumps N by (rgb - 1/2) x Bumpiness along the tangent and binormal
- fog: mix by clamp(1 - (FogParams.x + depth x FogParams.y)) x FogParams.z; alpha test: the
  texture's alpha < AlphaRef discarded (the material's alpha_func reference)
- texture coordinates + OffsetSet1 + fract(ScrollSpeedSet1 x Time). Time is in seconds. It is not a
  global: Figure::SetupUserChannelAnimations lists the materials' Time parameters ('T', 0x54).
  Figure::Pose then takes the figure's first animator's running total (Animator +0x68: rate x dt
  summed, never wrapped), mod 2048, and Figure::Render writes it into each one. The map's
  `<area>f` has its animation looped (CrxSimpleModel::Build), stepped by the map task's dt.
  In CR3-U: Viewer::shadingTime, one running total for every figure.
  d1001_sky04's (1, 5) scrolls 5 repeats a second.

Billboards (25 keys - nearly every effect, a few objects and figures): the vertices turned by
ViewInverse's 3x3 (the camera's axes), or - word 2's 0x8, 5 keys - by camPos (the view's third
row with y 0, normalised; y x it; their cross: upright, turning about y alone), then scaled by
MatrixPalette[0]'s columns' lengths and moved to its translation - its rotation and the vertices'
joints unused. The second texture coordinate set (18 keys: Texcoord1 / 1024, + OffsetSet2 or +
fract(ScrollSpeedSet2 x Time)) is the distortion's (16) - NormalSampler read there, the colour's
coordinates + (its rgb - 1/2).xy x DistortionStrength, the bump from the same texel - or an
overlay's (2; the third reads it at the first set): the colour's rgb mixed toward
OverlayColorSampler's by OverlayStrength x its alpha, before DiffuseColor. d0252b's overlay names
no texture: its sampler, never set, reads unit 0 - the colour's own, over itself. Point lights (2
keys - the 40 sky dungeons' `<map>f` figures, obj101 / obj102): per vertex the direction to
PointLamp01Pos and max(radius - distance, 0) / radius, then max(0, N.L) x PointLamp01Color x that
on the light (the direction as interpolated); RenderContaindLights puts the point light's joint's
place and, for its radius, the joint's x scale (d0303's 50; +0x0c's range, 0.5, unused), colour
intensity x colour. FldMap::Draw, on the maps whose +0x15 is set (the d5051f2 sky's), moves it by
the leader's DummyEP04 + 0.1 up: a light carried. Android's / the Vita's key bits (word 0 first):
word 0 - 0x1 DirLamp01, 0x4 PointLamp01, 0x20 hemisphere, 0x40 flat ambient, 0x80 CLUT, 0x100
specular, 0xe00 its strength from the vertex alpha, 0x4000 obscure, 0x8000 the vertex colour
tints, 0x10000 ColorSampler, 0x20000 NormalSampler, 0x80000 overlay; word 1 - 0x4000 velvet,
0x10000 the tint includes alpha, 0x01000000 alpha test, 0x02000000 ScrollSpeedSet1,
0x04000000 ScrollSpeedSet2, 0x10000000 OffsetSet1, 0x20000000 distortion; word 2 - 0x1 OffsetSet2, 0x4
billboard, 0x10 fog, 0x700 LightSampler, 0x8000 skinned (0x10000 two weights). Combinations:
obscure on the specular = 0x100 and 0x4000, the rim = 0x100 and word 1's 0x4000. `cr2tool
shaders`: on Android the decoder agrees with every key's GLSL, bit for bit. The iPad's older
generator lays words 1 and 2 out differently (alpha test 0x00800000, fog 0x8, ...), so its
shaders are read from their GLSL; the Vita's keys, Android's, are decoded.

Name prefixes: `d` dungeon maps (832), `eff` effects (281), `t` towns (148), `obj` objects (72),
`m` monsters (64), `cam_z` cameras (63), `c` characters (42), `v` vistas (36), `gmk` gimmicks.

## Skeletons (`skel`) and animations (`anim`)

MVGL animates with Sony's **Edge Animation** (the PS3 SDK's library, ported: `edgeAnimProcessBlendTree`,
`_edgeAnimEvaluate`, `edgeAnimLocalJointsToWorldMatrices3x4`, ... are in the Android library by
name). The skeletons are the same bytes in all three releases.

| Skeleton | |
|---|---|
| +0x00 | `ES02` (`20SE` as bytes), u32 size |
| +0x10 u16 | joints |
| +0x12 u16 | user channels |
| +0x14 u16 | hierarchy groups |
| +0x18 | self-relative offset: the base pose, a JointTransform per joint (0x30 bytes: rotation quaternion x y z w, translation x y z + pad, scale x y z + pad) |
| +0x20 | self-relative offset: joint name hashes (u32 each) |
| +0x24 | self-relative offset: the user channels' names (u32 each): parameter id << 4 \| component (0x330..0x333: DiffuseColor r g b a) |
| +0x28 | self-relative offset: the user channels' targets (u32 each): a material's hash |
| +0x40 | the hierarchy: groups of 4 (joint, parent) u16 pairs, parents first (groups padded with repeats); parent & 0x7fff >= 0x4000: a root (the figure's root transform); bit 0x8000 clear: scale compensation |

World matrices (`edgeAnimLocalJointsToWorldMatrices3x4`): world = parent world * local, except
that with compensation the child's rotation and scale use the parent's columns divided by the
parent's own local scale (its translation the parent's whole matrix). Skinning matrices
(`Figure::Pose`) = world * the geom's inverse bind, 3x4 row-major, the translation in the 4th
column: `MatrixPalette`'s rows. `tools/skel.py check`: in every release, 73.7% of the joints the
meshes skin to have base pose * inverse bind = identity - the base pose is the bind pose but where
a figure's is posed otherwise (effects and map pieces mostly: theirs is animated).

### Animations

Every animation in the game uses Edge's fixed formats (no packing specs at +0x4c; the decoder for
packed ones - per-channel bit specs: sign, exponent and mantissa widths per component - is in the
library but unused). From `_edgeAnimEvaluate` and the frame search it calls:

| Header | |
|---|---|
| +0x00 | `EA04` (`40AE` as bytes) |
| +0x04 f, +0x08 f | duration (s), sample rate (20 Hz) |
| +0x0c u16 | header size |
| +0x0e u16, +0x10 u16, +0x12 u16 | joints, frames, frame sets |
| +0x16..+0x24 u16 | channel counts: constant rotation, translation, scale, user; animated rotation, translation, scale, user |
| +0x34, +0x38 | self-relative: the frame sets' DMA array (u16, u16 size, u32 offset) and info (u16 start frame, u16 count) |
| +0x3c..+0x48 | self-relative: the constant rotation / translation / scale / user data |
| +0x60 | each channel's joint (u16), in the counts' order; the first table padded to 8 entries, the others to 4 |

A rotation is 6 bytes, the smallest three of a unit quaternion: three 15-bit values, (v - 16383.5)
/ 23169.768, the dropped one's index in the low 2 bits (rebuilt as sqrt(1 - the others' squares));
a translation or scale 3 little-endian floats.

A frame set covers its local frames 0 .. count: 8 u16 sizes (initial rotation, translation, scale,
user; key rotation, translation, scale, user - padded to 4), the initial values (local frame 0),
one keyframe bit per animated channel per frame (frames 1 .. count, MSB first; rotation channels,
then translation, scale, user), the keys (each channel's in turn), and - aligned to 16 - the next
set's header and initial values (local frame count + 1), so a set reaches the next one alone.
**Motions are relative to the figure's base pose**: their constant channels hold 0 /
identity where a joint stays put (19,238 constant translations are 0 where the base's isn't, none
equals the base; 1,078 constant rotations are identity, one equals the base's), so a motion
evaluated over an identity pose is composed onto the base as `edgeAnimBlendJointsRelative` does:
rotation base * delta (Hamilton product), translation base + delta, scale base * delta. Each
figure has a `<figure>.anim` with no channels (892 of them: the base layer). That is
Figure::Pose's blend tree: a figure has five animator slots - slot 0 the base layer, 1 + 2 and
3 + 4 cross-faded (op 0, linear) - and slot 0 is joined to the rest under a relative branch (ops
1 - 6: edgeAnimBlendPose's table). The characters', NPCs', objects' and boxes' motions are bound
to slots 1 / 2 (FldNPC, FldObject, FldBox, the motion managers). An animation alone in slot 0 -
a map's figure (FldMap::ChangeArea), the vista's map, camera and light, an event's scene - is the
tree's one leaf, **absolute**: evaluated over the base pose, its channels replacing the base's
values (edgeAnimProcessBlendTree; the cameras' animations start at their base poses).

User channels are floats (constant ones at +0x48, animated ones' initial values after the
scales', their keys after the scale keys aligned to 4) and absolute: MVGL's are material
parameters (the skeleton's user channel tables) - the UI's fades and colours (`title`'s
DiffuseColor is 0.01 placeholders in the file, the animations set it).

Between the keys P and Q around frame i + f: t = (i - P + f) / (Q - P); rotations slerp on the
short arc (lerp from a dot of 0.999), the rest lerp; channels without keys in the set run from
the initial value to the next set's. `tools/anim.py check`: in all three releases every frame set
is as its sizes say, every driven rotation is unit length, and all 10742..12340 boundaries are
continuous to 1e-8 (the Vita splits its animations into more frame sets).

## Replacement models (glTF)

The model bridge (`assets/gltf_figure.cpp`, CR2-U's). `cr3view --export-models [dir]` writes each
figure as glTF 2.0 (`.glb`, to `models/export/`; `--no-animations` without the animations): the
joints (`node_<i>_<name>` from `<figure>.name`) as TRS - their glTF locals the skeleton's worlds
undone by the parent's, so the scale compensation folds in (a sheared joint keeps only its TRS); the
meshes in their bind space as stored, skinned with the file's inverse binds, the palette's rows
turned back into joints (rigid meshes: palette[0], weight 1); normals, tangents, both UV sets and
the colours; materials `cr_mat_<i>_<name>` with the colour picture and the normal map
(`tex_<image>`), the blend (0xa4) / alpha test (0xa1, 0xa0) / culling (0xa6) states as glTF's; the
figure's animations sampled at their own rate.

`models/hd/<figure>.glb` / `.gltf` (`CR3_HD_MODELS` elsewhere) replaces the figure's meshes in
`loadFigure`, as in CR2-U: joints by name, each vertex taken into the figure's bind space by its
joints' (world x inverse bind)^-1 x the file's (none when the file's is the figure's or its
export's), rigid meshes on their node's joint; missing normals and tangents worked out; meshes of
more than 85 joints split, the triangles as a list (`GeomMesh::list`, 16-bit `strip` indices - up to
65535 vertices a mesh), `rows` keeping resolveJoints off. A material named `cr_mat_<i>` is material
i; one with a picture not named after the figure's own gets a copy of it with that picture, served
by `decode` under `gltf\<figure>\<n>`. `cr3tool gltfcheck <release> <figure|all> [file.glb]`: all
2599 figures (356 with meshes) land exactly on the originals in the base pose and their first four
animations.

## Add-ons (CR3-U)

Outfits and weapons of the player's own (`assets/addons.cpp`): `models/addons/*.ini` (`CR3_ADDONS`
elsewhere), each naming a glTF model, become the game's own items before anything reads the tables
- Database::setEdit changes three files as they are read (the release's or the overlay's), with
MbeFile::appendRow (a copy of a row at its table's end, the file rebuilt - later tables' rows and
the chunks moved, the 64-bit or the Vita's layout kept):

- `item_para.mbe` Armor / Weapon: the `like` item's row as id 9000 + id (+4 the full id, 209000 /
  109000 + id), +0x2c only the character's bit, +0x30 its model - an outfit's body number 100 + id
  (CrxModel::GetBodyModelNo's `%sb%02d`: j001b101), a weapon's AttachmentModel 9000 + id;
- `model.mbe` AttachmentModel (a weapon): the like weapon's, its figure `wa<id>`;
- `item_name.mbe` ArmorName / WeaponName: id 9000 + id, the name (Japanese, English).

The figure is the like item's (`j001b02`, `w001_01` - Database::addAlias: its .geom, .skel, .name; a
weapon's .anim; a body's motions are the b01 body's, as every costume's) with the add-on's meshes
put on it as HD Models puts a replacement's (applyFigureReplacement) - everything else (its
numbers, the help line, its icon, the lists, battles, the camp's model, saves) is the game's as it
is. Cr3OfflineDb::addGoods puts it on its shop's list (`com_1` - the premium shop, PiuComMenu,
which the field's Shop button opens: Fld2Main::SM_Shop, CreatePiucomTop - and the VS mode's Sp
Shop), goods 10000 + id (a weapon) / 11000 + id, its price in coins, GP or gold. Add-ons are
always sold and worn; a weapon is always drawn as its own. While HD Models replaces a figure of
the wearer's (`models/hd/<model>*`) an outfit not made for it (`hd_models`) is drawn as its like
item's body (with that one's replacement, if any) - its numbers still its own, as the game's armour.
`cr3tool addons <release> <folder>`: each one's rows read back, its goods, its model on its figure.

## Text (`message\*.dat`)

From `EvtTextData` and `EvtWindowMessage::ReadPage`; `tools/msg.py check`: all 874 files in the
three releases, 75,490 of the 75,504 strings UTF-8 (the 14 others, all in `instructions.dat`,
start inside another string's character: offsets into a shared tail, for entries not shown in that
language).

| | |
|---|---|
| header | u32 records' offset (0x10), u32 strings' offset, u32 records, u32 0 |
| records | 0x20 bytes: 8 u32 offsets into the strings, one per language (`Cr3UtilOptionLanguage`); messages count from 1 |
| strings | UTF-8, NUL-terminated |
| trailer | optional (853 files): a u32 voice id per record, then `voic`, u32 count - the last 8 bytes |

A message's commands: `\f` the page ends, `\n` the next line, `\c` the line is centred, `\#`
digit the line's colour (1 red, 2 (0, 0.8, 1), 3 green, 4 (1, 0.8, 0), 5 magenta, 6 white, 7
black; else white), `\d` and 3 digits the speaker's tag (one of 21: `d001`..`d007`, `d101`..`d103`,
`d301`..`d312`, `d407`, `d509`, `d510`, `d999` - its index picks the name from the window's name
data), `\w` digits a wait, `\@` a wait mark (each page gets one at its end), `\*` the message
ends, `\m` a page flag, `\\` a backslash.

The fonts: Android's APK carries TypeBank Gothic Pro Bold and Regular (`assets/00000`, `00001`:
CFF OpenType), the Vita's `CR2/resources/font` the same Bold plus DynaFont faces for Chinese and
Korean (`DFGB_H9.ttc`, `DFT_C5.ttc`, `DFMINBD.TTF`); the iPad's release has none (iOS's own).
Android draws text in Java (`local.mediav.Text2Bitmap`): white, antialiased, the typeface by
index - 0 `00000` (Bold: Japanese), 1 `00001` (Regular: English), 2 the system's (the other
languages; MenuText::SetTextRender: the option's language 0 / 1, else 2) - into a bitmap the
advance's width (plus twice a stroke) by the font's top-to-bottom extent, the baseline (size - 1)
from its top.

## The interface

The menus and windows are figures too (MVGL::Interface::PartsBase), drawn through the camera of
`hud_camera2D` (InterfaceMain::Initialize: interface 11's contained camera): orthographic, aspect
1.5, size 0.48 - a 0.96 x 0.64 space, 3:2, the camera at z 0.881, depth +-2.56 - fitted to the
screen and centred (on Android's 1.87:1 game area: by its height; measured against the reference
video within a pixel). A figure's animators besides its own are relative to its base pose
(`vstWin_talk` moves the name line +0.512). Joints place things: `call_<figure>` another figure,
`type<size>_<align><slot>` text (Cr3UtilSearchTextPosition: size S 28, M 32, else 64 pixels of a
1000-a-unit layout, drawn 4 smaller - SetTextRender; align L, C, R; the line's left edge half the
size left of the joint, its middle on it - SetTextOffsetData).

The vista's message window (VistaConversationWindowMenu): `vstWin` - `GEO_vstWin`, a black band
from y -0.4 to -0.192 (past the foot of any screen), `GEO_nameLine` (`hud_vstMsgTC` / `A8`, the
name's bar) - stretched across screens wider than 3:2 (SetScale aspect / 1.5); its slots `01` the
speaker's name (`typeS_L01`), `11` / `12` a page's lines (`typeM_L11`, `L12`), `21` / `22`
centred ones; `sendCsr_loop` the page cursor at `call_sendCsr_loop`. A line types a character an
update (MenuText::Step: + speed, EvtWindow::UpdatePage's 1 - 0 while skipping); the name at once.

The cut-ins' message window (ConversationWindowMenu, Cr3Event's window 0): `msgWin` - its
open and close animators `msgWin_in` / `msgWin_out` - stretched as the vista's on screens wider
than 3:2, 0.0403125 lower on narrower ones; slots `01` the name (`typeS_L01`), `02`..`04` a page's
three lines (EvtCutinWindow::GetLinePerPage), `05`..`07` centred ones; `msgCsr_loop` its page
cursor. Behind it (depth -0.064 against -0.048) the portraits (CutInWindowMenu): `cutIn`, one
material whose colour map is the face (`cutInNNN_LMM`, 512 x 256, set by EvtFace.SetTexture /
ChangeTexture) and whose DiffuseColor is its brightness (SetColor: 0.5 for who isn't speaking);
five layouts (EvtFace.Create 0..4: interfaces 24, 23, 22, 99, 100), each its io animation -
`cutInR_io`, `cutInLR_io`, `cutInL_io`, `cutInPty_io`, `cutInSgl_io`, 0.2 s, forward on opening
and back from where it is on closing - with the other side's `GEO_face*_L` / `_R` joints hidden.
On screens wider than 3:2 a one-sided layout moves toward its side by the margin over the 3:2
area's width (PositionCorrection: int((W - s 960) / 2) / (s 960), s = min(W / 960, H / 640); the
fit parameter's side - Cr3UtilGetFitXOffset's 3 x 3 table, 1 / 4 / 7 left, 3 / 6 / 9 right).

The narration (NarrationWindowMenu): `narrationPos`, no meshes - ten rows 0.048 apart, columns
`typeM_C01`..`C10` (x 0), `L11`..`L20` (-0.368), `R21`..`R30` (0.368), the cursor at
`call_sendCsr_loop50` - its text over the screen (the scripts fade it to black first). A page's
line i takes slot i (EvtWindow::ShowMessage; with a name tag, i + 1), always in the centred
column (SetStringData's alignment 1); the messages put blank lines first to set where it sits
(the prologue's: four, then the line at C05, the screen's middle). The windows' depths put them
in front of the fade windows' (GetWindowDepth: their z).

## Battles (`data\battledata.dat`)

BtlData's tables. The header: u32 offsets - +0x00 the characters, +0x04 the party, +0x08 the
monsters, +0x0c the couplings (encounters), +0x10 the areas, +0x14 the commands, ..., +0x30 the
strings - then s16 counts from +0x34 (characters 9, monsters 274, couplings 355 - one past the
records before the areas -, areas 63, commands 462, ...). A record's names are u32 offsets into
the strings, one per language (Android / iPad / Vita alike: +0 Japanese, +4 English).

| Record | Size | Fields |
|---|---|---|
| character | 0x98 | +0x08 its battle figure (`j001` Darwin .. `j007`; 9 `c102` Piupiu) |
| monster | 0x110 | +0x10 its figure - four characters - and colour (`m206a`: `m206`, images `m206a01`); +0x1c HP (GetMonsterHP: + 25 a level); +0x53 size (0 small, 1 medium, 2 large, 3 extra large, 4 human-sized) |
| coupling | 0x1c | +0x00 music; +0x02 the map (BtlMapTable, from 1: `d0151b` .. `d1154v`); +0x04 a flag; +0x08 three monsters (0 none) |

`BattleIN(id)` fights coupling `id` (FldEncount::SetBattle). The stage (BtlMainCtrl::StepInit):
the map's figure, its own lights (BtlMap: RenderContaindLights) with the directional one turned
to come from the camera (BtlMain::SetLights); the monsters' sizes pick a pattern
(BtlWork::SetSizePattern over BtlCouplingTable: S, SS, SSS, M, MS, MSS, MM, L, XL, XLXL, Hsolo,
Hpair; m310 its own, `neron`), the pattern where each stands - a joint of `battledpos`
(BtlDposTable: `dPos_sssL`, `dPos_mC`, ...; its names only hashed, no `.name`) whose place and
turn the figure takes (BtlModel::SetPosRot) - the party a pair on `dPos_pPairA` / `B`. They start
on their first motions (BtlMotionTable's 25: 0 `bb01` the stance, 1 `bb02`, `bg01`, `bd01`, ...,
`bz03`; the party bb02 then bb01). The cameras are `BattleCamera_move`'s and `_nomove`'s by name
(`Cam_Start_<pattern>_00` as it opens, `Cam_Getset_<pattern>_00` while commands are chosen,
`Cam_Win_*`, ...: BtlCameraCtrl::Start; near halved - at least 0.1 - far five times, at most
5000). `cr2tool battle <archive> all`: the 340 couplings with monsters set up, everything they use
in the archive, in all three releases.

The battle's interface (BtlInterface): the party's windows (BattleStatusMenu) `pc01win` /
`pc02win`, their `call_` joints placing `btlHpBar_per` / `btlMpBar_per` (posed at HP x 5 / max
seconds, at least 0.07: its `JNT_percent` moves an alpha-0 mask over the lost part, the depth test
hiding the gradient behind it), `btlFace` (images `btlFaceC00<n>` / `btlFaceA00<n>` alpha, n the
character), the labels (StatusId2: `hud_statusAI` by StatusIdParamPackTable, the joint
`call_status_frNN` naming the sprite - 01 HP, 02 MP) and the numbers (`pc0NhpNum` / `mpNum`'s
`call_dotNum_num1`: DotNumId2, five / four digits of DotNumParamPackTable's set 90 from
`hud_dotnum`, right to left, w / 1000 apart); the break gauge (BreakWindowMenu) `brkWin`,
`brkGauge` (posed at (gauge + 4) / 2 seconds), `brkInfo` (`brkInfoEV_io` / `PL` / `EN`); the
command's name in `btlMsg` (`typeM_C01`, `btlMsg_in`); the damage (DamageInfo00) `btlNum` with
`btlNum_fgrN` for N digits, a digit of set 20 (30, 40, 50, 60 for the other kinds:
damageinfodata01) at each `call_dotNum_idNN`, id01 the ones. An interface figure's own animation
(SetParameterDataBase's, alone in slot 0) is absolute; the animators added beside it relative.

## Sound

MVGL::Sound (over OpenSL ES on Android). 37 music tracks (`Sound/bgm01` .. `bgm37`) and two banks,
the effects (`Sound/sndeff`) and the voices (`Sound/voice`).

- **Where.** The Android OBB holds them after its MDB1 archive (which ends at 391 MB): the
  library's `obbtable_pos` / `obbtable_size` (40 u32 each: MVGL::Utilities::Fios::GetObbPos /
  GetObbSize) - 0 the archive, 1..37 the tracks, 0x26 sndeff, 0x27 voice; each piece at a 4 KiB
  boundary. The iPad keeps the same banks as files (`Sound.ios/sound/sndeff.bin`, `voice.bin` -
  byte for byte the OBB's) and its music as AAC in CAF (`bgmNN.caf`).
- **A track** (Android): an `MCA_` header of 0x400 bytes, then Ogg Vorbis - 44.1 kHz stereo,
  46 s .. 5 min. It loops back to its repeat frame at its end (Cr3UtilSoundPlayBGM:
  Cr3SoundSetRepeatFrame from the library's table, a sample; bgm27..29's lie past their ends:
  once). `cr2tool sound` decodes them all.
- **The iPad's tracks**: AAC-LC in CAF, 48 kHz stereo. The chunks are `desc`, `kuki` (an ESDS
  holding the AudioSpecificConfig), `pakt` (the packets' sizes, 7-bit big-endian runs, after the
  valid frames, the priming of 2112 and the remainder) and `data` (after a u32 edit count).
  - The iPad executable has its own repeat table (its Cr3UtilSoundPlayBGM's, `kBgmLoopIpad`). It
    counts AAC packets of 1024 samples, -1 for bgm27..29.
  - Packet p is p x 1024 less the priming in the decoded stream. Its 2000832 for bgm01 is the
    Vita's 2003653: the Vita's content runs some 2,400..3,000 frames later than the iPad's.
- **The Vita's** (`Sound.psp2/sound/`): SXD files (MVGL::Sound's PSP2 build) - `bgmNN.sxd` the
  music; `sndeff.sxd` the effects, `voice.sxd1` the voices' entries over `voice.sxd2` (their
  streams after a 0x60-byte "SXDS" header). Cr3UtilSoundPlaySE(n) / PlayVoice(n) play wave n
  (Cr3SoundPlay_Package): 391 effects and 3249 voices, Android's first 391 / 3249 in order.
  - An SXD is "SXDF", a 0x60-byte header (+0x20 its name), then chunks {char[4] id, u32 size,
    body}: REQD, NAME, WAVE, DATA.
  - WAVE: +4 its entries' count, then a u32 each from +8, the entry that far from it.
  - An entry: +0 flags (bit 1: streamed - +0x24 an offset into the `.sxd2`); +4 u8 the codec
    (0x42 ATRAC9, 0x21 HE-VAG) and +5 the channels; +8 the rate; +0x14 the frames;
    +0x18 / +0x1c the loop's start and end, both inclusive (Android's repeat frame at 48 kHz);
    +0x20 the stream's size; +0x24 its offset from there; +0x2c the ATRAC9 config as a
    little-endian word (0xFE7409F0: 48 kHz stereo, superframes of 1024 samples).
  - The music's tracks run on past their loop's end.
  - The effects: HE-VAG, 16-byte frames of 28 samples (a stereo wave's channels a frame each in
    turn), mostly 44.1 kHz where Android's are 22.05 kHz. The 33 stereo ones' left channel is
    Android's clip. The voices: ATRAC9 mono, 48 kHz (config 0xFE7005F0).
- **A bank** (CPackage): a table of {u32 offset, u32 size} - its length the first offset (394
  effects, 3250 voices) - over headerless signed 16-bit mono PCM at 22050 Hz
  (COpenSLESAudioPlayer::initialize(2, 1, 22050000 mHz)). Cr3UtilSoundPlaySE(n) /
  Cr3UtilSoundPlayVoice(n) play entry n (none at a volume of 0).
- **The game's numbers.** The scripts' Cr3Sound (PlayBGM(track, frames), StopBGM(frames),
  ReleaseBGM, GetState(0: the music's - 2 playing, -2 none), PlaySE(clip), PlaySE_Repeat(clip:
  looping, its slot), StopSE(slot, frames), StopSEAll, PlayVoice(clip), StopVoiceAll) take clips
  and tracks directly; a fade's frames are the game's updates (CSndNode::_FadeVolumeProc, 20 a
  second). A message's voice is its text's trailer id (EvtWindow::PlayVoice as its page starts).
  The battles' (BtlSound) go through tables (tools/gen_sound_table.py -> audio/soundtable.inc):
  PlaySE(n) a clip from a 300-entry s16 table; a voice by Cr3VoiceTable(figure, kind) - 22 figures'
  first four characters ("j001", "m309") x 1000 kinds -, the kind one of three at random from
  battledata's voice records (+0x2c, +0x46 of them: BtlSound::PlayVoiceFromData). The menus' own:
  0xb4 decide, 0xb5 back.

## Port New Game Plus marker

Native CR3-U saves include `cr3ngplus N`, a run count from 0 to 9999. Older saves
without it load as 0. Creating New Game Plus increments the count (saturating at
9999), preserves equipment-initialization flags 1021–1025, clears story completion, and writes `area t0108` without the previous
`place`, so the normal prologue spawn and scripts run. Eligibility uses main-quest
16's clear flag 6016, set after the main story's final battle. This is a port
extension, not a field in the original Vita save format. Carryover and reset rules
are documented in ENGINE.md.
