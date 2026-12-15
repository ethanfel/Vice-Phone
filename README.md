![Vice Phone for GTA VI on Vodka. The Android launcher and Snapmatic controls.](docs/cover.png)

# Vice Phone

Use your Android phone to control the in-game phone in GTA VI. Open apps, switch tabs and take photos. Check your speed and the direction of your waypoint on the same device. The game screen, messages and call audio stay on your PC.

**[Download the mod and Android app](https://github.com/ethanfel/Vice-Phone/releases/download/v0.3.3/VicePhone-0.3.3.zip)** · [APK only](https://github.com/ethanfel/Vice-Phone/releases/download/v0.3.3/VicePhone-0.3.3.apk) · [All releases](https://github.com/ethanfel/Vice-Phone/releases)

**Requirements** — Vodka with mods enabled, GTA VI Series build 1.0.2.1, and Android 8 or newer with a current WebView. Tested on Linux with GE-Proton 11-17. ViceHook 0.9.0 is included. TrueKeys is optional.

## Install and pair

1. **On your PC**, close the game and unzip the download. Copy the contents of `mods` into the `mods` folder next to the `vodka.exe` you launch. If your launcher sets `LARP_MODS_DIR`, use that folder instead.
2. **If you don't have ViceHook**, copy `dependency/ViceHook.dll` into that same folder, alongside `VicePhone.asi`. Keep the `VicePhone` subfolder intact.
3. **On Android**, install the APK from the ZIP's `android` folder. Connect both devices to the same trusted home network.
4. **In the game**, press **Alt + Home**. Open Vice Phone on Android, tap **Scan PC code** and scan the QR code. Allow camera and local network access when prompted.

Next time, open the app and start the game in either order. They reconnect automatically.

## Try it

Tap **Camera**, then **Shutter**. In other apps, swipe the pad to move, tap **OK** to select and use **Back** to return. If the wrong icon opens, return to the in-game grid, tap **Match PC**, then tap the highlighted icon.

Menu sync and answering calls are experimental. For setup help, updates and the browser option, see the [user guide](docs/guide.md).

[Build from source](BUILD.md) · [GPL 3.0 only](LICENSE) · [Third-party notices](NOTICE.md)
