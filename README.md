# Might and Magic VI, VII and VIII on the Old Nintendo 3DS

Unofficial ports based on [OpenEnroth](https://github.com/OpenEnroth/OpenEnroth), with their own renderer, sound, touch
controls and pages for the two screens of the 3DS. They run on an Old 3DS with custom firmware.

> **First public beta.** Nobody has finished a whole game on a console yet, so save often and in different slots.
> Known issue: MM8 may hang near the necromancers. Please report problems under [Issues](../../issues), with a photo and the log files.

**No game data is in here.** You need your own copy of the games, for example from GOG. Icons, banners and the jingle of the
programs are made by the scripts in this repository.

| MM6 | MM7 | MM8 | A chest in MM7 |
|---|---|---|---|
| ![MM6](docs/pictures/mm6.png) | ![MM7](docs/pictures/mm7.png) | ![MM8](docs/pictures/mm8.png) | ![A chest](docs/pictures/mm7-chest.png) |

The pictures show the games with their own data. What can be seen in them belongs to its owner, and the licence below is not for it.

## Installing

1. Install the `.cia` of your game with FBI: [MM6](cia/mm6.cia), [MM7](cia/mm7.cia) or [MM8](cia/mm8.cia).
2. Copy the data of your own game onto the SD card:

| Game | Folder | From your installation |
|---|---|---|
| MM6 | `/3ds/mm6/` | `data`, `Sounds`, `Anims`, `MM6.exe` |
| MM7 | `/3ds/mm7/` | `Anims`, `DATA`, `SOUNDS`, `Music` |
| MM8 | `/3ds/mm8/` | `Data`, `Anims`, `Music`, `MM8-Rel.exe` |

The two `.exe` files are never started. The port reads tables from them (shops, travel, classes).

3. For sound, dump the DSP firmware once: L + D-pad down + SELECT, "Miscellaneous options", "Dump DSP firmware".

## Controls

| Button | |
|---|---|
| Circle pad | walk and turn, with L sideways |
| A / B | use, talk, pick up / menu, back |
| X / R | attack / quick spell on the marked monster |
| Y | jump |
| START / SELECT | turn-based mode / rest |
| D-pad | left and right: character, up: map, down: spell book |
| L + A, L + D-pad | inventory, quests, notes, looking up and down |
| Hold L | touch something to find out about it |

Everything else is in the [player's guide](docs/GUIDE.md), and the main menu of each game has it, too.

## Folders

| | |
|---|---|
| `mm7/` | the engine for MM7: `src` is OpenEnroth with changes, `port` is the 3DS part |
| `mm6-mm8/` | the same for MM6 and MM8, one program for both |
| `build/` | makefile, patches for the toolchain, packaging |
| `cia/` | ready to install |
| `docs/` | the player's guide |

`mm7/src` starts from OpenEnroth `136fb41`, `mm6-mm8/src` from `aee554e`.

## Building

Needs devkitARM with GCC 16 (C++23). It was built from source here; `build/toolchain` has the script and the patches:

| | Commit | |
|---|---|---|
| gcc (devkitPro) | `6afcc4f6da93` | `gcc.patch` |
| newlib (devkitPro) | `57bd8e1ade3c` | |
| binutils (devkitPro) | `49d4d3fafa4e` | |
| libctru | `b6a148795aa1` | |
| citro3d | `9f21cf7b380c` | `citro3d.patch` |
| FFmpeg (Smacker and Bink only) | `b08d7969c550` | `FF2.patch`, in `src/FF2`; headers in `src/FFmpeg` |
| libdeflate, zlib, libpng | `2335c047e91c`, `3a4e51569cbd`, `ed217e3e601d` | in `src/` |
| minimp3, stb_image | | in `src/` |
| Project_CTR (makerom) | `d52c2b0e788c` | |

FFmpeg is configured with
`--enable-cross-compile --cross-prefix=arm-none-eabi- --arch=armv6k --cpu=mpcore --target-os=none --disable-everything --disable-programs --disable-doc --disable-network --disable-autodetect --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample --disable-pthreads --disable-runtime-cpudetect --disable-debug --disable-neon --enable-decoder=smacker,smackaud,bink,binkaudio_rdft,binkaudio_dct --enable-demuxer=smacker,bink`.

```sh
git clone https://github.com/OpenEnroth/OpenEnroth openenroth   # only for its thirdparty folder
git -C openenroth checkout 136fb41
git -C openenroth submodule update --init --recursive thirdparty
export TC=/path/to/toolchain DEVKITPRO=$TC/dkp DEVKITARM=$TC/dkp/devkitARM
export PATH=$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH
mkdir -p out/mm7 out/mm6-mm8
make -C out/mm7 -f ../../build/Makefile GAME=mm7 TC=$TC -j4 mm7game.elf
make -C out/mm6-mm8 -f ../../build/Makefile GAME=mm6-mm8 TC=$TC -j4 mm7game.elf
bash build/pack/pack.sh 7   # or 6, 8
```

Packaging needs `bannertool`, `makerom`, Python with numpy and cairocffi, and the font Cinzel Bold under the name `CZ700`.

## Status

Test versions before 1.0, see the [changes](CHANGELOG.md). They write measurements into `/3ds/mm6test`, `/3ds/mm7test` and `/3ds/mm8test`.

## Licence and thanks

LGPL-3.0, like OpenEnroth, see `LICENSE`. Parts of the support for MM6 and MM8 come from
[MaM-android](https://github.com/filippecha/MaM-android), also LGPL-3.0. Thanks to everybody who works on OpenEnroth.

Might and Magic is a trademark of its owner. This project has nothing to do with Ubisoft, New World Computing or Nintendo.

Used in the programs: FFmpeg (LGPL-2.1), libctru, citro3d and zlib (zlib licence), libpng (its own licence), libdeflate, fmt and spdlog
(MIT), minimp3 (CC0), and the libraries that OpenEnroth brings along.
