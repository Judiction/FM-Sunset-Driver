# Sunset Driver

**A generative drive into the sunset, for the M-VAVE FM-1.**

A pixel-art car cruises toward the horizon, and everything on the road plays music. Fence posts are the drums, flowers ring bells, the mountains shape the pads and the sun sets the mood. Change any part of the scene and the music changes with it, or just let it drive.

![Day, sunset and night](docs/drive.png)

**[▶ Try it in your browser](https://judiction.github.io/FM-Sunset-Driver/)** · **[⬇ Download](https://github.com/Judiction/FM-Sunset-Driver/releases/latest)** · by [BE A STEREOTYPE](https://beastereotype.com)

## Install

1. Download `sunset_driver-X.Y.fwsc` from the [latest release](https://github.com/Judiction/FM-Sunset-Driver/releases/latest).
2. Open [M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/) in Chrome or Edge, connect the FM-1 by USB and click **DOWNLOAD MODE**.
3. Click **FLASH FIRMWARE**, choose the `.fwsc` file, then **REVIEW & FLASH** → **WRITE**. Don't unplug it while it writes.
4. Switch the FM-1 off and on.

To go back to the stock firmware or another one, flash it the same way. If the FM-1 ever doesn't start, hold **REC** while switching it on to get back into update mode.

## How to play

![Start screen and the edit panel](docs/screens.png)

The FM-1 starts parked on the start screen. Press **PLAY** to drive.

**Keys**
- **Low keys** pick a part of the scene to edit. It glows on screen and a panel shows its four settings.
  - White keys: CAR, ROAD, FENCE, FLOWERS, MOUNTAINS, CLOUDS, SKY.
  - Black keys: DRIVE, WEATHER, TRAFFIC, NIGHT, STUDIO.
  - Press the same key again for its second page.
- **High keys** play along. Every key is a note of the current scale, so nothing sounds wrong.

**Knobs**
- **K1–K4** change the four settings in the panel.
- **SELECT** moves to the next or previous part. **ALGO** turns the page.
- **PRESET** browses your 8 saved routes.

**Buttons**
- **PLAY**: drive or park. Parked, the music keeps drifting.
- **REC**: take a detour onto a new road. **Hold REC** for a **New Trip**: a whole new random scene.
- **SAVE**: save the scene to a route. Pick a slot, then press SAVE again.
- **SEQ**: time passes by itself (a full day in 60, 30, 10 or 3 minutes).
- **LFO**: wander. Everything drifts slowly around your settings.
- **ARP**: arpeggiate the keys you hold. **OCT− / OCT+**: shift your keys.
- **ENV**: show or hide the clock and speed. **EDIT**: keep the panel open.
- **HOME**: a clean view. **Hold HOME** for help.

The last setup is saved automatically.

## What plays what

| On screen | What you hear |
|---|---|
| Car colour | The lead synth (9 colours, 9 sounds) |
| Fence posts | Kick drum |
| White markers | Snare or clap |
| Red rumble blocks | Bass notes |
| Centre-line dashes | Hi-hats |
| Flowers | Bells: the farther from the road, the higher |
| Mountains | The pads: a rounded ridge is soft, a jagged one bright |
| Clouds | Reverb, chorus and air |
| Sun and moon | The mood and the scale, from bright noon to a moonlit night |
| Speed | Tempo (km/h = BPM) |
| Bends | Phaser, filter sweeps and stereo movement |
| Lamps and stars | Strummed chords and star glints at night |
| Cars and birds | Passing whooshes and birdsong |
| Rain, fog, storms | Rain, a muffled mix, wind and thunder |

Things play when they reach the car, so you can see the next bar coming toward you.

## Good to know

- **Record over USB-C:** the FM-1 shows up as a USB audio device (44.1 kHz stereo). Record it on a phone or computer with any app that takes a USB microphone. MASTER only changes the speaker and headphones, not the recording.
- **Sunset Driver keeps its own saved routes.** It doesn't read projects, patches or samples from other firmwares, and there are no MIDI controls yet.
- **Help page meter:** hold HOME. The last line shows CPU use, the quality level (Q0 = everything on), audio dropouts (XR) and the frame rate. On a busy scene it lowers quality by itself to keep the music smooth.

## Build from source

The engine is plain C in `src/`. `app/` is the FM-1 build and `web/` the browser version.

- **Browser simulator:** `build_sim.bat` (Windows, needs LLVM: `winget install LLVM.LLVM`). It writes `docs/index.html`.
- **FM-1 firmware:** `build_fm1.bat` (Windows with WSL, Ubuntu-24.04) or `sh tools/build_fm1.sh` on Linux. It fetches [fm1-base](https://github.com/charlesvestal/fm1-base) and JieLi's toolchain, and writes the `.fwsc` to `firmware/`.

## Credits

Sunset Driver is by **BE A STEREOTYPE** ([beastereotype.com](https://beastereotype.com)), vibe-coded with Claude.

It's built on the work of others:
- [fm1-base](https://github.com/charlesvestal/fm1-base) by **Charles Vestal**: the FM-1 platform this runs on (screen, audio, USB, storage, the installer package).
- [Felucca](https://github.com/hugelton/Felucca) and felucca-bsp by **Leo Kuroshita** ([Hügelton Instruments](https://hugelton.com)): the board support that fm1-base is built on.
- [Melodee](https://github.com/keremimo/melodee) by **Kerem Kilic** (Ellic Studio): the second-core start-up, the packed boot image and the store's design.
- **Chris Farrell** ([fm-static](https://github.com/seajaysec/fm-static)) and everyone else listed in [fm1-base's credits](https://github.com/charlesvestal/fm1-base/blob/main/CREDITS.md).
- The system screens use the Barlow and Terminus fonts (SIL OFL 1.1).
- [M-Flasher](https://github.com/jvitkauskas/m-flasher) and m-bootloader by **Julius Vitkauskas** make installing safe.

## Licence

[MPL-2.0](LICENSE), the same as fm1-base.
