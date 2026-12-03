# Original sky animation track layout (2026-12-03)

Direct analysis of the original private HULK.EXE, PC and matching older-index
Xbox animation archives. Original ERAnim deserialization at 0x5e99bd, name
reader 0x6047e0, array reader 0x5f2f54, bit reader 0x5f2dad.
Track consumer 0x5a07f3 passes negated signed directory offsets to native
0x613ba0 and 0x614fb0. These are bit offsets, not byte offsets and not -v-1.

Both exact clips use 25 frame units, 30 track triplets, 95 identical constants
and identical typed tail values. 19 animated channels: 17 vector and 2
rotation. Vector header width 227 bits, rotation 35 bits; key stride
dtWidth + tangentWidth + 3*amplitudeWidth (+1 for rotation). Key count is
20 bits, widths are three five-bit fields. Every one of the 38 source
channel spans is exact, and every channel's positive frame deltas sum to 25.
PC uses 3-bit tangent and 10-bit amplitude fields; Xbox uses 6 and 14.
The candidate preserves source bit words and field widths rather than
resampling or changing lighting curves by hand.

| Measure | PC | Xbox |
|---|---:|---:|
| Record bytes | 2329 | 3409 |
| Compressed bits | 11646 | 20269 |
| Animated channels | 19 | 19 |
| Keys | 215 | 325 |

PC-native serialization candidate SHA256:
4fa55a2db01d047735d65be8548c59c553a518586165dbd743ca4d0cc864adca.
The exact original PC and Xbox clips independently roundtrip; the converted
clip roundtrips to the original Xbox bytes with the original name spelling.
The candidate's parsed channel headers and key durations are identical to
the Xbox source. This is not a full floating-point interpolation or pixel test.
The older Xbox index 46e6c6ec... matches ANIMATIO(1).ARC; USA index
ad22432b... does not. No arbitrary regional alias is accepted.

Actual corpus checks run locally (8 unittest cases): conversion/roundtrip,
wrong index, wrong ARC, wrong source hashes (both animation records and PC
skeleton), changed track offset, truncated tail, invalid first key duration,
wrong byte order. All passed. No proprietary record or archive in Git.
The PC skeleton resource 0x7e17163e (5547 bytes) has exact SHA256
b919e14e7d4ea828ccf3a2f265c8cb5b6a4261bb019a31a64e66feee48e0899b.
The only materialized SKELETON.ARC matches PC index and not the Xbox one.
Equal index lengths do not establish skeleton order. Until the Xbox
skeleton is compared and the game loader verified, the tool produces only
a private .pc_candidate, not a world manifest or runtime substitution.
No changes to ASI hook, release workflow, native_port or default settings.

Run pc2008_mod/tools/sky_animation_codec.py with original PC and Xbox
index/animation ARC paths and PC skeleton ARC path; --help lists options.
The output is an authenticated offline experiment, not a playable release.
