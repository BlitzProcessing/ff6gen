# FF6GEN demo V0.24

An unofficial fan port of Final Fantasy VI (Final Fantasy III in the US) to the Sega Genesis / Mega Drive. This is a
demo of the game's first hour: from power-on through the Narshe opening, the mines and Figaro Castle, the escape
from the castle, to the cave that leads to South Figaro, where a short "end of the demo" screen shows.

It is not a ROM. It is a converter: it reads **your own copy** of the SNES game and builds a Genesis ROM from it on
your PC. The game runs on a native Genesis engine that plays FF6's own event scripts, battles and music.

## What you need

- Windows 10 or 11.
- Your own Final Fantasy III (US) SNES ROM, unheadered: v1.0 (CRC32 `A27F1C7A`) or v1.1 (`C0FA0464`).
  A copy with a 512-byte copier header works too: setup removes the header from its own copy.
- An internet connection the first time, about 2 GB of free disk space and a few minutes.

Setup checks what is already there and asks **once**, at the start, before it downloads anything:

| What | From | Size | When |
|---|---|---:|---|
| Python 3.12 | winget (Microsoft's installer) | about 25 MB | only if no Python 3.10 or newer is found |
| numpy and Pillow | pip | about 20 MB | only if missing |
| SGDK 2.11 (the Genesis compiler) | github.com/Stephane-D/SGDK | about 54 MB | only if missing |
| The FF6 disassembly (everything8215/ff6) | github.com | about 5 MB | only if missing |
| UnityPy and vgmstream (MD+ only) | pip, github.com/vgmstream | about 10 MB | only if you choose MD+ |

Git is not needed.

## Three steps

1. Download this repository as a zip (the green **Code** button, **Download ZIP**) and unzip it to a plain folder,
   such as `C:\ff6gen`.
2. Put your ROM (`.sfc` or `.smc`) in that folder.
3. Double-click `setup.bat`.

When it finishes, the ROM is **`ff6gen_demo_v024.bin`** in the same folder. If something fails, setup says what
went wrong in plain words, and running it again picks up where it stopped. Its full log is `out\setup.log`.

## Playing

Open `ff6gen_demo_v024.bin` in a Genesis emulator such as Genesis Plus GX (RetroArch) or BlastEm, or copy it to a
flash cart for a real console. The game saves to the cartridge's save memory, as the SNES game does.

**Controls:** C talks and confirms, B cancels, A opens the menu. To run, turn on **Dash** in the menu's Config
(holding B then walks).

## MD+ music (optional)

If you own FINAL FANTASY VI Pixel Remaster on Steam, setup can also make its soundtrack into CD audio, for a MegaSD or
an emulator with MD+ support. Nothing from the Remaster is included; setup reads your own install.

With MD+ chosen, `ff6gen_demo_v024.cue` and its WAV tracks are put next to `ff6gen_demo_v024.bin`. Keep them together:
that one ROM plays the CD music with the tracks beside it and the Genesis FM music without them.

In Genesis Plus GX (RetroArch):

1. Load `ff6gen_demo_v024.bin` (not the `.cue`).
2. Set **Core Options > System > System Add-on** to **MegaSD** (the default, "auto", ignores the tracks).
3. Choose **Save Game Options**, then load the ROM again.

On a MegaSD, copy the ROM, the `.cue` and the WAV files into one folder on the card.

## Known gaps

- It is a work in progress: some effects, sounds and colours differ from the SNES game.
- The music is the Genesis's own FM and PCM rendition of FF6's scores. A song that FF6 resumes after a scene
  starts again from the beginning here (MD+ resumes it).
- The demo stops at the cave to South Figaro. Places past it are not in the demo.

## Credits

- FM instruments: the [DMXOPN2](https://github.com/sneakernets/DMXOPN2) bank by Shannon Freeman (MIT licence),
  included as `ext\dmxopn2\` with its licence.
- The [everything8215/ff6](https://github.com/everything8215/ff6) disassembly, which the converter reads FF6's data with.
- [SGDK](https://github.com/Stephane-D/SGDK) and its XGM2 sound driver by Stephane Dallongeville (MIT licence); the
  patched driver is in `tools\sgdk_patch\` with its licence.
- Written with Claude (Anthropic's AI), directed and play-tested by the author.

## Licence and legal

The project's own code and tools are under the [MIT licence](LICENSE). The licence covers only that work: Final
Fantasy VI and all of its data (graphics, music, text, code) belong to Square Enix, are not included, and are not
covered by it. This is an unofficial fan project, not affiliated with or endorsed by Square Enix or Sega.
Third-party parts keep their own licences. You need your own legally obtained copy of the game. Do not share the
ROM this builds.
