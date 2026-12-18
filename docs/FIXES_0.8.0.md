# CR3-U v0.8.0: the complete fix list

Every fix in CR3-U from v0.7.5 to v0.8.0. The [release notes](../packaging/release-notes.md) name only a few; this is
the whole list.

Most of these come from [#15](https://github.com/DuIslingr/CR3-U/pull/15): a code review of the whole port (the engine,
the battle rules, saves, setup and the tools), then three more review rounds on the changes themselves. Every finding
was checked against the code before anything changed. False alarms were left alone, and so was the game's own design.
Real bugs were fixed even where the original game has them too; those come first.

A few fixes are to parts that are new in v0.8.0 (the shared trilogy folder, the Android archive import for Vita saves,
the Vita3K converter). They were found and fixed before the release.

"Damaged or crafted" below means a file that isn't as the releases ship it: cut short, corrupted, or made on purpose to
break the game.

## Bugs the original game has too

- **World Select's dungeon list showed the wrong collection count from point 13 on.** The original looks up each
  ticket's item sheet by the point's place in the list, but its dungeon table holds dungeon 14 twice, so point 13 showed
  dungeon 16's progress and point 14 showed dungeon 17's. The port counts the sheet that the ticket's gift button opens.
- **The bomb fuse kept hissing after a script removed the bombs.** The original stops one fuse sound there but not the
  looping one, which played until you left the area. The port stops both.
- **Cheer points were spent on an assist that reached no one.** The original takes the points before it works out the
  assist's target, so an assist no one could receive (a low-HP member under an effect no command can target) used them
  for nothing. The port spends them only when the assist happens. This departs from the original.
- **Game scripts could open, overwrite or run any file.** The original's script engine includes Squirrel's file
  functions (`file`, `dofile`, `loadfile`, `writeclosuretofile`). No script in the game uses them, but a tampered copy,
  a translation, a mod or a script given to `cr3tool run` could. The port disables them: a script that calls one stops
  with "... is disabled". This departs from the original.

## Every other fix

### Battle

- Commands 1756, 1760 and 1844 always missed: they need a target with one of two effects, and the port required both.
  Either one is enough now, as in the original.
- An item chosen for a member who then couldn't act (knocked out, asleep, short of MP, command changed, battle over) was
  used up anyway. It goes back to the bag now, as in the original.
- A command left with no target (a second revival on an ally already back) spent its MP or HP. Not any more.
- Auto Battle: a command that hits everyone hit only one side. It hits both now.
- A skill's follow-up command came every time, even with no uses left or a failed chance. It comes only when the skill
  fires.
- A call for help whose monster has no model brought in an invisible monster (damaged or modded data only). It gives
  "...But no one came." now.
- Turn-end, defeat and new-wave scripts that wait before giving their commands lost those commands. The battle waits
  for them now, as the original does. A defeat script that ends the battle in that wait still counts as a loss.
- Multi-wave battles could pair one character's stats with another's figure. The battle keeps the party it began with.
- A next wave that failed to set up paid the won wave's EXP and money twice. It falls back to the victory and pays once.
- A battle with no usable fighters started empty and counted as won. It isn't started now.
- The break gauge looked even until the first hit, even with a VS gauge wildcard or `--gauge`. It shows the real gauge
  from the start, including a wildcard picked as the battle starts.
- The game over's Yes / No can be tapped or clicked, not only answered with keys.
- The defeat screen showed the battle's opening camera instead of the loss camera. It keeps the loss camera now.
- Tapping through the results' EXP count lost all the battle's EXP. The whole gain is kept.
- Damage numbers from earlier battles came back at the same moments in later battles. They're cleared now.
- Backspace couldn't leave a target menu whose side had no one to target. It goes back now.
- A motion that failed to load, or was made for another skeleton, left the unit frozen in its bind pose. It keeps its
  previous motion, or the default one.
- A defeat effect that failed to load moved another command's effect onto the defeated unit. Not any more.
- The glass-shatter intro started, with its sound, even when its screenshot failed to upload. It's skipped then.
- A battle table that failed to read kept what an earlier load had read. It's left empty now.
- Damaged battle data: out-of-range motion ids and drop ids are skipped instead of crashing or allocating huge amounts
  of memory.
- The older battle engine (used by no CR3 release, fixed anyway): stats, HP, MP and the charge can't overflow; a bad
  stat index isn't read.
- Older battle engine: an item was used up even when its MP couldn't be paid; a pair's Defend guarded one; a pair used a
  magic barrier twice; clearing a fighter's guard and states cleared only the guard.
- Older battle engine: a script that ends the battle as a command starts no longer runs the command; the menu dropped a
  stale item, offered Awake without an awakening and revival with no one down; a failed tutorial script can be retried.

### Camp, menus and space port

- Camp: an arrow key at the end of a list chose the focused row. It wore a gene, used or taught an item, opened or
  changed equipment, or opened a fuse or quest prompt. Arrows only move the cursor now; Enter chooses.
- Space port: the same in the shop and alteration lists, the town's destinations, World Select's dungeon and level
  lists, the quest list and My Page's gene cards (buy, travel, departure and detail prompts).
- The camp's on-screen Back in Items, Equipment, Fuse Gifts, Quests, Status and Options closed the whole camp. It steps
  back one screen now, as the Back key does; Options' Back also saves.
- Camp equipment: an item another member wears could be taken even when they couldn't wear yours in exchange, leaving
  them with an item they can't wear, or their starting kit. It's offered only when the two can trade, as in the
  original; otherwise it's grayed out.
- Gene pickers (an item used on a gene, an event's gene disposal, My Page's gifts) could show Gene Swap's Skills list
  instead of the gene cards. They always open on the cards now.
- An item's gene picker could read past the gene list on a bad tap. Such a tap is ignored now.
- Party-wide MP items weren't recognized in the camp before the first battle.
- The gene card view could open half drawn when a picture failed to upload. It opens only when all three are ready.
- Older camp screens: tapping a weapon, armor or accessory didn't equip it (only keys did); rows under the sopia
  question still reacted and could put the sopia in the weapon slot.
- Quest detail: Enter could set off on a quest whose OK is off (already active, finished or not ready). Not any more.
- Sp Shop boxes (Vita buttons): moving onto the GP Box left the Check button focused, so Confirm did nothing there.
- Sp Shop boxes (Vita buy mode): a buy panel or Check tapped while the carousel slid could buy or open the neighboring
  box. Those taps are ignored while it slides.
- VS: changes in the Sp Shop, gene lab and camp were saved only once you left VS ("SAVING.." showed, but nothing was
  written), so quitting from the VS top lost them. They're saved on the way back to the VS top, and retried there.
- Shops: a quantity of 0 or less was taken (a negative one paid you), and large totals could overflow. Both are refused.
- Lucky boxes: an unknown or empty sheet took your coins and gave nothing; a keyed box opened without a gold key. Both
  are refused before anything is taken.
- Gene boxes: a box with an empty basket took your coins and gave nothing. It's refused first now.
- Gift fusion: the gifts are checked to be held, as often as listed, and the gene to be givable before any gift goes.
- Gene merge: a stale preview could erase the wrong gene. The merge checks both genes are still where the preview saw
  them.
- Enhance and sell: a gene listed twice counted twice for EXP or pay but was removed once. It counts once now.
- Enhancing a gene with items needs the items held before the gene changes.
- Quest rewards: a missing prize box lost that prize. Every prize is checked before any is given; the claim stays open.
- The prize box says "sent to presents" correctly when the presents box is full.
- Item prizes and the daily item: huge counts, in the data or a damaged save, could overflow the 99 cap.
- VS tournaments: a run is settled once; it keeps its own prizes and wildcards if the list refreshes; a failed weekly
  reward draw is retried at the next settlement; the last tournament is recorded only once the run really starts.
- A shop or prize table that fails to load is treated as not loaded instead of being used half read.

### Field and events

- The 64-bit releases' collision boxes and spheres were read at the wrong offsets (area d1312's camera box came out
  flat). They're read right now.
- The field camera didn't collide with walls in an area with no camera-only collision.
- Footstep dust didn't show. It does now.
- A lit bomb could go off while the field was held for a scripted battle, breaking a rock without setting its flag. It
  waits now.
- The low-battery icon appeared only after the camp, shop or pub had been opened.
- The field goods vanishing mid-swipe could crash the game.
- Tapping a choice could pick the wrong answer when an earlier option had no tap area.
- The event clock ran one tick behind when one scene handed over to the next.
- A model turning on the spot stepped at 30 Hz. The turn is smooth now.
- The staff roll could hang at a huge scroll speed.
- A failed area load emptied the area you were in, and the next save wrote a place that can't be continued. The area
  stays whole and playable now.
- The town map: when the destination failed to load, its fade-out stayed over the screen. It fades back in.
- Event scripts: a reset or a failed start could leave the old script running into the new scene, and leaving an area
  mid-call let the call go on in the next area. Both start afresh now.
- A script whose main part waits fails to load now, instead of corrupting the script engine's stack.
- After a language change, an unloaded or temporary message catalog could be read back (a crash risk). A missing
  message file leaves an empty catalog, not the previous file's messages.
- The event fast-forward button re-read its layout file every frame. It reads it once now.
- Random areas: a piece's damaged collision file let you walk on nothing; the area fails to load with the reason now.
  A piece's sphere collision sat at the area's origin instead of on the piece.
- A damaged map name table shifted the gimmicks' names. The map fails to load with the reason now.
- Collision: a contact exactly at a move's end was missed. It counts now, and the character still makes the whole move.
- Gimmick boxes counted the space outside their corners as a touch (no area uses this yet).
- Script commands (ItemGet, SetBloom, GetRandom, number arguments) handle extreme values without overflowing.
- A script's huge flag number could allocate gigabytes. Flags past 0xffff, which a save can't hold, are refused.

### Saves and system data

- Settings kept in `system.txt` (language, graphics quality, volumes, the hands setting) never came back after a
  restart: a misplaced `else` skipped them. They're read now.
- A `system.txt` options line cut short silenced all three volumes. It's taken only whole now, and an out-of-range
  quality is clamped.
- A save that wrote its slot but not `system.txt` counted as done. The legacy save screen says it failed now, and the
  CR3 save is retried.
- A failed `system.txt` write is retried every 5 s on its own, without rewriting the slot, and kept through the title
  screen. The Options' writes are checked and retried the same way.
- Text saves end with an `end` line now, and a save is complete with it. Older saves load as before.
- A save that went through Windows line endings loads.
- A damaged gene line loaded half read, or lost the gene at the next save. The save is refused now, and the game you
  had stays.
- Gene ids: a save whose counter was behind its genes could give out duplicates, and the counter could overflow at the
  highest id. Both fixed.
- Ace Coupling, Last Attack and Finest Arts levels from a game loaded earlier carried into the next one.
- A huge or invalid play time is held to a sane range when read and written.
- `game.dat` import: an out-of-range dungeon or area is refused.

### Setup and installing a copy

Finding the copy:

- A `data/` folder holding only an `.apk` or `.xapk` is found now.
- A `.zip` given by its own path is searched for the game's archives.
- An APKPure-style `.xapk`: the staff roll and map table come from that bundle's own APK. A bundle you name never takes
  another bundle's library.
- A relative `CR3/resources` path finds its `eboot.bin`.

Installing:

- Replacing an iOS, Vita or fan-translation copy removed the working one first. It stays now until the new one is
  checked and moved in, and comes back if that fails.
- An `.ipa` that isn't Chaos Rings III deleted the installed app, leaving neither. It's checked first now, picked or
  dropped.
- An `.ipa` whose app name holds a backslash or colon could reach outside `ios/` on Windows. It's refused.
- A zip with a broken directory could install an incomplete app. It's refused.
- A folder that couldn't be read counted as copied. It fails the copy now.
- A full disk or unwritable folder while unpacking, decrypting or moving a copy in was taken for a broken file. It's
  reported as "can't be written" now: the profile folder is tried, and a dropped archive is tried again next start.
- Dropped Vita archives: a failed one blocked the ones after it, and one that didn't fit was marked done. Each is tried
  in turn now, and marked only once installed or found not to be the game.
- The record of dropped archives already tried matched part names (`backup-game.ipa` hid `game.ipa`).
- A fan-translation archive picked during setup goes to the profile folder when the game folder can't take it, as the
  Vita copy does.
- A translation set aside by a cut-short setup was loaded as a second translation at every start. It's skipped now.
- The setup screen: Right then Enter pressed quickly pressed the old button.
- Dropped files installed at start (`vita/`, `ios/`, `translation/`) take the game folder's setup lock, so they never
  run beside a setup.

Android:

- Picking the APK and its asset packs together kept only the last one. All are kept now.
- A failed attempt deleted the picked files, so the retry had nothing to use. They go back for the retry now.
- A wrong pick with the same name as your working APK destroyed it. That file is kept until the new picks read.
- Two picks of one name (`base.apk` from two folders) deleted the APK there before. One file a name is kept.
- A pick whose record of what it placed can't be written is undone instead of committed.
- Repacked `.apks` and `.xapk`: an unpacked copy (`unpacked/`, `assetpacks/`) was reused if its size matched, so
  another bundle's copy could be taken. Copies are tied to their bundle by a stamp now, or CRC-checked once.
- An unpacked copy's old stamp is removed before new bytes go in, so a cut-short unpack can't pass as the old copy.
- A bundle with two APKs of one name gives each its own copy; stale copies in `unpacked/` aren't used.
- A crafted bundle's APK name with a drive letter could write outside the bundle's folder on Windows. Refused now.

The shared trilogy folder (`vita/PCSG00457/`, shared by CR1-U, CRO-U, CR2-U and CR3-U):

- Setting up CR3's Vita copy, or `--prepare`, deleted the other ports' copies there. Only CR3's part is replaced now.
- A trilogy setup cut short, by any of the four ports, is put right by the next setup from a list of what it moved.
  The other games' parts are never dropped, also when it stopped between its last two renames.
- A list left over from an earlier run, or one that can't be read, never speaks for a later run. An unreadable one
  keeps everything and stops the next setup until it reads.
- The four ports take turns there (a shared lock). While another port is setting up, CR3-U says so and waits.
- A shared `vita/` with only the other ports' games (and their lock, list or staging) was taken for CR3's copy. Not
  any more. A copy left as `PCSG00457.old` by a cut-short setup still counts.
- A linked `vita/PCSG00457` is never emptied: nothing is carried out of the link's target.
- A setup that couldn't put a set-aside copy back deleted it, the only copy. It stops and keeps it now.
- CR3-U's own staging and record files carry a `.cr3` tag, so no port sweeps, restores or reads another's. An archive
  another port recorded as tried is now tried by CR3-U too.

`--prepare`:

- It could restore a half-removed old copy over the new one. Its marker goes only once the old copy is fully gone.
- If its marker can't be written, the copy before is put back. It no longer reports success when its own setup failed
  but another copy was found.
- Its start-up cleanup deleted every staging folder in the game folder, other ports' too. It removes only CR3-U's own
  now, in `vita/` only under the shared lock, and puts CR3-U's own set-aside copy back where its name is free.
- Setting a copy aside, clearing and restoring it now move only CR3's part of `vita/` and CR3's own app and Android
  files in `ios/` and `android/`. Other ports' apps and files stay where they are, also when added mid-run.
- CR3's in `ios/` and `android/` means: what setup recorded placing (`.cr3.placed`), the package-named files and
  `ChaosRings3*.app`, or with no record only the copy `cr3-prepared.txt` names. Another port's `base.apk` or `.app` is
  never claimed.
- Restoring a set-aside copy: a failed move deleted what was still aside, and an entry in the way mixed old and new
  files. The aside folder is kept whole now and the next run tries again.
- A marker that can't be renamed back stops the restore, so the next run doesn't clear the restored copy as new.
- A run that couldn't remove the previous aside copy stops before setting another aside.
- The aside folder is `vita.cr3.old/` now. An earlier build's `vita.old/` gives CR3's entries back and hands the other
  games' parts back to the shared folder; a linked one goes back as a link, never over another port's `vita/`.
- It no longer opens a video window in scripted runs.

### Vita save import

In the game:

- A damaged or crafted export: item ids and counts, map numbers, positions, HP corrections and item sheet ids are
  checked, and bad ones refused instead of making a broken save.
- A huge save document can't use up memory (a limit of a million values).
- A problem looking up the optional suspend save is a warning, not a failed import.
- A failed write while staging is caught before anything is installed.
- An import cut short (the game closed or killed partway) left a mix of old and imported saves. It's finished at the
  next start, once every file is checked.
- If it can only be partly finished, the game tells you before the title and names the folder with your older saves.
- A slot you saved to or deleted since the import began is never replaced or brought back.
- Slots are replaced in one step, so a failure keeps the previous save.
- A finished import whose marker couldn't be removed reported "partly finished" at every start. It's recorded as
  finished now.
- A marker with an out-of-range number stopped every start of the game. It's taken as invalid now.
- A finished import no longer rolls back because its staging folder couldn't be removed.
- Imports and recoveries into one profile take turns, also with the command-line tool ("Another import into this
  profile is running.").
- A new import overwrote an earlier unfinished import's record, losing where its backup is. It's kept beside it, and
  goes back if the new import is undone.
- Android archives: files besides the saves were unpacked without limit, so a small archive could keep the game busy
  for a long time. They count toward a 256 MiB cap now.
- Picking an archive in a second game window deleted the first one's unpacking. It waits its turn now.

The command-line tool (`tools/import_vita_save.py`):

- A failed install's rollback could leave a save half written. Each file is restored safely, and any that can't be are
  named with the backup folder.
- Two imports could both start, and one's rollback removed the other's marker. The marker is taken exclusively, never
  through a link, and only its owner removes it.
- Without hard links (FAT, exFAT), a save was written in place (a kill cut it short), or a file that appeared meanwhile
  was overwritten. A complete file is moved in only where nothing is, or the import refuses.
- A staging folder that couldn't be made left the marker and blocked every later import; one that couldn't be removed
  turned a finished import into "failed". Both fixed.
- A marker that can't be removed after a finished import is recorded as finished; the next import, or the game, clears
  it.
- In step with the other ports' copies: CR3's save sections must be objects, the pending marker stays until every
  file is in place, and the restore copies are made first, so a rollback only renames.

### Settings and the command line

- `--fps`, `--renderer`, `--resolution`, `--upscaler`, `--quality`, `--sharpness`, the HD and art flags, the speeds and
  `--cheats` were saved into `settings.ini` when Options saved anything. They apply to that run only, as `--help` says.
- `--set`: `vsync=2`, a cheat turned off, or a key with spaces around it overwrote the file's own value; `display=2`
  also changed `fullscreen_kind`, so F11 later picked borderless. The file's lines are kept now.
- `--upscaler fsr4` where it can't run (OpenGL) wrote `upscaler=0` into `settings.ini`.
- A run-only setting changed in Options and back wrote the file's old value. Once you change it, it's yours.
- Options' Reset (Cheats or Graphics) wrote a run-only value's file line back instead of the reset's default.
- `--language` picks the language for that run only: `system.txt` or a loaded save no longer switch it back, and it
  isn't written into saves or `system.txt`, also on a fresh profile.
- Options > Graphics > Reset forgot the game language chosen in Other.
- Asking for English where only fan translations exist took the last one. It takes the first (fan English before fan
  Spanish). An overlay with no text isn't offered as English.
- `--width` or `--height` on its own was replaced by the default size. It's kept now; the other side follows.
- Only the left mouse button (or a touch) taps and drags; a middle or side click tapped, and letting go of one ended a
  drag.
- A low `fps=` right after start could hang the frame pacer.
- `--time`, `--run` and `--walk` took infinite values and never ended. They're clamped to a day. `--gauge` is clamped
  to its range.
- Android: a failed orientation lock counted as applied. It's retried at the next settings change.

### Graphics, upscalers and audio

- Music: a track played once was called over about half a second early, so a script starting the next track cut off
  its end.
- Music with no sound device (`--mute`, `--capture`) never ended a track played once. It keeps time now.
- Vita: a track the music list gives no loop looped anyway. Loop points from the list are checked against the track.
- AAC music: positions count the decoder's silent first packet, so seeking to the start plays the start.
- Sound: the voices were skipped when the effects bank failed to load.
- OpenGL: Options' Sharp filtering didn't apply to 3D models. It does now, as on Vulkan.
- OpenGL: a frame could start partly uncleared after clipped drawing; a filter that half failed to build drew with
  nothing; a shader that failed to link leaked its partner.
- Motion for points behind the camera was invalid, which the upscalers read as garbage. It's finite now.
- DLSS and FSR 4: a window size they couldn't start at turned them off for the session. That size uses plain scaling
  now, without jitter (it shimmered), and they come back at another size.
- FSR 3: memory binding failures are caught; very small render sizes have all their views; the first frame after a
  resize uses its own sizes.
- macOS and iOS: the Vulkan instance declares the Metal exports MetalFX needs.
- A failed HD texture reload left a blank texture. The old one is kept.
- HD textures: a broken `.crhd` hid a `.png` of the same name; an export's failed write could lose the old file.
- HD models (glTF): normals under uneven scaling, faces under mirrored nodes and vertices with mixed joint corrections
  come out right; a missing material falls back to the first.
- glTF export: a rotation that differs from the rest pose only in sign (+90 vs -90 degrees) was dropped; a failed
  export lost the old `.glb`.
- Effects: finished effects are removed; an emitter whose life ends mid-step still emits before the end; children of
  anchored emitters are drawn in the anchor's space; a Vita emitter's count can't overflow.
- Text: fonts with embedded bitmaps (such as a system CJK fallback at small sizes) were drawn garbled. They're drawn
  from their outlines now.
- Text: a broken UTF-8 byte swallowed the characters after it.
- Android system fonts: the font list's spaces around `=` are read, and a font that fails to load moves on to the next.
- Subtitles: a cue ends at a line of only spaces or tabs.

### Asset and file reading (damaged or crafted files)

These are refused, skipped or bounded now, instead of being read past their end, filling memory or the disk, or
hanging:

- Game archives: an archive inside a zip member reading past the member; an empty member taken for an archive; table
  sizes before memory is set aside; compressed entries growing past their size; a zero copy distance.
- Checking a second copy changed how the open copy's animations were read.
- Tables: rows and child chunks past the file; numbers out of range (clamped).
- Add-ons: a rejected add-on left item rows; one bad row dropped the rest; `hd_models` took no commas; numbers past an
  int were accepted. Aliases now also apply to translations added later.
- The staff roll's text and the map table (it needs both its first records).
- The message wait tag's number.
- Vita dump decryption: page headers are checked before hashing, and folder paths are capped.
- Textures: memory set aside before the data was checked; sides over 16384; PVR3 metadata running into the pixels;
  packed layouts over 32 bits (a stack overflow); PVRTC sizes, including non-square and odd ones, that read past the
  data.
- HD texture PNGs: the size is checked before decoding.
- Meshes: half floats counted as 1 byte; the stride probe outside the vertex; meshes whose smoothing would be quadratic
  (left unsmoothed, no stall).
- glTF: buffer views and accessors past their data, sparse accessors and parent loops (checked in linear time).
- Animation: offsets outside the file; a joint index past the skeleton (a write past memory); a key read half; a
  constant table with no valid offset (it put header bytes into joint 0).
- Effects: curves cut short or sharing keys, node loops and huge fan-outs.
- Movies: box lengths, out-of-order sample runs, impossible sizes, offsets near 2^64; reopening a movie starts clean,
  and a decoder that failed isn't used; subtitle times can't overflow.
- Sound: raw effects with no whole frame; Vita waves outside their file; game library symbol lookups; bank entries past
  their bank; ranges past the file; decoder setup failures; bad channel counts, rates and configurations; descriptor
  fields; failed frames handed out later; CAF trims and packet sizes; MP4 boxes, counts and offsets; empty packets.
- Translations (`.po`): an entry followed at once by a context line was dropped; a long placeholder crashed the game.
- Collision files: unknown shape kinds and records cut short.
- Scripts: the bytecode check's line count and float-to-int conversions can't overflow.
- The game's manual (`instructions.dat`) and the armor help's status list.

### Tools

- `cr3tool save-export`: it needs a map `game.dat` can name and a whole position (no more d1020 or a zero place), and a
  failed write keeps the old file.
- `cr3tool extract` and `images`: failed writes are listed and fail the command; a file counts only once written whole.
- `cr3tool field-scripts` replays each tap from before the area's entry; `walk` fails when a spawn doesn't settle or a
  named map isn't walked.
- `cr3tool gltfcheck`: a missing figure or unreadable geometry fails; round trips get their own folder; the base pose's
  error is the real distance.
- `mvgl.py`: entries must decode to their sizes; `extract` never writes outside its folder (`..`, absolute paths,
  links, other drives), decodes before opening the file and exits 1 on a bad entry.
- `geom.py`: index types read by width; strides and spans checked; half floats accepted; the preview's normals and bad
  indices fixed.
- `anim.py` and `skel.py`: data past the entry, a wrong next-set start, bad parents and NaN poses are reported; one
  damaged entry no longer ends the run.
- `msg.py`, `mbe.py` and `vita_self.py`: data past the file is refused; `msg.py check` exits 1 on errors.
- `hd_textures.py`: a stale iOS alias is refreshed on any run; `--waifu2x` and `--esrgan` folders find the program on
  Windows and without its executable bit; edges are padded, not wrapped; `--max` is capped at 8192.
- `hd_textures.py`: aliases are written whole; an old `.crhd` is removed only once its `.png` is in place; an alias you
  edited is replaced only with `--force` or after a new upscale.
- `ui_strings.py`: octal and `\x` escapes decode as UTF-8 bytes; `--check --new` no longer writes a catalog.
- Ghidra exports are published whole (a canceled or failed run publishes nothing), with locale-independent numbers;
  string references and `movw`/`movt` pairs are read right.
- `re_setup.sh` stops on a failed step, and its iOS and Vita parts stop instead of waiting forever for a failed Android
  part.
- `match_functions.py`, `combine_names.py`, `sq_bindings.py`: string anchors held out in `--check`, ELF `_Z` names
  kept, no division by zero, TSV read as written, a string with no end isn't a name.
- `vita3k_pack.py`: premultiplied pack files were dropped or compared wrong; 12 pictures gained or corrected their match
  on the real pack.
- `vita3k_pack.py`: an inconclusive comparison is ambiguous instead of a win; flat fills no longer match each other
  (`--relative` is 0.9 now); `--reuse` redoes comparisons the new limits change.
- `vita3k_pack.py`: a rerun removes the pictures it no longer matches, unless you changed them; the log names the
  candidates a match beat; the docs say where the game reads the output.

### Build and CI

- llvm-mingw Windows builds load Vulkan only when it's there, so they start with OpenGL on a PC without it.
- `glslc` from FindVulkan is used as the program; bundled FAAD2 or OpenH264 turned on after a configure works; a
  removed `.po` catalog is noticed.
- CI: a version tag always checks the APK's release certificate, so a debug-signed APK can't be published.
- CI: linuxdeploy is pinned to a tagged release and its SHA-256 is checked.
- CI: the launcher icon check reads a release APK's shortened resource names.

## New in v0.8.0

Not fixes; the [release notes](../packaging/release-notes.md) describe each one.

- Vita3K texture packs to HD textures (`tools/vita3k_pack.py`).
- The Android launcher icon.
- Vita saves from a `.zip`, `.7z` or `.rar` on Android.
- Safety for game folders shared with the other Chaos Rings ports.
