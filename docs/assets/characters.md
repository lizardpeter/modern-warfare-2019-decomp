# Multiplayer characters and their animations

Where the pieces of an operator are, and how his clips go together. Measured on `body_mp_western_fireteam_west_smg_1_1`
and the clips of `common_stream_mp` (1.63) with the readers of models.md and animations.md; the state machine that picks
clips (`playerasm`, a suit animation package in the same zone) is **not read**, so which clip plays when, and blend
times, are still unknown.

## Where they are

- **Model records**: `common_mp`, `common_base_mp`, `common_cp` and `embassy` name no multiplayer body; the co-op zone
  `cp_sv_speed` has four whole ones (`body_mp_western_fireteam_west_{ar,dmr,lmg,smg}_1_1`) with their heads.
- **Nearest surfaces**: a small zone each, `mp_bd_<body>_lod0_l15_tr` (bodies), `mp_hd_<head>_*_tr` (heads). The further
  forms are items of the packs, keyed by the xmodelsurfs +0x10; the same item can be listed by several packs.
- **Materials**: the level's `techsets_*` zone, by the names `mco/...`, `mo/...`.
- **Animations**: 11,566 in `common_stream_mp`: 7,806 `sdr_mp_*` (soldiers), about 1,370 `mp_*`, 1,913 `s4_mp_*`.

## The skeleton

`tag_origin` > `j_mainroot` > `j_spinelower` > `j_spineupper` > `j_spine4` > neck and collarbones. The head model starts at
`j_spine4` and is put where the body has it. The rifle does **not** hang from a hand: `j_gun_adjust` > `j_gun` hang from
the right collarbone, and the hands' clips keep one place on `j_gun` in every gait (right wrist 32.1 cm behind and 9.1 cm
below it, left 3.8 and 6.2). About a third of the joints (`j_proc_*`, `*twist*`, `*dq*`) are in no clip: the game turns them by
rule (*rules not read*).

Hit volumes: `boneInfo`'s boxes: 22 bones have one, 20 of them with a `hitLocation_t` (models.md).

## The layers

1. A gait's clip: a whole body with the hold in it, 30 frames a second, its ground covered as root motion.
2. The aim, additive: `sdr_mp_aims_ar_circle_90` and its kin have 361 frames, and the frame is the **direction**: 0 up, 90
   right, 180 down, 270 left, each 90 degrees out (the gun's axis is within 1 degree of that, checked by posing). The weight is
   then the angle over 90. There are ones for hip and `_ads`, standing, `_crouch`, `_slide`, `_laststand` and prone.
3. `sdr_mp_addoff_<weapon>_{ads,nonads}`, additive, one frame: that weapon's difference from the hold. The M4's hip one is no
   change: the clips were made with it.
4. `mp_stand_custom_fire_*`, additive over trunk and arms; `*_custom_reload_*` replaces everything above the hips (61 bones).
5. `mp_fingers_*`: fingers for a grip.

Names end in a keypad direction: 8 ahead, 2 back, 4 left, 6 right, 7 9 1 3 between; `_alt` is another way to cross the feet.

## The ground each gait covers (inches a second)

| | 8 | 9 / 7 | 6 / 4 | 3 / 1 | 2 |
|---|---|---|---|---|---|
| shuffle | 25 | 23 / 24 | 19 / 24 | 23 / 23 | 24 |
| walk | 103 | 88 / 89 | 68 / 70 | 73 / 75 | 84 |
| jog | 199 | 163 / 171 | 134 / 130 | 136 / 152 | 145 |
| sprint (`_ar`) | 247 | 224 / 224 | | | |
| super sprint (`_ar`) | 266 | 266 / 266 | | | |
| crouched, fast | 96 | 82 / 80 | 106 / 94 | 78 / 78 | 83 |
| prone, fast | 34 | 30 / 34 | 23 / 26 | 25 / 27 | 27 |

A loop is usually six steps. Notes mark the feet (`footstep_left_large`, `mvmt_step_pre`, `mvmt_step_post`), the pose (`anim_pose =
foot_r_forward`), and where the left hand's hold is let go and taken again (`ik_out_start_left_hand`, `fingers_out_end_left_hand`).

## Forge

`tools/build_character.py` in Forge's importer (lizardpeter/Rust-test) makes a playable character of these; what it shows beside
Forge's own is in that repo's `docs/CHARACTER_REFERENCE.md`.
