# Shapes licensing

Shapes is free software under the GNU General Public License, version 3 only
(`GPL-3.0-only`, full text in `LICENSE`). It is FoMni with a new app and sound, so it keeps FoMni's
platform (Felucca's, through X0X) and its licence. If you distribute Shapes, or firmware derived from it,
you must give your recipients its complete corresponding source under the same licence.

The toy itself, `firmware/src/shapes/` (the ring, the staff, the games, the friend, the themes: the portable
core, also used in the browser prototype and meant for Romper), is Alex Petzold's own code under the MIT
licence (`firmware/src/shapes/LICENSE`), which is compatible with the GPL; inside this firmware it is
distributed under the GPL with the rest.

## Where the code comes from

| What | Origin | Licence |
| --- | --- | --- |
| Platform: `firmware/hal/`, `firmware/loader/`, `firmware/src/{libc,lcd,gfx,usb,storage,ota,midi_uart}.c`, `tools/` (build, package, install, rescue), `web/fm1*.js` | [Felucca](https://github.com/hugelton/Felucca), Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments, as changed for [X0X](https://github.com/charlesvestal/fm1-x0x) and FoMni | GPL-3.0-only |
| `firmware/src/app/{panel,plat_fm1,main_fm1}.c`, `host/shapes_host.c`, `web/emu/` | adapted from X0X by way of [FoMni](https://github.com/charlesvestal/fm1-fomni) (Charles Vestal) (itself from Felucca's `panel.c`, `main.c`, `audio.c`) | GPL-3.0-only |
| The kalimba: `firmware/src/dsp/kalimba.c`, `kalimba.h` | [FiMba-1](https://github.com/jadamsowers/fm1-fimba) 0.7.0 by jadamsowers, changed for Shapes (KM_LEAN, `km_mix_in`, 10 voices) | GPL-3.0-only |
| The band: `firmware/src/dsp/band.c`, `band.h` | FoMni's harp, chord and bass voices (`dsp/omni.c`, Copyright (C) 2026 Charles Vestal), made note-driven | GPL-3.0-only |
| Single-cycle waves, envelope shapes and the claves (`firmware/src/dsp/band_waves.h`, `band_click.h`, from FoMni's `om_data.h` and `om_drums.h`, made by `tools/import_chordian.py`) | [Chordian](https://github.com/Jan125/pb.chordian) by Jan125, an OM-84 emulator | CC0 1.0 (public domain) |
| The toy: `firmware/src/shapes/`, `tests/host/shapes_core_test.c` | Shapes, Copyright (c) 2026 Alex Petzold | MIT |
| The idea of a browser emulator for FM-1 firmware (`web/emu/`) | [Groove OS](https://www.groove-os.com/) by Peter Gombos, whose site runs its firmware in the browser; no code from it | credit only |
| The screen reader's firmware side: `firmware/src/announce.c`, `tools/gen_words.py` | [fm1-base](https://github.com/charlesvestal/fm1-base) (`device/announce.c`, `tools/gen_words.py`), Copyright (C) 2026 Charles Vestal, copied by [fm1-reader](https://github.com/charlesvestal/fm1-reader)'s `tools/sync_announce.sh` | MPL-2.0 (compatible with the GPL: MPL-2.0 section 3.3) |
| The flash parts the storage may use: `firmware/hal/fm1_flash_ok.h`, `tests/host/flash_ok_test.c` | [fm1-base](https://github.com/charlesvestal/fm1-base) (`device/fm1_flash_ok.h`, `tests/flash_ok_test.c`, fm1-base#35), Copyright (C) 2026 Laurens (@profikid) | MPL-2.0 (compatible with the GPL: MPL-2.0 section 3.3) |
| The update handshake's tests: `tests/ota_hs_test.c`, `tests/host/installer_hs_test.mjs` | [felucca-bsp](https://github.com/hugelton/felucca-bsp)'s `tests/ota_test.c` and [fm1-base](https://github.com/charlesvestal/fm1-base)'s `tests/installer_hs_test.mjs`, Copyright (C) 2026 Charles Vestal | MPL-2.0 (compatible with the GPL: MPL-2.0 section 3.3) |
| Everything else in `firmware/src/{app,dsp}`, `tests/` | FoMni, and Shapes' changes to it | GPL-3.0-only |

## Third-party material

| What | Licence | Where |
| --- | --- | --- |
| Barlow Semi Condensed (The Barlow Project Authors), the UI face | SIL OFL 1.1 | `assets/fonts/BarlowSemiCondensed-*.ttf`, `assets/fonts/Barlow-OFL.txt` |
| Terminus (Dimitar Toshkov Zhekov), an alternative font set | SIL OFL 1.1 | `assets/fonts/ter-u*.bdf`, `assets/fonts/Terminus-LICENSE.txt` |
| JieLi AC79 SDK: `uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin` are read from your SDK checkout at build time and placed in the package; no SDK files are in this tree | Apache-2.0 | <https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK> |

## Trademarks

Omnichord is a trademark of Suzuki Musical Instrument Corporation, used here only to say what
inspired FoMni, whose voices the band uses. "Felucca" and "Hügelton Instruments" are names of Hügelton Instruments.
"M-VAVE" and "FM-1" are trademarks of their respective owners. Shapes is independent firmware; it is
not affiliated with, endorsed by or supported by any of them.

## Radio

Shapes never enables the Bluetooth / Wi-Fi radio of the hardware.
