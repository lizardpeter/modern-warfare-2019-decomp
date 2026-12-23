# Sound (`.sabs` banks)

Audio is in `.sabs` files (5,629 in the install; 1,074 in the uploaded archives), per map, mode and language
(`mp_t_gun_course.sabs`, `englisheng_mp_t_gun_course.sabs`, `patch_…`). Measured on `mp_t_gun_course.sabs`
(15,155,328 bytes, 705 sounds); read by `tools/assets/sabs.py`. Status: **all 705 sounds decode**, and the zone's
`soundbank` aliases are linked to them by id, and the alias parameters (volume, distances, …) are named.

## Header

| Off | Field | Measured |
|---|---|---|
| +0x00 | u32 magic 0x23585532 | |
| +0x04 | u32 version 10 | |
| +0x08 | u32 entry size 0x2C | |
| +0x10 | u32 0x40: size of the second table's entries | |
| +0x14 | u32 **sound count** (705) | |
| +0x20 | u64 file size | equals the file |
| +0x28 | u64 **entries offset** (0xE50000) | |
| +0x30 | u64 second table offset (0xE58000): 0x40 bytes per sound, random-looking (hashes?) | *unknown* |
| +0x38 | 16 bytes, a GUID | |

## Entry (0x2C bytes)

| Off | Field |
|---|---|
| +0x00 | u32 sound id: SND_HashName of the file name, below |
| +0x04 | u32 byte size of the packets |
| +0x08 | u32 byte size of the packet table (4 per packet) |
| +0x0C | u32 sample count per channel (the playable length) |
| +0x14 | u32 file offset of the packet table; the packets follow it |
| +0x1C | u32 sample rate (48,000 for all 705) |
| +0x20 | u8 channels (1 or 2; equals the Opus stereo bit of every sound) |
| +0x22 | u8 codec: 14 = Opus (every sound measured) |
| +0x24 | 8 bytes, *unknown* |

## Audio

The packet table holds one u32 offset per packet (relative to the first packet); each packet is `{u16 length,
Opus packet}` and decodes to 960 samples (20 ms at 48 kHz). Measured on all 705 sounds: every length prefix equals
its packet's size minus 2, and the decoded length exceeds the stored sample count by 960–1,919 samples: every sound
has one packet more than its length needs.

**That first packet is lead-in** and must be dropped. Of 2,383 one-shot sounds of the common multiplayer bank (up to
two seconds long) none reaches a tenth of its peak before sample 940, and there is a hard edge at 960. Sounds that loop
start at sample 312 instead (6.5 ms, the codec's own delay): the median of 80 is silent up to there and at full level
after it. (Until 2026-12-23 `sabs.py` kept the lead-in and lost as much of the end.)

The id is `v = 5381; for each byte c: v = c + 65599 * v` over the lower-case file name with its `.all`, 0 becoming 1.

## Where a bank is

Three places. `.sabs` files are the streamed ones. The **always-loaded** sounds are a whole `.sabs` bank inside the
zone's own stream: `common_mp.ff` with its patch carries one of 170,038,656 bytes with 14,763 sounds, `common_sp.ff`
one of 13,976. **Per weapon** (and vehicle) banks are items of the `.xpak` packs: the zone's `streamkey` asset
`<bank>_all_loaded` has the pack key at +0x08 and the decoded size at +0x38, and the item is a `.sabs` bank. Weapons
share files, so a file whose own weapon's bank is missing is often in another's.

## Aliases (soundbank asset, 0x200 bytes; loader 142EB6360)

+0x20 u64 count, +0x28 array of 0x20-byte **alias lists** (142E68EC0): `{name, u32 hash, entries, u32 count}`.
Each **entry** (0x20, 142E68C50): `{file name, u32 sound id (+0x08), u32 (+0x0C), record (+0x10), params (+0x18)}`;
the record is 0x28 bytes of names (142E69120: strings at +0x00, +0x08, +0x18, +0x20; the one at +0x08 is the
**secondary alias**, played with this one).

The params (0xB0 bytes) are the Xbox One PDB's `SndAlias` from its `contextType` (+0x2C) on, in the same order and
spacing. The values fit (volumes below 1, pitches about 1, distances rising, curve ids found in the bank):

| Off | Field |
|---|---|
| +0x00 | u32 context type, value, second type, second value. Down the sights: 669628331 = 1512767044; indoors: 1960028871 = 3914671733; value 0 is the other case |
| +0x10 | u32 duck |
| +0x20 | float volume, least and most (linear) |
| +0x28 | i32 volume group (62 to 67 for the M4's shots, 18 for its handling); the groups' own levels are in `SndGlobals`, whose zone was *not found* in the uploaded archives |
| +0x2C | float pitch, least and most |
| +0x34 | float donut fade end; float full volume up to (+0x38), silent from (+0x3C), inches |
| +0x44 | i32 flags |
| +0x54 | u32 start delay, least and most, ms |
| +0x5C | u32 falloff curve, then low-pass, high-pass and reverb send curves |
| +0x78 | u32 speaker map |
| +0x7C | float reverb multiplier |

Curves are in the bank asset (falloffs: count +0x190, array +0x198; low-pass, high-pass and reverb after them), 0xC8
bytes each: name[64], u32 id, i32 count, up to 16 points of (share of the way from full to silent, gain), joined by
straight lines (SND_GetSndCurveValue).

## What a weapon plays

`sfxpkg` assets are the PDB's `WeaponSFXPackage` (every field read here is at its offset there). `SND_PlayWeaponSound` (142735500):

- The holder's shot is multiplied by the package's volume for the first, second and third shot of a burst (M4: 1.995,
  1.585, 1.259); the first shot plays its own alias, which chains to the ordinary one: click, bang, bolt, low thump.
- Anyone else's shot is one alias by distance: the plain one, then `_med`, `_far` and `_dist` from the package's
  ranges (M4: 1200, 2400 and 4000 inches; suppressed 1100 and 2200). It is delayed by distance over the speed of sound
  of the weapon's whizby class.
- The air of the place (`_atmo`) is added for the holder and at close range; the other ranges chain to theirs. Echoes
  off nearby walls follow (`SND_WeapReflectPlay…`, aliases `wex_<class>_<place>_<range>_<side>`), *not read further*.

Measured on `mp_t_gun_course.all`: 894 aliases with 17,078 entries naming 2,470 distinct sound ids. **All 705 ids
of `mp_t_gun_course.sabs` are among them** (2,282 entries); the rest are in the common and language banks
(`englisheng_mp_t_gun_course.sabs` and others not uploaded yet). File names look like
`ambient\amb_mp_quarry_interior_lr.SL.75.36000.all`. `tools/assets/sabs.py` `read_aliases` reads them.
