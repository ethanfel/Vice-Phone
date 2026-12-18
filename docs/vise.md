# Vice Phone with VISE 0.7.1

This integration is experimental. It targets the Windows x64 runner, including Proton, on Series 1.0.2.1.

1. Close the game. Set up [VISE 0.7.1](https://github.com/letilav0/VISE/releases/tag/v0.7.1) using its instructions.
2. Keep VISE’s own `ViceHook.dll` beside `vise_core.dll`. Skip the optional DLL under `dependency` in the Vice Phone ZIP. Load one Vice Phone edition through one loader at a time.
3. Copy `mods/VicePhone.asi` and the complete `mods/VicePhone` directory into VISE’s `plugins` directory. When updating, preserve your INI and private pairing files.
4. Start the game and follow [the pairing steps for your edition](../README.md#install).

The plugin checks the VISE Game UI table before it uses phone grid, call or menu feedback. If live selection is unavailable, use **Match PC**. The old 0.6.0 preview grid patch is incompatible with newer API layouts. Use an unmodified 0.7.1 installation.
