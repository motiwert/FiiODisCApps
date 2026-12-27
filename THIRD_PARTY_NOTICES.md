# Third-party notices

The [MIT License](LICENSE) covers this project's original code. The following components have separate terms.

## App packages

Each current install package includes a folder at `apps/<name>/notices/`. You can also read the notices in the source tree for [Theremin](fiio-disc-theremin/examples/theremin/notices/), [Trainer](fiio-disc-trainer/examples/trainer/notices/), [Visualizations](fiio-disc-plasma/examples/plasma/notices/), [Files](fiio-disc-files/examples/files/notices/) and [Recorder](fiio-disc-recorder/examples/recorder/notices/) [Toolbox](fiio-disc-toolbox/examples/toolbox/notices/) and [System Tools](fiio-disc-systemtools/examples/systemtools/notices/).

| Component | License | File in `notices/` |
| --- | --- | --- |
| LVGL | MIT | `LVGL.txt` |
| lv_drivers | MIT | `lv_drivers.txt` |
| FreeType | FreeType License (FTL) | `FTL.TXT` |
| tinyalsa | BSD | `tinyalsa.txt` |
| Noto fonts | SIL Open Font License 1.1 | `Noto-LICENSE.txt` |
| [stb_image 2.34](https://github.com/nothings/stb/blob/21866938dc8288aec83f31bb02e655a0d3847cd7/stb_image.h) (Files only) | MIT | `stb_image.txt` |

| Signalsmith Stretch 1.4.0 (Trainer export) | MIT | `Signalsmith-Stretch-MIT.txt` |
| Signalsmith Linear 0.6.6 (Trainer export) | MIT | `Signalsmith-Linear-MIT.txt` |
| LAME 3.100 (Trainer export) | LGPL | `LAME-LGPL.txt`, `LAME-SOURCE.txt` |

The Trainer exporter dynamically loads a replaceable LAME shared library. Its corresponding source and build instructions are in the [Trainer vendor directory](fiio-disc-trainer/examples/trainer/vendor/) and [dependency build script](scripts/prepare-export-deps.sh). The optional exporter also links against C++ runtime libraries already present on DISC V2.73; these are not distributed in the app ZIP.

Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved.

## Vendor hardware library

Theremin, Trainer, Visualizations, Recorder and Toolbox include `libdisc_hw.so.1` in their individual ZIPs and in the combined download. Files and System Tools omit it. The SDK supplies this library as a prebuilt binary with interface headers. This repository provides no source for the library and grants no redistribution rights to it. Verify the vendor’s terms before redistributing the binary.

## External build dependencies

The apps use the [SNOWSKY DISC SDK](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application) and its Wooden Fish example. [Build instructions](BUILDING.md#set-up-the-sdk) identify the SDK revision and explain how to obtain it separately.

The SDK’s `toolchain/` directory contains Debian buster cross-compilation packages, including GCC, binutils and glibc. The app ZIPs omit the toolchain. If redistributing toolchain binaries, consult each package’s copyright file for applicable GPL and LGPL terms, exceptions and corresponding source requirements. Matching source packages are available through the [Debian archive](https://archive.debian.org/debian/).
