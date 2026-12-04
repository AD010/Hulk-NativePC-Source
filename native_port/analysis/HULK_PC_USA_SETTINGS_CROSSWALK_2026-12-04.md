# Original EoR settings: PC/USA script registration crosswalk

Source identities are those recorded in HULK_PC_USA_SAVE_SERIALIZER_2026-12-04.md.
The recovered USA mapped SHA-256 was independently reproduced. Only derived
addresses and semantic observations are recorded; no private executable or save
bytes are included.

| Original VM operation | PC descriptor | PC body | USA descriptor | USA veneer | USA body | Serialized field |
|---|---|---|---|---|---|---|
| Options_GetVibration_z | 8531f8 | 4d88c0 | 82e1c480 | 8218cb50 | 82338a58 | +4 byte |
| Options_SetVibration_b | 85320c | 4d97c0 | 82e1c494 | 8213fd10 | 82339a58 | +4 byte |
| GetCameraHorizontalDeadZone_z | 853270 | 4d88e0 | 82e1c4a8 | 821332b0 | 82338a78 | +20 float |
| SetCameraHorizontalDeadZone_i | 853284 | 4d9860 | 82e1c4bc | 82166760 | 82339b28 | +20 float |
| GetCameraVerticalDeadZone_z | 853298 | 4d8910 | 82e1c4d0 | 8211cf70 | 82338ab0 | +16 float |
| SetCameraVerticalDeadZone_i | 8532ac | 4d98c0 | 82e1c4e4 | 82128d90 | 82339ba0 | +16 float |

All addresses are preferred VAs, hexadecimal. The PC setters clamp signed
integer arguments to 1..100 and store the scaled float; the USA setters
show the same signed clamp and float store at the corresponding offset.
The USA getter uses fmadds and fctiwz (100*x+0.5), unlike the PC x87 path.
The vibration setter also modifies live rumble ownership; the typed codec
does not replace that side-effectful original method.

The same 36-byte block now has eleven typed parameters. Bytes +3 and +5..+7
remain opaque. The block begins after the first two known indexed tables.
No inference of campaign state, platform object references or autosave state
is made from these four opaque bytes.

Native C++ block tests passed GCC and Clang ASan/UBSan. The two private
original saves were checked against their stored CRC, decoded, updated
with their unchanged eleven typed values, and compared byte for byte.
Their typed values were also transferred in memory in both byte orders;
all bytes outside the eleven fields remained unchanged. The private
test did not publish or overwrite either original save. The existing
enclosing codec owns CRC regeneration and header/schema authentication.

This change reconstructs settings storage, not the original camera input
algorithm, rumble implementation, full native menus, or campaign conversion.
No Windows gameplay run or complete PPC removal is claimed.
