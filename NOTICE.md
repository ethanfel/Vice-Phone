# Third-party notices

The original Vice Phone code, artwork and documentation are licensed under the GNU General Public License version 3 only (GPL-3.0-only). See [LICENSE](LICENSE). Third-party components retain the licenses listed below.

Vice Phone is an independent companion mod. It is not affiliated with Rockstar Games, Take-Two, ViceHook or TrueKeys. No game files or saved data are included.

- The plugin uses the [ViceHook SDK](https://github.com/0x000NULL/vicehook) 0.9.0 by Ethan Aldrich. The optional ViceHook.dll 0.13.0 is supplied unchanged. The SDK and DLL notices are in LICENSES/ViceHook*. The MinHook 1.3.3 and HDE notices are in [LICENSES/MinHook.txt](LICENSES/MinHook.txt).
- The SDK's native wrappers derive from [ScriptHook VI NativeDB](https://github.com/modpapi/scripthook-vi) under CC BY 4.0. See LICENSES/NativeDB.txt. Vice Phone uses selected wrappers to read telemetry and send phone actions.
- The phone visibility layout, menu stack layout and input identifiers are adapted from [FiveNine/truekeys](https://github.com/FiveNine/truekeys/tree/ac22e39841aaa91f35fc12a8f1fe5dbaf65bc153), phone_hud.rs, menu.rs and data/actions.tsv, under GPL-3.0. The C++ plugin implementation is provided with source under GPL-3.0 in LICENSES/GPL-3.0.txt.
- The Rust helper's dependency notices are in LICENSES/Rust.txt. Android uses OkHttp 4.12.0 and Okio 3.9.1 by Square and contributors, Kotlin stdlib 2.2.0 and annotations 23.0.0 by JetBrains and contributors, under Apache 2.0. See LICENSES/Apache-2.0.txt.
- The in-app QR reader uses ZXing Core 3.5.3 from the ZXing authors, under Apache 2.0. See LICENSES/Apache-2.0.txt.

- [VISE 0.7.1](https://github.com/letilav0/VISE/tree/v0.7.1) by letilav0 supplies the headers in `third_party/vise` and the message layout reference for the optional phone reader. See [the MIT license](LICENSES/VISE.txt). The reader also uses the [Kerosene phone handbook](https://kerosene.gg/research/handbook/phone/) as a layout reference.
