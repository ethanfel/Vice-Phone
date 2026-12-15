# Vice Phone with VISE · 0.4.0-rc.2

Experimental Windows x64 build for Series 1.0.2.1, including Proton. The plugin also runs under standalone ViceHook 0.9.0. Use only one loader at a time.

## Install on VISE 0.6.0

1. Close the game. Install the [VISE Windows runner](https://github.com/letilav0/VISE/releases/tag/v0.6.0) using its instructions.
2. Keep VISE’s own `ViceHook.dll` beside `vise_core.dll`. Skip the optional DLL under `dependency` in the Vice Phone ZIP. Move any existing standalone Vice Phone installation out of the active mods directory first.
3. Copy `mods/VicePhone.asi` and the complete `mods/VicePhone` directory into VISE’s `plugins` directory. When updating, preserve your private `Paired.key` and `VicePhone.ini`.
4. Install the matching Android APK. Start the game, then use **Alt + Home** to pair if needed.

```text
VISE runner directory/
├── xinput1_4.dll
├── vise_core.dll
├── ViceHook.dll
└── plugins/
    ├── VicePhone.asi
    └── VicePhone/
        ├── Bridge.exe
        └── VicePhone.ini
```

Open **Options → Phone feedback**. Stock VISE can provide home registration and call-screen status. Android can alert on a pending call and send Answer. Outgoing calls can also trigger a ring. The game decides whether to accept the input. No caller name, message contents or audio are transferred.

## Optional grid preview

A separate core patch adds a read-only grid snapshot. Stock VISE 0.6.0 lacks this API. With the patch, opening the in-game grid shows **Live selection**. The companion follows the highlight, shows unread dots and disables locked tiles. Each directional step waits for confirmation. A shortcut stops if it loses the selection.

The first live grid uses your saved layout as a starting point. Check names under **Options → Game app layout**. A new ID gets a generic label until you choose a profile. The companion handles one page of up to 16 distinct tiles with four columns. Duplicate identifiers and ambiguous focus can prevent matching. Turn off **Use live selection** to use the manual layout. Back sends one input and waits for the grid or phone closure. The game supplies no confirmed active app ID in this build.

## Build the optional core

From a clean checkout of [VISE 0.6.0](https://github.com/letilav0/VISE/tree/v0.6.0), use a Windows x64 C++20 toolchain. Copy `integrations/vise/phone-grid.patch` from the Vice Phone source to that checkout.

```sh
git apply --check phone-grid.patch
git apply phone-grid.patch
cmake -S . -B build-phone -A x64 -DVISE_BUILD_HOSTS=ON -DVISE_BUILD_CORE=ON -DVISE_BUILD_ADAPTERS=ON -DVISE_BUILD_MENU_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build-phone --config Release --target vise_core_dll vise_game_ui_tests
ctest --test-dir build-phone -C Release -R "^vise[.]offline[.]core[.]game_ui$" --no-tests=error --output-on-failure
```

Use a separate test installation with the matching runner files. Put the rebuilt `vise_core.dll` in that installation only. Restore the original core to return to stock VISE support. A newer release needs its own ABI check.

The offline tests use synthetic game objects. Real calls, input timing and menu transitions still require gameplay testing.
