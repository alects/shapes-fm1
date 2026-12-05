# Shapes for the M-VAVE FM-1

A calm music toy for a small child. Every key plays a kalimba tine. Twelve points on a ring, one per note of the
octave: the notes light their points and, held together, join into a shape, and the shape's name is the chord. A
friend in the middle answers on the harp. In the games a band grows under her as she plays: songs she can play the
tune or the chords of, a shapes game, play along on the staff, keys and feelings (a home note and a mode; nothing she
plays is wrong), and goodnight, Brahms' lullaby as everything winds down. Songs she finishes become stars in her sky.

- **Try it in the browser**, the same code the FM-1 runs: the site's `emu/` page (GitHub Pages, from `site.yml`).
- **Install**: the site's `install/` page, in Chrome or Edge with the FM-1 on USB, or
  `python3 tools/fm1_install.py shapes-X.Y.fwsc` (needs `mido` and `python-rtmidi`). The installer can always put
  M-VAVE's own firmware back. Installing firmware is at your own risk.

## Playing

| For her | |
| --- | --- |
| Every key | plays. In the games the toy chooses the note; in Keys every key slides into the key. Tines ring on after she lets go. |
| KNOB 1 | turns the shape, a half step a click (free play). |
| EDIT | mirrors the shape: major to minor and back (free play). |

**For grown-ups, hold HOME.** A band at the bottom of the screen shows what you change; let HOME go and it is
saved. ALGORITHM the game; PRESETS the song (or the feeling); SELECT the home note (Keys) or the staff's tempo;
KNOB 1 ring or staff; KNOB 2 the theme (Slate, Sleek, Impressionist, Minimal, Stardust, Vaporwave); KNOB 3 the
kalimba's tines (steel, brass, bronze, aluminium, bamboo, glass); KNOB 4 the band's level. ARP chord keys · SEQ she
plays the tune or the chords · SEL any key or follow the lights · REC play along waits or keeps going · PLAY the
click · EDIT C D E or Do Re Mi · GLO the map · FX the friend answers · ENV the key lights · LFO the clef · OCT− OCT+
the loudest it may go (it never goes above that, whatever MASTER says). Update mode: HOME, OCT− and OCT+ held 5 s.

## How it's built

- `firmware/src/shapes/`: the toy, the portable core (C99, integer only, no allocation, MIT). It draws into its own
  240 × 240 indexed framebuffer; a theme turns rows of it into the panel's RGB565.
- `firmware/src/app/ui.c`: the glue: keys to the core and the kalimba, the core's other voices to the band, the
  changed rows to the panel, the core's key lights to the LEDs, the grown-ups' settings and her sky to flash.
- `firmware/src/dsp/kalimba.c`: [FiMba-1](https://github.com/jadamsowers/fm1-fimba)'s physically modelled kalimba
  (jadamsowers), lean (no grains, no delay) and with the band mixed into its plate reverb.
- `firmware/src/dsp/band.c`: [FoMni](https://github.com/charlesvestal/fm1-fomni)'s harp, chord and bass voices
  (Charles Vestal), note-driven: the friend's tune, the counter-melody and broken chords on the harp, the held
  chords on the organ, the bass, and the claves for the click.
- The platform: Felucca's (Leo Kuroshita, Hügelton Instruments), by way of X0X and FoMni: boot, safe mode, the
  screen, keys and lights, USB MIDI, the update loader and the web installer.

Build: `./build.sh` (the JieLi toolchain and SDK, see BUILDING.md), or let GitHub do it: `site.yml` builds, tests
and publishes the site on every push to main. Tests: `tests/run_tests.sh` (the core's checks, the sound, the update
path, and the whole app in the simulator: `host/shapes_host`, scripted by `tests/scenarios/*.shapes`, with
screenshots and audio in `build/scenarios/`).

Licence: GPL-3.0-only (LICENSING.md); the toy's core is MIT.
