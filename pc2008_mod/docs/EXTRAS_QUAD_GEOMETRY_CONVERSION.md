# Matched Extras geometry conversion — original PC mod, 2026-12-01

Private source audit on the actual pinned four input files. Original PC
HULK.EXE SHA-256 independently matched the specified 2008 executable.
Of 1,197 shared Models IDs, 153 Extras records passed the exact single
surface, vertex declaration, ordered rectangle topology, texture ID
and duplicated bounding-box contract in stage_pc_quad_models.py.
138 already have the same geometry; 15 comic-screen candidates differ.
The actual converter ran on all 153, produced 15 private PC records
(7,200 bytes total), preserved every byte outside the four XYZ vectors
and three matching bounds records, and was idempotent. CLI export and
manifest SHA-256 validation passed for all 15. No proprietary payloads
committed.

Invoke stage_pc_quad_models.py with the four pinned source paths,
--out a new directory outside the repository, and repeat --model for
each explicitly selected shared ID. It writes a world.json compatible
with the existing build_hulk_pc_bridge.py --pc-data world route.
The candidate IDs are:
0x23a72f36 0x24caeb2f 0x2a11631d 0x3abc1e77 0x3dd1da6e
0x4ad6eaf8 0x4dbb2ee1 0x54a01fa0 0x5d16538b 0xa4d88bd4
0xbaae7e8c 0xbdc3ba95 0xcac48a03 0xcda94e1a 0xd3dfbb42.

This transfers only source geometry, not Xbox material/render-state
semantics or UV encodings. In particular comic previews can have
different PC artwork and camera composition, so these candidates
are NOT installed by default and require paired artwork and visual
validation. It does not fix the main/pause HUD or transfer world
meshes, animations, physics, or lighting. No runtime validation,
Windows build, or release is implied by this offline result.
