# Third-Party Notices

This repository's `LICENSE` (MIT License) applies only to original code written for this project. Third-party components, libraries, toolchains, and vendor-provided files are governed by their respective licenses and terms listed below.

## Included / Referenced Components

| Component | License | Location / Notes |
| --- | --- | --- |
| LVGL | MIT | `third_party/lvgl/LICENSE` |
| lv_drivers | MIT | `third_party/lv_drivers/LICENSE` |
| FreeType | FreeType License (FTL) | `third_party/freetype/FTL.TXT` (`LICENSE.TXT` also present; used under FTL, not GPLv2) |
| tinyalsa | BSD | `third_party/tinyalsa/NOTICE` |
| GCC, binutils | GPLv3 / LGPLv3 | `toolchain/` (Debian buster cross packages: `gcc-mipsel-linux-gnu`, `binutils-mipsel-linux-gnu`) |
| glibc | LGPLv2.1 | `toolchain/usr/mipsel-linux-gnu/lib` (Debian buster cross package: `libc6-mipsel-cross`) |

## Proprietary / Non-Source Binary Notice

* **`libdisc_hw.so.1`**: Delivered as a prebuilt binary with interface headers only (source code is not provided). Verify FiiO's redistribution terms before bundling or publishing this binary in a repository or release artifact; if omitted from this repository, obtain it directly from FiiO's SDK/distribution channels.

## Toolchain Source Availability

Components in `toolchain/` originate from Debian buster cross-compilation packages and carry their own license obligations (including source-offer / source-availability requirements where binaries are distributed). Corresponding source packages can be retrieved from the Debian archive by package name.
