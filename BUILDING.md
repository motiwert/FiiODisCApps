# Building and testing the DISC apps

Use an x86-64 Linux machine or WSL2. Keep both checkouts on a Linux filesystem so that the cross-compiler keeps its executable permissions. You need Git, Bash, GNU Make, GCC, binutils, Python 3 and Zip.

## Set up the SDK

Run from the root of this repository. Use a separate checkout for the [SNOWSKY DISC SDK](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application). The scripts default to `../disc-sdk`.

```bash
git clone https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application.git ../disc-sdk
git -C ../disc-sdk checkout 6289c1dde513f51773eb4c9e9f6382515e772755
```

If you already have the SDK, set `export SDK_ROOT=/path/to/snowsky_disc_third_party_application` instead. Use the pinned revision for binary comparisons. The bundled MIPS GCC may require the host library `libisl.so.19` from Debian's libisl19 package. If it is installed outside the system path, add the directory containing it to `LD_LIBRARY_PATH`.

## Build

```bash
# Build all four apps
./scripts/build.sh

# Build one or more selected apps
./scripts/build.sh theremin trainer

# Rebuild and compare every unpacked file with the published packages
VERIFY=1 ./scripts/build.sh
```

Builds use fresh subdirectories under `dist/` and leave the SDK unchanged. Each ZIP in `dist/` contains a complete card-ready app. The build script never overwrites published packages. Verification checks package contents independently of ZIP timestamps. A different toolchain may produce different binaries.

## Test

```bash
./scripts/test.sh
sha256sum -c downloads/SHA256SUMS
```

Host tests cover the Trainer pitch and speed combinations, Theremin tuning and envelopes, Hebrew rendering, browsing, simulated Bluetooth routing and preferences, and Files operations on a temporary directory. The Files test renders to a simulated display. Host tests cannot establish hardware latency, real pairing or playback quality.

For physical testing use a backed-up card. Check launch and exit, touch response, text rendering, audio at low volume, and Bluetooth reconnect. Verify file copies on a computer before relying on them.

## Update downloads

After testing, copy the changed ZIP from `dist/` into the corresponding `fiio-disc-*/downloads/` folder. Run `python3 scripts/bundle.py` to rebuild the combined archive and SHA-256 list, then run verification again. The three older root ZIP links are retained for existing users. The app directories contain the current packages.

Each app's source folder includes its own Makefile, app manifest, icon, tests and third-party notices. Keep its matching Bluetooth helper with the executable where applicable. Do not publish device-specific `.last-bt` files.
