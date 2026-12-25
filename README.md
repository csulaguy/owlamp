<p align="center"><img src="art/owlamp-banner.png" alt="OwlAmp" width="800"></p>

# OwlAmp

A 1990's era Winamp clone for OS/2 Warp: a music player that wears classic (Winamp 2.x) skins. It is a new program written for
Presentation Manager, not a port, and it comes with a look of its own.

![The built-in look](art/screenshot.png)

*The built-in look, drawn by the Linux test program.*

## Status: early

- **It plays WAV files only. MP3 is not connected yet.**
- Sound goes straight to the [OwlWave](https://github.com/csulaguy/owlwave) driver (`OWLMW$`), so for now you need a
  ThinkPad with an Mwave DSP to hear anything. Without the driver songs play silently. Output through MMPM/2,
  for any sound card, is planned.
- Tested in a Warp 3 virtual machine without sound. It also runs on a ThinkPad 755CX with Warp 4.5, where its
  sound has not been checked yet.

## What works

- Skins from a folder or a `.wsz` file. Whatever a skin leaves out comes from the built-in look.
- Main window, equalizer and playlist. They snap together and move together; double size; the main window and the
  playlist roll up.
- Seek, volume, balance, shuffle, repeat, spectrum analyzer and oscilloscope, `.m3u` and `.pls` lists.
- Displays with 256 colors or fewer: the skin is dithered to the colors the display has.
- Written but not tested: drag and drop from the desktop, and the sound of the equalizer.

Not there yet: MP3, MMPM/2, skins with odd window shapes (`region.txt`), skin cursors, streaming, plug-ins,
"always on top".

## Use

Copy `deploy/OWLAMP.EXE` into a directory of its own, for example `C:\OWLAMP`. Put skins into a `SKINS` directory
next to it, and pick one with the right mouse button, under **Skins**. No skins are included.

```
owlamp [songs, lists, or a skin]
```

| Key | | Key | |
|---|---|---|---|
| Z X C V B | previous, play, pause, stop, next | L | open songs |
| S, R | shuffle, repeat | G, E | equalizer, playlist |
| left, right | 5 seconds back, forward | up, down | volume |
| Ctrl+D | double size | Ctrl+T | time played or left |

Settings and the playlist are kept in `OWLAMP.INI` and `OWLAMP.M3U`, next to the program.

## Build

`./build.sh` on Linux with [Open Watcom](https://github.com/open-watcom/open-watcom-v2) in `/opt/watcom` (or set `WATCOM`).

| File | |
|---|---|
| `skin.c` | skins: BMP, zip and color files |
| `defskin.c` | the built-in look, drawn at startup |
| `ui.c` | the three windows; does not depend on the system |
| `os2main.c` | Presentation Manager: windows, painting, menus, dialogs, settings |
| `player.c` | decode and output threads, equalizer |
| `input.c` | file formats |
| `uitest.c` | runs the interface on Linux and writes pictures: `gcc -o uitest uitest.c ui.c skin.c defskin.c -lm` |
| `art/mkico.py` | makes the OS/2 icon |

## License

GPL-2.0, see [LICENSE](LICENSE). Winamp is a trademark of its owner; OwlAmp is not connected with it and contains
none of its code or artwork.
