#!/bin/sh
# The Vita's buttons, as the port takes them across any CR3 release: cr3view headless, its
# virtual controller (CR3_PAD_SCRIPT) pressing, each case's log lines looked for in order.
#   pad_vita_test.sh <cr3view> [group ...]   (CR3_VITA_DATA or CR3_DATA: any CR3 release - without one, skipped;
#   a group: a want line's name - one that no want line has, or none run, a failure)
viewer=$1
shift
data=${CR3_VITA_DATA:-$CR3_DATA}
[ -n "$data" ] && [ -e "$data" ] || { echo "CR3_VITA_DATA / CR3_DATA not set: skipped"; exit 77; }
work=$(mktemp -d "${TMPDIR:-/tmp}/cr3pad.XXXXXX") || exit 1
trap 'if [ "$problems" -eq 0 ]; then rm -rf "$work"; else echo "failed test logs: $work"; fi' EXIT
mkdir -p "$work/home"
problems=0

# run <case> <pad script> <expected lines, | between> -- <cr3view args>
run() {
    name=$1 pad=$2 want=$3
    ran=$((ran + 1))
    shift 3
    [ "$1" = "--" ] && shift
    # (the port's own text in English - the log lines looked for are its words - unless a case sets CR_UI_LANG itself)
    HOME="$work/home" XDG_DATA_HOME="$work/home" SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CR3_PAD_SCRIPT="$pad" CR_UI_LANG="${CR_UI_LANG-en}" \
        timeout 120 "$viewer" --per-user --data "$data" --mute "$@" > "$work/$name.log" 2>&1  # (--per-user: the profile in $work/home, not user/ beside the build)
    status=$?
    if [ "$status" -eq 0 ] && awk -v want="$want" 'BEGIN { n = split(want, w, "|"); k = 1 }
        k <= n && index($0, w[k]) { ++k }
        END { if (k <= n) { print "  missing: " w[k]; exit 1 } }' "$work/$name.log"; then
        echo "$name: ok"
    else
        echo "$name: FAILED"
        echo "  viewer exit: $status"
        tail -25 "$work/$name.log" | sed 's/^/    /'
        problems=$((problems + 1))
    fi
}

cases="$*" used= ran=0
# want <group ...>: one of them asked for (all, nothing asked); each one asked for noted - a name no want
# line has is refused at the end, not a pass that ran nothing
want() {
    [ -z "$cases" ] && return 0
    hit=1
    for g; do
        case " $cases " in *" $g "*) used="$used $g " hit=0 ;; esac
    done
    return $hit
}

# CampFieldMenu (FUN_811116b4): △ opens on Camp, ← ↑ / ↓ the cursor round the shown buttons, × shuts, ○ presses
want field-bar && run field-bar "3:north 3.5:left 4:up 4.5:up 5:down 5.5:down 6:south 7:north 7.5:east 9:quit" \
    "field: the buttons opened|field: the cursor on 101|field: the cursor on 108|field: the cursor on 105|field: the cursor on 108|field: the cursor on 101|field: the buttons closed|field: the buttons opened|field: the cursor presses 106|camp: open" \
    -- --area t0101 --flag 26 --flag 27

# One pad as two (CRO-U #4: a Flydigi Vader 4 Pro listed twice, its input on the second): a second controller plugged
# in while the first is in use is opened too, and a button on it takes over; a nudge on the first takes nothing (the
# stick pushed past half way after it takes it back, so its "now" comes after lx=1), and with the one in use taken out
# the other goes on. A controller not the run's own (foreign: as a real pad or another program's would be) is left out
want two-pads controllers && run two-pads "0.5:foreign 1:plug 3:north 3.5:left 4:use=1 4.2:lx=0.3 5:lx=1 5.3:lx=0 6:south 7:unplug 8:north 9:quit" \
    "test controller: foreign|controller: CR3-U test controller ignored (test run)|test controller: plug|controller: CR3-U test controller (also open|controller: now CR3-U test controller|field: the buttons opened|field: the cursor on 101|test controller: lx=0.3|test controller: lx=1|controller: now CR3-U test controller|field: the buttons closed|test controller: unplug|controller: CR3-U test controller|field: the buttons opened" \
    -- --area t0101 --flag 26 --flag 27

# SelectTwoChoicesMenu (FUN_8123f2f4, the cursor FUN_8128d1ea): □ fast-forwards to the choice in any language, ↓ / ↑ round the options from the first, ○ the one under it
want choice && run choice "1.5:hold=west 3.2:release=west 3.5:down 4:down 4.5:down 5.5:east 7:quit" \
    "choice: the cursor on 2|choice: the cursor on 1|choice: the cursor on 2|choice: 2 of 2" \
    -- --area t0101 --input "call:c111_s110_t01_00101"

# L / R over CR3's menus: OptionMenu's tabs (FUN_81203e54: not round - CR3-U's Cheats and Graphics after the game's
# three, R stopping at Graphics), the gifts' categories (0x81189cf2)
want shoulders && run options-tabs "3:r 3.5:r 4:r 4.5:r 5:r 5.5:l 6.5:quit" \
    "options: tab 1|options: tab 2|options: tab 3|options: tab 4|test controller: r|test controller: l|options: tab 3" \
    -- --area t0101 --flag 26 --input "camp:open camp:button6"
# OptionMenu's Sound tab (the Vita's 0x81203e54): ← a bar's step of 10 (the effects' com_003, the voices' j002_110), ↓ past
# Voice to CR3-U's Quit Game (a desktop's), ○ asks "Quit the game?", ○ on No - the Options stay
want camp && run options-quit "3:left 3.5:down 4:left 4.5:down 5:left 5.5:down 6:east 7:east 8:quit" \
    "options: volume 0 at 90|options: sound row 1|options: volume 1 at 90|options: sound row 2|options: volume 2 at 90|options: sound row 3|options: quit the game? (asked)|options: quit the game - no" \
    -- --area t0101 --flag 26 --input "camp:open camp:button6"
want shoulders && run gift-categories "3:r 3.5:r 4:l 6:quit" \
    "camp: gifts, category 1|camp: gifts, category 2|camp: gifts, category 1" \
    -- --area t0101 --flag 26 --input "camp:open camp:button3"

# ContinueMenu (0x8113c03a): ↑ / ↓ over Give Up / Revive, ○ presses (no gem: told), the question's ↓ No, ○
want continue && run continue "1:until=continue? 1:down 1.5:up 2:down 3:east 4:east 5:up 6:east 6.6:down 7.2:east 8:east 8.6:east 10:quit" \
    "continue: the cursor on 1|continue: the cursor on 0|continue: the cursor on 1|continue: 1 to 4|continue: 4 to 1|continue: 1 to 2|continue: 2 to 1|continue: 1 to 2|given up" \
    -- --battle 2612 --team-level 1 --input "auto ctn:hold"

# Fld2CameraGom::UpdateControl (0x810c4f9a): the right stick as the camera's touch - 1 s full right 1.5 rad,
# 0.4 down 0.45 rad a second, the tilt kept within 20 degrees
want camera && run right-stick "6:rx=1 7:rx=0 8:ry=-0.4 9:ry=0 10:quit" \
    "yaw -1.50, pitch 0.30|yaw -1.50, pitch 0.35" \
    -- --area d0301

# TitleMenu (0x81256cde): ○ or START its tap
# (LogoMenu first: START - any key or tap - ends the logos, then the title's own)
want title && run title-start "1:start 3:start 5:quit" "title: the logos|title: the logos skipped|title: START|title: tapped" -- --title
# CR3-U's title Quit (a desktop's): Escape asks "Quit the game?", × (Back) is No - the title waits on; ○ on No the same
want title && run title-quit "1:start 4:key=Escape 4.5:south 5:key=Escape 5.5:east 6.5:quit" \
    "title: the logos skipped|title: quit the game? (asked)|title: quit the game - no|title: quit the game? (asked)|title: quit the game - no" -- --title

# Fld2CameraOrtho (CreateArea2D: e0015): s111_d02_00202's SetMode(1), Scroll(0, -1), ScrollTo(0, 0.8, 400) - the picture
# panned up to the castle
want camera && run area-2d "16:quit" \
    "the 2D camera, mode 0|scrolled to (0.000|scrolling to (0.000 -" -- --area e0015 --player j001 --flag 2131
want camera && run camera-behind "5:rx=1 6:rx=0 6.5:l 7.5:quit" \
    "camera: the right stick let go|camera: behind the player" -- --area d0301
want saves && run save-footer "1:start 3:start 4:down 4.5:up 5:right 5.5:down 6:quit" \
    "title: save focus 1|title: save footer copy|title: save footer delete|title: save focus 1" -- --title
want movies && run movie-pad "3:north 4:east 5:north 6:west 7:quit" \
    "movie: paused|test controller: east|movie: resumed|movie c01: skipped" -- --movie c01 --area t0101
want goods && run field-goods "3:r 3.5:r 4:west 5:quit" \
    "field: the goods arrows up|field: goods cursor 1|field: the goods name 1|field: goods cursor 0|field: goods uses 0" \
    -- --area t0101 --input "goods:show0 goods:show1"
# Fld2TaskPlayer::SetStateRide (0x00878858): d03's animal - the tutorial, ○ yes -, ridden; goods button 5 (□ uses
# the focused goods: Fld2GoodsButton::OnUpdate 6 - the script's VehicleOut), ○ yes, off
want goods && run ride "3:east 4:east 5:east 6:east 7:east 8:east 10:ly=1 11:ly=0 12:west 13:east 14:east 15:quit" \
    "yes / no: yes|the ride on (c602)|field: goods uses 5|VehicleOut|yes / no: yes|the ride off (c602)" \
    -- --area d0302 --player j001 --input "call:c602_00"
# Fld2TaskCamera::ChangeToyCamera (0x9ebd2c): goods 1 in d1102 over the sea - the right stick tilts the look (UpdateControl:
# 45 degrees a second at full), cam_00 in focus, ○ the shutter (its cam_00: the photo, ○ through it), × back (ToyCameraOut)
want goods && run toy-camera "7:ry=1 7.6:ry=0 8.5:east 9.5:east 11.5:south 13:quit" \
    "the toy camera on|toy camera: focus cam_00|toy camera: shot cam_00|area script: ended|ToyCameraOut|the toy camera off" \
    -- --area d1102 --player j001 --input "wait:2 put:22/6/2/-0.153 wait:3 goods:show1 goods:1"
# Fld2TaskPlayer's footsteps (SM_Run 0x873a2c -> GetMoveSE 0x8783b0): t0101's se08 floor, a step past 1.5 run, one of
# fe_125 .. fe_127 (CR3_EVTANIM logs each)
export CR3_EVTANIM=1
want field && run footsteps "3:ly=1 5:ly=0 6:quit" 'step on "se08": fe_12|step on "se08": fe_12' -- --area t0101 --flag 26 --flag 27
unset CR3_EVTANIM
# CheckFall (0x8781b0): put 1 above d0202's floor by the ladder - the fall, landed (fe_033); then the ladder's foot
# (SetStateLadder 0x878ae0, the "!"), a rung up, off at the top (SM_Ladder 0x8749b4); the tutorials tapped through first
ladder_pad=""
for i in $(seq 2 40); do ladder_pad="$ladder_pad $((i / 2)).$((i % 2 * 5)):east"; done
want field && run ladder "$ladder_pad 24:ly=1 26:ly=0 30:quit" \
    "falling from|landed at|field: the talk mark up (ldr_01)|ladder ldr_01 from the foot (floors 2.00 .. 5.00)|field: the talk mark down|off ladder ldr_01 at the top" \
    -- --area d0202 --player j001 --input "put:-19/3.2/-13.4/3.14159 wait:1 check"
want lunch && run lunch-balloons "0.1:until=the_balloons,_at_frame 0.5:up 1:down 1.5:east 4:quit" \
    "lunch: the balloons, at frame|lunch: the cursor on|lunch: the cursor on|lunch: s001_t02_00301_" \
    -- --area t0101 --page 0.01 --input "lunch:start:s001_t02_00301_evt:s001_t02_00301"

# Fld2Jem (round 26): walked into d0202's jem_02 - GetJem: under 99 a Gem (500001), at 99 ExchangeGem (Invoke 19) and
# its Continue Gem (400006) told; the d0508 door (Fld2Door) opening on the way in, closing on the way out
export CR3_TRACE_NATIVES=Item
gem_pad="$(k=1; while [ $k -le 24 ]; do printf "%d:east " $k; k=$((k + 1)); done)26:quit" # (the area's tutorials tapped through)
want field && run gem-pickup "$gem_pad" \
    "area d0202: event box jem_02|area d0202: jem_02|Cr3System.ItemGet(500001, 1)|effect fe101get04 on jem_02" \
    -- --area d0202 --player j001 --input "put:-0.3/2.6/-4.9/0 wait:1"
want field && run gem-exchange "$gem_pad" \
    "area d0202: jem_02|Cr3System.ItemCheck(400006)|EvtWindow.SetItemMessage(7, 400006, 1)" \
    -- --area d0202 --player j001 --cr3-item 500001:99 --input "put:-0.3/2.6/-4.9/0 wait:1"
unset CR3_TRACE_NATIVES
want field && run door "6:quit" "area d0508: door door_00|area d0508: door_00 opening|area d0508: door_00 closing" \
    -- --area d0508 --player j001 --input "wait:1 put:0/0.5/-5/3.14159 wait:1 put:0/0.5/-7.6/3.14159 wait:2 put:0/0.5/-4/3.14159"
# Cr3System.Reboot (t01's Reboot(): flag 2076 without 2192 - Episode 1's end, told, then the title again; no logos)
want field && run reboot "2:east 3:east 4:east 5:east 6:east 7:east 9:quit" "area t0101: evt000 running|Reboot: back to the title|title: CR3's" \
    -- --area t0101 --flag 26 --flag 27 --flag 2076

# ModeSelectMenu (TitleMenuMain 4 / 0xe .. 0x18): a file with story flag 40 - the mode select; Main, No (back to
# the buttons), Main, Yes - into the story
save_dir="$work/home/DuIslingr/CR3-U"
if want title; then
    mkdir -p "$save_dir"
    printf 'CR3-U save 1\nflags 1 26 27 40\narea t0101\n' > "$save_dir/save1.txt"
    run mode-select "1:start 3:start 4:down 4.5:east 5.5:east 6.5:east 7.5:down 8:east 9:east 10:east 13:quit" \
        "title: mode select|title: mode Main pressed|title: mode no|title: mode Main pressed|title: mode yes|title: mode story|continue: t0101" -- --title
    rm -f "$save_dir/save1.txt"
fi

case_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
for group in shop camp battle; do
    [ ! -f "$case_dir/pad_${group}_cases.sh" ] || . "$case_dir/pad_${group}_cases.sh"
done

for c in $cases; do
    case "$used" in *" $c "*) ;; *) echo "$c: no such group"; problems=$((problems + 1)) ;; esac
done
[ "$ran" -gt 0 ] || { echo "no case ran"; problems=$((problems + 1)); }

echo "the Vita's buttons: $problems problems"
[ "$problems" -eq 0 ]
