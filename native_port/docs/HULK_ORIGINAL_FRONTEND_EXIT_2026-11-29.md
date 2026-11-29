# Original frontend Exit to Windows source witness — 2026-11-29

Original user-supplied archives inspected locally (no asset bytes committed):

- Xbox OBJECTS.ARC SHA256 35c9a1d502f62a0fd4e3ef73da204195ead4598f132f21763f66d168d7801815, script name at 0x5de3ba.
- PC-low OBJECTS(2).ARC SHA256 2d080575a4608f6ebf0fb04f1005a3f8b2ec96233fb4cb6e5e790af7d0d4f7b5, script at 0x229892.
- Retail HULK.EXE SHA256 6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233, native registration string QuitGame_PCLOW_z and registered x86 function at VA 0x4d9d50; this calls a dialog routine at 0x4ddc10 with a separate callback at 0x4d8f40. These are PC x86 addresses, NEVER Xbox PPC hooks.

Both object scripts have SinglePlayer state key 0x1697a118 and identical method footer identifiers: StateEnter b519fdd6, StateExit b138b5c5, Select fdd0ba95, Previous 186acb19, Next 2e7a1b31. The PC script has an additional QuitGame_z at 0x22a854 (27-byte payload, footer 5bc5b62b); the Xbox script does not. The footer IDs are not the method-name CRCs. The existing hook dispatcher still requires the live original USA method lookup and verified code pins. If retail events use a different context alias, the new path stays inactive rather than guessing.

Xbox frontend object metadata contains BackText and AcceptText, and AnimTextTitle, OnlineChoice, ExtrasChoice, SettingsChoice. The runtime requires exact original child identities and text types, owner lifetime and the existing authenticated UTF-16 setter. Exit is displayed in the stock BackText area, with the existing AcceptText area showing confirmation; no host overlay or synthetic guest object is allocated. The extra logical selection is available from the outer choices when the selector visibility census confirms the boundary. Escape, Y/N, confirmation arrows and mouse buttons in the confirmation are direct keyboard/mouse shortcuts on the UI-owning input thread. This does not implement pointer hit-testing or a new independently positioned row. Windows game compile and visual/real input validation remain required.
