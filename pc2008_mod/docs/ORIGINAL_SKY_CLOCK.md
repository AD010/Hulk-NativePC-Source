# Original PC EISkyManager time-of-day investigation and experimental hook

Original owner HULK.EXE SHA-256 6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233,
PE32 image base 0x400000. GNU objdump disassembly and original object archives
rechecked 2026-12-03. No original game bytes are bundled.

The original EISkyManager is allocated at size 0x1a0. Its constructor
0x497600 installs vtable 0x7dc5b4 and writes the singleton 0x86ff50;
destructor 0x497410 clears that singleton if it is the owner.
Its scheduled update is 0x497830, vtable slot +0x84 at 0x7dc638.
Original dispatcher 0x599bb3 checks flags and compares the object frame
stamp +0x94 with global 0x877ac8 before invoking 0x584b80 at 0x599c3b.
That routine calls the virtual update (return 0x584ba2) or tail jumps
(return 0x599c40). Direct script callbacks also use the vtable, so
the optional hook adds behavior only for these original dispatch paths.

Time is seconds of a day at +0xa8, default 46800 (13:00).
The hours setter 0x4974c0 converts by 3600, maps a special 23.01 input
to 13.0, sets +0xca and +0xcb, and sets global dirty byte 0x8503e0.
The seconds setter 0x497530 changes +0xa8 and +0xca only.
The update exits when dirty is clear and clears it before doing work.
It clamps/wraps by 86400, computes an hour with integer division,
selects daylight with original 4.5 and 19.5 thresholds, normalizes
by 86400 and samples the original sky/sun/irradiance/FX data.
Do not reproduce those render calculations in the ASI.

Original command table at 0x8503e8 names SetTimeIncrementRate_f,
handler 0x4987b0 stores +0xa4 (constructor default 12).
No use of that rate is established in 0x497830. Do not assume its units.
BlendTimeOfDay_ff table entry 0x850424 points to 0x498830;
validated hour [0,24) converts to seconds +0x18c; positive duration
sets remaining +0x184, duration +0x188 and starting time +0x190.
The callback does not set the global dirty byte. Native transition
0x497550 subtracts original simulation delta 0x85abf4 and invokes
the original interpolation, updating +0xa8 and +0xca.
The existing dirty gate can prevent continued progress; the optional
repair rearms only a valid pending transition on a scheduled dispatch.
The actual frequency of updates and the effect in a live game still
need verification. The original callbacks and mission setters remain.

Both original Objects archives contain skymanager ID 0xff0a24d7,
PC 4714 bytes and Xbox 4973 bytes. Both name sunlight, SkyDomeDynamic,
SkyIrradiance_1, FXData_Day, FXData_Night, fog and exposure fields.
This does not establish parity of their payloads or render passes.
Prior witness of Xbox-only StarModel remains separate.

Two independently disabled settings in the existing ASI:
- ExperimentalRepairTimeOfDayBlend=1: use native pending interpolation.
- ExperimentalDayNightCycleMinutes=5..180: optional experimental continuous
  cycle using simulation delta and the original seconds setter when no
  native hold, map-FX override or transition owns the clock. 0 preserves
  authored mission time. This is a new optional behavior, not a claim
  to have recovered the Xbox free-running rate semantics.
The hook requires exact executable identity, fixed base, verified code
signatures, atomic ownership of the original vtable slot, live singleton,
and loaded sun/sky/irradiance/day/night references. No timer thread, no
new sky manager, no new rendering pass, no changes to EXE on disk.

Portable policy regression compiled and executed with GCC C++17 and
ASan/UBSan; 18 assertions including midnight wrap, holds, invalid data,
and pending transitions. Windows ASI compile and live-game validation
remain required. No claim of complete Xbox sky, stars or shadows.
