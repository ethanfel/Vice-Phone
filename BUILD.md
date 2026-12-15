# Build Vice Phone

The Windows plugin runs inside ViceHook or the [VISE compatibility layer](docs/vise.md). It reads game telemetry and requests phone actions on the game script thread. A companion process handles networking and serves the browser interface. The Android app bundles the same interface.

## PC build on Linux

Install MinGW-w64 with C++20, rustup, cargo-xwin and its MSVC cross-build SDK. Use the [ViceHook 0.9.0 SDK](https://github.com/0x000NULL/vicehook/tree/v0.9.0/template/SDK). Its template folder includes both the headers and the import library.

```sh
git clone --branch v0.9.0 --depth 1 https://github.com/0x000NULL/vicehook.git ../vicehook-0.9.0
export VICEHOOK_SDK=../vicehook-0.9.0/template/SDK
tools/build
cargo test --locked
```

The plugin, bridge and default INI appear in `target/package/mods`. For a read-only preview with sample data, run `cargo run --locked -- --preview` and open the temporary loopback URL printed in your terminal.

## Android

Install JDK 17 or newer, Android SDK platform 37, build-tools 37.0.0, zip, curl and OpenSSL. Set `ANDROID_HOME` to the SDK root and run `tools/apk`. It checks the Gradle cache before fetching the pinned libraries from Maven Central.

The signed APK appears in `dist/<version>`. Set `VICEPHONE_KEYS` to a private folder outside this checkout or use the default under `$HOME/.local/share/vice-phone/signing`. The first run creates a signing key. Keep it private and backed up. A self-signed build cannot update an installation signed with another key.

## Package

Packaging requires Python 3.11 or newer. Run `tools/notices` when Rust dependencies change. After building both platforms, run the following with the original ViceHook 0.9.0 DLL from its release.

```sh
tools/package /path/to/ViceHook.dll
(cd dist/0.4.1 && sha256sum --check SHA256SUMS)
```

The archive contains the mod, Android installer, optional ViceHook dependency, documentation, notices and source. The packager checks the DLL digest and uses a file allowlist.

## Tests and illustration

Run the Android lock and app switch tests without a device using a JDK.

```sh
mkdir -p target/phone-test
javac --release 11 -d target/phone-test android/java/PhoneSync.java tests/PhoneSyncTest.java
java -cp target/phone-test local.vicephone.companion.PhoneSyncTest
```

Install Python Playwright and Google Chrome. Run `cargo build --locked`, `python3 tests/web.py` and `python3 tests/vise.py` from the repository root. The test exercises a local preview, the Android interface with simulated telemetry, grid navigation, failed input and return behavior. Run `tools/illustrate` to regenerate the README cover from the shipped web UI with synthetic data.

`tests/host.cpp` simulates ViceHook and the game. `tests/loader.cpp` is a test DLL for checking the linked plugin. Use only in an isolated test directory. Never replace a live ViceHook installation with a test stub.

The optional TrueKeys check verifies the build ID before comparing menu signatures. If feedback is missing, Android keeps the current controls and offers a manual return to the icons. Android 15 and the isolated GE-Proton 11-17 host exercised the pairing upgrade and submenu transitions. Live menu detection and incoming call behavior still need wider testing.

The optional `tests/vise_fixture.cpp` links to the patched VISE offline core in a separate test DLL. Build the mock host with `VICEPHONE_VISE_FIXTURE` and link its import library for that test only. The Windows and Android mock tests use simulated calls and tile lists.
