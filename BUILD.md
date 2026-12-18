# Build Vice Phone

The Windows plugin imports [VISE 0.8 Core](docs/vise.md) directly. VISE’s compatibility DLL provides script, input and drawing calls. It reads game telemetry and requests phone actions on the game script thread. A companion process handles networking and serves the browser interface. The Android app bundles the same interface.

## PC build on Linux

Install MinGW-w64 with C++20, rustup, cargo-xwin and its MSVC cross-build SDK. Use the [ViceHook 0.9.0 SDK](https://github.com/0x000NULL/vicehook/tree/v0.9.0/template/SDK). The template supplies native wrappers and an import library for the compatibility ABI. The build generates the VISE Core import library from the export definition in `third_party/vise`.

```sh
git clone --branch v0.9.0 --depth 1 https://github.com/0x000NULL/vicehook.git ../vicehook-0.9.0
export VICEHOOK_SDK=../vicehook-0.9.0/template/SDK
tools/build
cargo test --locked
```

The plugin, bridge and default INI appear in `target/package/plugins`. For a read-only preview with sample data, run `cargo run --locked -- --preview` and open the temporary loopback URL printed in your terminal.

## Android

Install JDK 17 or newer, Android SDK platform 37, build-tools 37.0.0, zip, curl and OpenSSL. Set `ANDROID_HOME` to the SDK root and run `tools/apk`. It checks the Gradle cache before fetching the pinned libraries from Maven Central.

The signed APK appears in `dist/<version>`. Set `VICEPHONE_KEYS` to a private folder outside this checkout or use the default under `$HOME/.local/share/vice-phone/signing`. The first run creates a signing key. Keep it private and backed up. A self-signed build cannot update an installation signed with another key.

## Package

Packaging requires Python 3.11 or newer. Run `tools/notices` when Rust dependencies change. After building both platforms, run the following with the [original VISE 0.8 Windows runner ZIP](https://github.com/letilav0/VISE/releases/tag/v0.8.0).

```sh
tools/package /path/to/VISE-Runner-Bundle-0.8.0-windows-x64.zip
(cd dist/0.4.6-dev.8 && sha256sum --check SHA256SUMS)
```

The archive contains the mod, Android installer, minimal VISE runtime, documentation, notices and source. The packager checks the upstream ZIP digest and uses a file allowlist.

## Tests and illustration

Run the Android lock and app switch tests without a device using a JDK.

```sh
mkdir -p target/phone-test
javac --release 11 -d target/phone-test android/java/PhoneSync.java tests/PhoneSyncTest.java
java -cp target/phone-test local.vicephone.companion.PhoneSyncTest
```

Install Python Playwright and Google Chrome. Run `cargo build --locked`, `python3 tests/web.py` and `python3 tests/vise.py` from the repository root. The test exercises a local preview, the Android interface with simulated telemetry, grid navigation, failed input and return behavior. Run `tools/illustrate` to regenerate the README cover from the shipped web UI with synthetic data.

`tests/host.cpp` simulates ViceHook and the game. `tests/loader.cpp` is a test DLL for checking the linked plugin. Use only in an isolated test directory. The loader test also needs the real VISE Core DLL or its test fixture. Never put test stubs into a game installation.

The optional TrueKeys check verifies the build ID before comparing menu signatures. If feedback is missing, Android keeps the current controls and offers a manual return to the icons. Android 15 and the isolated GE-Proton 11-17 host exercised the pairing upgrade and submenu transitions. Live menu detection and incoming call behavior still need wider testing.

The optional `tests/vise_fixture.cpp` links to the patched VISE offline core in a separate test DLL. Build the mock host with `VICEPHONE_VISE_FIXTURE` and link its import library for that test only. The Windows and Android mock tests use simulated calls and tile lists.

## GitHub app updates

The Android app checks public releases from `ethanfel/Vice-Phone`. On the pairing screen tap **GitHub updates**, or open **Options → GitHub updates** after pairing. Release is the default. Dev also includes prereleases. Off stops checks. Checks run on opening the app and then at six-hour intervals while active, with a shorter retry after a network error. The app downloads a newer compatible APK into its private cache. Android requires approval for installation. If prompted to allow Vice Phone as an installation source, return and tap **Install update** again.

For each release, use a unique semantic version such as `0.4.6-dev.8`, increment the Android version code across both channels and use the original signing identity. Publish a GitHub release tagged `v0.4.6-dev.8` with the standalone `VicePhone-0.4.6-dev.8.apk`. Mark experimental releases as prereleases. GitHub supplies the asset digest. Raw commits, branches, drafts and APKs inside ZIP files do not trigger updates. Switching to Release waits for a newer stable build. It never downgrades Android.

The Android updater does not modify the PC plugin. If a change requires a new PC component, document it in the release notes.


## Universal web edition

The [Universal build](universal/README.md) is a separate profile. Build in `universal/` with the ViceHook 0.13.0 SDK and the pinned Rust dependencies. Its web update signature uses a separate signing key. Keep all private signing material outside this repository. A joint release includes the Android APK, PC bundle, Universal ZIP, signed Universal web file and checksums for all four.

Use the synthetic message history to test the Android reader’s event handling.

```sh
g++ -std=c++20 tests/replay.cpp -o target/replay
python3 tests/replay_fixture.py | target/replay
```
