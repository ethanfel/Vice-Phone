![Vice Phone for GTA VI. The Android launcher and Snapmatic controls.](docs/cover.png)

# Vice Phone

Use your Android phone to control the in-game phone in GTA VI. Open apps, switch tabs and take photos. Check your speed and the direction of your waypoint on the same device. The game screen, messages and call audio stay on your PC.

> **Work in progress (WIP)**
>
> The stable version includes 10 app shortcuts and a separate Reminders button. It can't detect newly unlocked apps. Add missing shortcuts in **Options → Game app layout → Add app**. Menu sync and answering calls can be unreliable.

**0.4.0-rc.2 · Preview** — [PC + Android ZIP](https://github.com/ethanfel/Vice-Phone/releases/download/v0.4.0-rc.2/VicePhone-0.4.0-rc.2.zip) · [APK only](https://github.com/ethanfel/Vice-Phone/releases/download/v0.4.0-rc.2/VicePhone-0.4.0-rc.2.apk) · [Checksums](https://github.com/ethanfel/Vice-Phone/releases/download/v0.4.0-rc.2/SHA256SUMS) · [Release notes](https://github.com/ethanfel/Vice-Phone/releases/tag/v0.4.0-rc.2)

**0.3.3 · Stable** — [PC + Android ZIP](https://github.com/ethanfel/Vice-Phone/releases/download/v0.3.3/VicePhone-0.3.3.zip) · [APK only](https://github.com/ethanfel/Vice-Phone/releases/download/v0.3.3/VicePhone-0.3.3.apk) · [All releases](https://github.com/ethanfel/Vice-Phone/releases)

In the preview, **Back** closes one submenu at a time. For example, leaving Snapmatic Options keeps the camera controls on Android. If the game is back on the app grid and the controls are still visible, tap **Show apps here**.

**Upgrading?** Close the game, replace `VicePhone.asi` and `VicePhone/Bridge.exe` together, and install the matching APK over the existing app. Keep `VicePhone.ini` and `Paired.key`.

**Using VISE 0.6.0?** Choose the preview and follow the [VISE installation steps](docs/vise.md). Keep VISE’s own compatibility DLL. The steps below are for standalone ViceHook.

**Requirements for standalone installations** — GTA VI Series build 1.0.2.1, a launcher that loads ViceHook 0.9.0 (included), and Android 8 or newer with a current WebView. Tested on Linux with GE-Proton 11-17. TrueKeys is optional.

## Install and pair

1. **On your PC**, close the game and unzip the download. Copy the contents of `mods` into your launcher's active [mods folder](docs/guide.md#check-the-pc-installation).
2. **If you don't have ViceHook**, copy `dependency/ViceHook.dll` into that same folder, alongside `VicePhone.asi`. Keep the `VicePhone` subfolder intact.
3. **On Android**, install the APK from the ZIP's `android` folder. Connect both devices to the same trusted home network.
4. **In the game**, press **Alt + Home**. Open Vice Phone on Android, tap **Scan PC code** and scan the QR code. Allow camera and local network access when prompted.

Next time, open the app and start the game in either order. They reconnect automatically.

## Try it

Tap **Camera**, then **Shutter**. In other apps, swipe the pad to move, tap **OK** to select and use **Back** to return. If the wrong icon opens, return to the in-game grid, tap **Match PC**, then tap the highlighted icon.

For [app shortcuts](docs/guide.md#app-shortcuts), updates, troubleshooting and the browser option, see the [user guide](docs/guide.md).

[Build from source](BUILD.md) · [GPL 3.0 only](LICENSE) · [Third-party notices](NOTICE.md)
