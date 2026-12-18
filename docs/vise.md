# Vice Phone on VISE 0.8.0

Android Dev uses VISE Core directly for the phone grid, call state, screen lifecycle and message service. VISE’s own `ViceHook.dll` handles script registration, game calls, keyboard input and drawing. The bundled Windows x64 runtime works with compatible Windows runners and is the edition to use under Proton. It does not target a native Linux executable.

## Install

1. Close the game and locate the runner EXE your launcher actually starts.
2. **Existing VISE 0.8** — Copy `VISE/plugins/VicePhone.asi` and `VISE/plugins/VicePhone/` into the existing `plugins/` folder. Preserve your INI, pairing and local data. Enable `enable_overlay = true` under `[vise]` in `vise.ini` for the pairing QR.
3. **Fresh install** — For a runner that loads XInput 1.4, copy the contents of the ZIP’s `VISE/` directory beside the runner EXE. Back up any existing DLLs before replacing them. If your launcher manages VISE, install [VISE 0.8.0](https://github.com/letilav0/VISE/releases/tag/v0.8.0) there and follow step 2.
4. **Proton** — Add `xinput1_4=n,b` to the launcher's Wine DLL overrides. Preserve existing entries, separated by semicolons. For Steam without existing overrides, use `WINEDLLOVERRIDES="xinput1_4=n,b" %command%`.
5. Start the game. Check `vise.log` for the loaded Vice Phone plugin. Press **Alt + Home** to pair a new device.

## Moving from standalone ViceHook

Back up the old mod folder. Disable the old loader for this launch profile and remove any duplicate Vice Phone entry from its active mod list. Keep the VISE copy of `ViceHook.dll` next to `vise_core.dll`. Other standalone mods may need their own migration.

Move your existing `VicePhone.ini`, `Paired.key` and any private WhatUp catalogs from the old `VicePhone/` folder to `plugins/VicePhone/`. Keep the new `Bridge.exe`. Do not share the pairing key. To roll back, restore the previous loader, plugin and bridge together.

The minimal runtime includes the Series 1.0.2.1 profiles and overlay. It omits VISE Menu, mouse and keyboard remapping, Kerosene and extra script hosts. The overlay has VISE’s Streamline recursion guards. These guards address a specific overlay problem and cannot prevent every GPU timeout.
