![Vice Phone on Android](docs/cover.png)

# Vice Phone · Development preview

Use your phone as a companion to GTA VI Series 1.0.2.1. Open in-game apps, control the camera, track a waypoint and check your speed. This build is a work in progress.

**[Android preview 0.4.6-dev.7](https://github.com/ethanfel/Vice-Phone/releases/tag/v0.4.6-dev.7)** · [Stable 0.4.1](https://github.com/ethanfel/Vice-Phone/releases/tag/v0.4.1)

Choose one PC edition per mod profile. Both use the same local port.

| Edition | Download | What you get |
|---|---|---|
| Android 8+ | [PC + APK](https://github.com/ethanfel/Vice-Phone/releases/download/v0.4.6-dev.7/VicePhone-0.4.6-dev.7.zip) | Notifications, lock and app sync, touch and gyro camera controls, optional Linux preview |
| Universal | [PC + web app 0.4.6-dev.1](https://github.com/ethanfel/Vice-Phone/releases/download/v0.4.6-dev.1/VicePhone-0.4.6-dev.1-universal.zip) | iPhone, Android and desktop browsers, Home Screen shortcut, touch camera, navigation and driving dashboard |

## Install

1. Close the game. Copy the contents of the chosen ZIP’s `mods` directory to your launcher's active [mod folder](docs/guide.md#check-the-pc-installation). Update the plugin and bridge together. Keep your existing INI and pairing files.
2. For standalone ViceHook, use the included `dependency/ViceHook.dll` 0.13.0 if needed. If you use [VISE 0.7.1](docs/vise.md), keep its own DLL.
3. Start the game and press **Alt + Home**. Keep the PC and phone on the same trusted home network.

**Android** · Install the [signed APK](https://github.com/ethanfel/Vice-Phone/releases/download/v0.4.6-dev.7/VicePhone-0.4.6-dev.7.apk). In Vice Phone, tap **Scan PC code**. If the PC is already paired, open the app to reconnect.

**Universal** · Scan the QR using your phone camera. On iPhone, open in Safari and use **Share → Add to Home Screen**. Open the shortcut before entering the eight-digit code. Universal uses unencrypted local HTTP. [Universal setup](universal/README.md)

## WhatUp sync

With the experimental Android reader and local catalogs, tap a conversation to open it in the game. Vice Phone checks the highlighted conversation before each input. If it cannot confirm the selection, use **Game controls**. To follow notification taps, enable **Follow app switches** and live grid sync. The catalogs are outside the download.

## Updates

Choose **GitHub updates** on Android’s pairing screen or in **Options**. On Universal, open **Options → Updates**. **Release** is the default. **Dev** also follows prereleases. **Off** disables checks. Switching back to Release on Android waits for a newer stable build.

Android verifies the downloaded APK and asks for installation approval. Universal checks signed interface updates on the PC and applies them when the page reopens. The PC plugin and bridge are updated manually. The standalone `.web` file is for the updater.

## Preview limits

- Live app selection and call detection depend on game feedback. Outgoing calls may trigger a ring. Use **Match PC** if selection drifts.
- The experimental Android WhatUp and Reminders reader requires private local catalogs. This download contains neither game text nor a catalog generator. In-game controls work without catalogs.
- Live camera preview requires the optional [Linux window capture helper](docs/guide.md#camera). Use the game display for framing on other setups.

[Controls and troubleshooting](docs/guide.md) · [Build from source](BUILD.md) · [GPL-3.0-only](LICENSE) · [Credits and third-party notices](NOTICE.md)
