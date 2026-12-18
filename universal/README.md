# Vice Phone Universal · 0.4.6-dev.1

A browser companion for GTA VI Series 1.0.2.1. Use a phone or tablet on the same trusted home network as your PC. This is a separate preview edition. It uses plain HTTP and WebSocket on TCP 17890 by default.

## Install on the PC

1. Close the game. Choose a separate mod profile for Universal if you also use Vice Phone for Android. Load one edition at a time.
2. Copy the contents of `mods` into your launcher's active mod directory. Keep `VicePhone.asi` beside the `VicePhone` directory. Always upgrade the plugin and Bridge.exe together.
3. For standalone ViceHook, copy `dependency/ViceHook.dll` next to `VicePhone.asi` if needed. Skip this step if your loader already supplies ViceHook. The included standalone version is 0.13.0.
4. Launch the game and press **Alt + Home**. Scan the QR using your phone's camera. The QR contains only the address.

## Pair your phone

1. To keep an icon on iPhone, open the address in Safari, tap **Share → Add to Home Screen**, then open the new icon. Other browsers may offer a shortcut in their menu. You can also stay in the browser.
2. Enter the eight digits shown in the game and tap **Connect**. Pair **after** opening the shortcut because it may use separate storage.
3. Keep **Remember this browser** checked to reconnect on future launches. Start the game before opening the shortcut. If the PC address changes, pair again and replace the shortcut.

**Alt + Home** starts or stops the bridge. **Alt + Shift + Home** stops it and revokes the paired browser. Press **Alt + Home** again to show a fresh code. Use this sequence to switch browsers. Codes expire in two minutes and lock after five failed attempts.

## Use it

- Tap an app to control the corresponding screen in the game. Use **Back** to leave one menu level. If live selection is unavailable, use **Match PC** and tap the highlighted app.
- Open **Camera → Touch camera**. Aim by dragging, hold zoom and tap the shutter. Frame the shot on your PC. Photos stay in the game.
- Drive shows speed and trip distance. Navigate shows the direction and straight-line distance to your waypoint. Call controls depend on game feedback.

Keep the browser in front. The shortcut needs a running game. Background notifications, automatic lock and unlock, gyro, the private message reader and video preview are outside this edition. The game controls still open WhatUp and Reminders on the PC.

## GitHub web updates

Open **Options → Updates**. Release is the default. Dev also accepts GitHub prereleases. Off stops checks. While paired, the PC bridge checks GitHub when it starts and every six hours. **Check now** requests a fresh check. If an update is ready, tap **Reload updated interface** or reopen the page. A failed check leaves the bundled or previously verified version available.

Only the browser interface updates automatically. The PC executable and plugin still ship together in the ZIP. GitHub downloads use the PC's outbound HTTPS connection. Your local phone connection remains HTTP. No web server certificate or additional inbound port is required.

For maintainers, use matching semantic versions in Cargo.toml, Cargo.lock and the webVersion label in web/index.html. Run `tools/sign-web` with the original private Ed25519 key named by VP_WEB_SIGNING_KEY. Upload the resulting `VicePhone-<version>-universal.web` to a matching GitHub release tagged `v<version>` or `universal-v<version>`. Only the verification key belongs in source. The bridge accepts signed protocol 1 web assets. It rejects incompatible or modified bundles.

## Network and privacy

Use only a trusted LAN. Traffic, including the browser key, is unencrypted. Anyone who can intercept that traffic could see telemetry or reuse the key. Never expose the port to the internet or share Universal.key. Revoking on the PC invalidates the key. Forgetting the browser clears its own copy only.

If the QR uses the wrong network adapter, set Bind in VicePhone/VicePhone.ini to the PC's private IPv4 address. If the overlay is hidden, PairPage=1 creates a temporary Pair.html beside the bridge. Keep that folder private.

## Source and license

GPL-3.0-only. See LICENSE and NOTICE.md. The ZIP includes the complete companion source in `source/`. On Linux use the pinned Rust toolchain, MinGW-w64 C++20, clang-cl, llvm-lib, lld-link and an xwin SDK. Use the `universal/` directory in Git, or `source/` from the ZIP. In a Git checkout set VICEHOOK_SDK to the extracted ViceHook 0.13.0 SDK directory containing inc/ and lib/. Run `cargo fetch --locked` once, set XWIN_SDK to the directory containing crt/ and sdk/, then run `bash tools/build-reader`. The output is in target/package/mods/. For loopback tests run `cargo test --locked` and `cargo build --locked`, then `python tests/web.py` with Playwright and Chrome.
