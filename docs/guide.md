# Vice Phone user guide

[Install and pair](../README.md) · [Releases](https://github.com/ethanfel/Vice-Phone/releases)

## Check the PC installation

Use the folder your launcher reads at startup. If ViceHook is installed, look for the folder containing `ViceHook.dll`. Otherwise check your launcher settings or the [ViceHook installation guide](https://github.com/0x000NULL/vicehook/blob/v0.13.0/README.md#other-layers). If your launcher sets `LARP_MODS_DIR`, use that path.

After copying the files, the folder should look like this.

```text
mods/
├── ViceHook.dll
├── VicePhone.asi
└── VicePhone/
    ├── Bridge.exe
    └── VicePhone.ini
```

The plugin loads the bridge automatically. Launch the game the way you normally do. The supported game build is Series 1.0.2.1 (1794606036). On Proton, make sure your launcher can access the mod folder.

**Updating the PC companion** — To update an older PC installation, close the game and replace `VicePhone.asi` and `VicePhone/Bridge.exe` together. Keep `VicePhone.ini` and `Paired.key`.

**Removing** — Close the game, delete `VicePhone.asi` and the `VicePhone` subfolder, then uninstall the Android app. Other plugins may still need ViceHook.

## Connection help

- **No QR code** — Wait until gameplay starts and press **Alt + Home**. On a French keyboard, Home may be labeled **Début** or **↖**. If already paired, the first press stops the bridge. Press again to show a new code. Check `ViceHook.log` for Vice Phone startup messages.
- **Overlay hidden** — Try borderless mode. Alternatively, set `PairPage=1` in `VicePhone.ini` and start pairing. Open `VicePhone/Pair.html` on your PC while the QR is visible. Keep the page private and remove it if a crash leaves it behind.
- **Waiting for your PC** — Check that the PC and phone can reach each other on the same network. Guest Wi-Fi can isolate devices. Allow incoming TCP port **17890** from your home network in the PC firewall. Keep the rule across restarts. Do not forward this port on your router. For multiple network adapters, change `Bind=auto` to the PC's home network IPv4 address and restart the bridge.
- **Browser access** — Scan the PC code with the regular camera app and open the link in a modern browser. This temporary session uses plain HTTP and WebSocket traffic. The Android app supports saved pairing, encrypted messages and notifications.
- **Disconnect** in Options stops the Android connection and keeps the pairing. Tap **Reconnect** to resume. **Alt + Home** switches the bridge off for the current game session. Set `AutoStart=0` for manual startup each time.
- **Lost phone** — Press **Alt + Shift + Home** in the game to forget the saved phone. On Android, **Forget PC** removes the saved pairing from the disconnected screen.

One device or tab can connect at a time. Pairing another Android device replaces the previous pairing. Keep the QR, its link and `Paired.key` private. QR codes expire after two minutes without a client.

## App shortcuts

The default grid has 10 shortcuts, in this order.

| First | Second | Third | Fourth |
|---|---|---|---|
| WhatUp | Contacts | Camera | Fitness |
| Gallery | Snapmatic | News | Weather |
| WAiNK | Settings | | |

**Reminders** has its own button above the grid. The PC runs the apps. Vice Phone sends controls and cannot read which apps you have unlocked.

If you see another app in the game, such as RydeMe or BuckMe, open **Options → Game app layout → Add app**. Leave the control profile on **App** for the standard directional pad, name the shortcut and use **↑** to move it to the same position as on the PC. You can have up to 16 shortcuts. A custom shortcut uses the selected controls and does not add a new app to the game.

## Phone controls

In Vice Phone for Android, **Options → Game phone** has two switches. Both start on.

- **Follow lock and unlock** puts the game phone away when you lock Android and opens it when you unlock into Vice Phone. Unlocking into another app has no effect.
- **Follow app switches** opens the game phone when you bring Vice Phone to the front and puts it away when you leave. Turn this off for lock and unlock only.

Turn off both switches for manual control. If the phone stays closed after a slow first connection, tap **Open phone** once the game is ready.

Automatic closing applies to phones opened through Vice Phone. From inside an app, the companion can return one level and wait for confirmation of the app grid before closing. A deeper submenu may stay open. Automatic inputs stop if the game loses focus, controls are off or a call is detected. Standalone ViceHook cannot reliably detect calls.

Keep the game focused. Open shortcuts from a closed phone or the in-game app grid. A shortcut waits for the opening animation and moves to the icon one input at a time. **Cancel** stops the sequence.

| Control | Action |
|---|---|
| Direction pad | Tap or swipe to navigate. |
| OK | Confirm or open the highlighted item, including a Snapmatic video. |
| Tabs | Switch sections within an app. |
| Options / Extra | Trigger the R or Y menu action when available. |
| Reminders | Send the R action from the home grid. |
| Shutter / Respond | Take a photo in Camera or use the reply action in WhatUp. |
| Back / Apps / Android Back | Send one Back from an app panel. |
| Answer | Use while a call is ringing. This may open the phone at other times. |
| Accept alert / Decline | Respond to an in-game notification. |

**Menu sync** is experimental. Back goes one level at a time in every app. Android keeps the current controls until the game confirms the grid or closes the phone. Compatible TrueKeys builds and the optional [VISE integration](vise.md) can provide automatic feedback. You can play without either one. If the game shows its app icons and Android still shows controls, tap **Show apps here** to return without sending another Back. **Match PC grid** also lets you align the selection.

Live selection follows supported in-game grids. Without grid feedback, the app estimates the selection. Change the names, order and control profiles in **Options → Game app layout**. Enable **Keep selection after closing** if the game reopens at your last app. Otherwise shortcuts start from WhatUp.

## Driving and notifications

- **Drive** shows speed, peak speed and trip distance. Choose metric or imperial units in Options.
- **Navigate** shows your trail and a straight line to the waypoint you set in the game.
- Android can alert you when the phone opens, a waypoint changes or you come within 35 m of it. Manual phone opens can also trigger an alert. An outgoing call may also trigger a ring. The optional message reader requires local catalogs. Use **Options → Test Android notification** to check your notification settings.

## Camera

Open Camera in the game and use **Camera → Viewfinder** in the paired Android app. Drag to aim, pinch to zoom and use Shutter. A game prompt can still require confirmation. Android also offers gyro controls on supported devices. Some camera modes need you to put away the in-game phone first.

For optional live preview on Linux, put the two files from the ZIP’s `linux/` directory together. Source `viewfinder.bash` in your Bash game launcher before starting Proton. The helper uses Python 3, PyGObject, Pillow, GStreamer, PipeWire and the desktop screen capture portal. Select only your game window when prompted. The selected window, including any visible overlays, is sent to the paired Android device. The plugin works without this helper.

## Data and diagnostics

The companion sends game time, location, speed, heading, waypoint, phone visibility, available grid and call information, and input acknowledgements to your connected phone. The optional Android reader uses local `WhatUp.local.json` and `WhatUp.contacts.json` catalogs beside Bridge.exe. Without those files, use in-game controls to read messages. This release contains no game text catalogs or generator. Reading from the companion does not modify the save.

Use only a trusted home network. Never share your pairing files, QR codes, private catalogs or saved game. Android pairing resumes over an encrypted channel. Temporary browser sessions and Universal use unencrypted local HTTP. GitHub update checks send requests to GitHub without game data or pairing credentials.
