# Weapon attachments (`WeaponAttachment`)

Read from the 705 attachment records of the campaign zone `embassy` (1.63), against the Xbox One PDB's struct. How each
offset was settled: the PDB's order, and values that only make sense one way (a scope's field of view, a long
magazine's rounds). Nothing here is traced to a function of the executable yet, so treat it as *measured*, not proven.
Forge reads attachments through these offsets (Rust-test, `dev_assets/presentation/weapons/m4a1`).

Script-string indexes in these records are one more than the string's place in the zone's list.

| Offset | Type | Meaning |
|---|---|---|
| +0x50 | u32 | number of models |
| +0x58 | ptr | world models |
| +0x60 | ptr | view models |
| +0x68 | {string, count} | the point it attaches at, and how many tags it hides |
| +0x70 | ptr | tags it hides |
| +0x88, +0x90 | count, ptr | tags it shows |
| +0x98 | ptr | reticles |
| +0xF8 | ptr | sight |
| +0x110 | ptr | add-ons |
| +0x148 | ptr | ammunition: most, at the start, in a magazine |
| +0x160 | ptr | aim-down-sights settings |
| +0x168 | ptr | the main ones |
| +0x2BC, +0x2C0 | f32 | muzzle velocity and range, *which is which is not known* |
| +0x32C | f32 | idle sway from the hip |
| +0x330, +0x334 | f32 | idle sway aimed |
| +0x338 | f32 | aim speed (`adsSettingsScale`) |
| +0x348 | f32 | hip spread (`hipSpreadScale`) |
| +0x350, +0x354 | f32 | gun kick |
| +0x364, +0x368 | f32 | view kick |
| +0x37C to +0x384 | f32 | sway |

From `dynamicAttachmentType` on, pointers are 0x10 later than in the PDB and scalars 0x60 later. The movement scale
follows the ammunition pointer.

A sight's zoom settings hold two fields of view: the scene's (30 through the 4x, 40 through the hybrid) and the
weapon's (26 / 33 to 36 / 45). A reticle is drawn 50 inches ahead of its tag, so it stays on the target as the head moves.

Hands: a grip's `pose_*` clip is **additive** to the hold (plain `pose` is no change at all). Read as a whole pose it
moves the hand 0.85 m.
