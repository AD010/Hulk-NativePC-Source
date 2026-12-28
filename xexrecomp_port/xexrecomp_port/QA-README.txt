The Incredible Hulk — XEXRecomp compile QA, NOT A VERIFIED PLAYABLE RELEASE
===========================================================
Use a separate writable folder. Do not overwrite your last NativePC build.
Put your own extracted USA game (default.xex and its original data folders)
in assets/. Do not add a TU package; the current instruction hooks already
implement the four selected USA gameplay corrections.
Required default.xex SHA-256:
346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0

Start incredible_hulk.exe. On first start the included XEXRecomp compiler builds the title code DLL from your own USA default.xex. This is PPC-to-native recompilation with the Xbox 360 kernel/XAM/XDK compatibility runtime; it is not the independent NativePC engine.
Do not delete compiler/ until first-launch compilation has finished.
This package was built for compilation QA, not certified by a GPU test or a gameplay playthrough.
If the original game menu appears, check its animation and start a game.
Use F10 to inspect the upstream runtime settings. The original PC-style EoR
menu and full mouse/keyboard migration have not been certified in this build.
If it fails, retain logs/ (including compile.log), crash information and
QA-MANIFEST.json. Do not overwrite your existing saves or report a successful
gameplay test based solely on the first-launch compiler window.
