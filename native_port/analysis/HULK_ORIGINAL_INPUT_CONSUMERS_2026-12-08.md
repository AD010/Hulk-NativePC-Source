# Original USA input consumers, Run 396 follow-up

Authenticated mapped USA image SHA256 aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
Direct call sites of 828AA818: 8265E3A4, 82678E54, 8267929C.
8265E370 reads button bits at object+252 and four signed stick words.
82679278 reads buttons at stack+116 and triggers at +118/+119, as well as axes.
82678E30 reads only stack+120/122/124/126 and writes four axis floats.
It does not consume the button or trigger bytes. Its whole 0x210-byte
body is pinned by FNV1a64 c59c1ec762745d33. The exact LR 82678E58
and live body check are required before bypassing menu/pause consumption.

The production Win32 input hook no longer drains pending discrete events
or advances the frontend VM on the analog-only poll. Its normal analog
state remains available. The game-facing button wire ABI is still
transitional; no claim that all native action consumers are ported.
Actual private body and 4224 one-bit mutations passed GCC and Clang
ASan/UBSan, plus other LR and failed reads. The helper's local git
blob is fb4258eddcafac98da021be5cec44329ef2ec9fb.
No private executable bytes committed. Full Windows/game QA pending.
