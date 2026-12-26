<p align="center"><img src="art/owlamp-banner.png" alt="OwlAmp" width="800"></p>

# OwlAmp

A 1990's era Winamp clone for OS/2 Warp: a music player that wears classic (Winamp 2.x) skins. It is a new program written for
Presentation Manager, not a port, and it comes with a look of its own.

![The built-in look](art/screenshot.png)

*The built-in look, drawn by the Linux test program.*

## Status: early

- It plays MP3, MP2 and WAV files through MMPM/2, so on any sound card OS/2 has a driver for. Without MMPM/2 it uses the
  [OwlWave](https://github.com/csulaguy/owlwave) driver for ThinkPads with an Mwave DSP directly.
- MP3 needs a Pentium 75 or faster: a 128 kbit/s stereo song takes about 58% of one. A 486 is probably too slow.
- Tested in a Warp 3 virtual machine with a Sound Blaster 16, by comparing what the card plays with the original files.
  Not yet tested on a real sound card. See the [release notes](notes/0.2.md).

## What works

- Skins from a folder or a `.wsz` file. Whatever a skin leaves out comes from the built-in look.
- Main window, equalizer and playlist. They snap together and move together; double size; the main window and the
  playlist roll up.
- Seek, volume, balance, shuffle, repeat, spectrum analyzer and oscilloscope, `.m3u` and `.pls` lists.
- Displays with 256 colors or fewer: the skin is dithered to the colors the display has.
- Written but not tested: drag and drop from the desktop, and the sound of the equalizer.

Not there yet: skins with odd window shapes (`region.txt`), skin cursors, streaming, plug-ins,
"always on top".

## Use

Get the zip from the [releases](https://github.com/csulaguy/owlamp/releases), unpack it anywhere and run `INSTALL.EXE`. It
installs from the folder it is in to any drive and folder you pick, and removes OwlAmp again too. No `CONFIG.SYS` changes, no
restart. Or just copy `OWLAMP.EXE` into a folder of its own.

Put skins into the `SKINS` folder next to the program, and pick one with the right mouse button, under **Skins**. No skins are
included.

```
owlamp [songs, lists, or a skin]
```

The keys are Winamp's:

| Anywhere | |
|---|---|
| Z X C V B | previous, play, pause, stop, next |
| Shift+V, Ctrl+V | fade out and stop, stop after this song |
| left, right / up, down | 5 seconds back, forward / volume |
| J, Ctrl+J | jump to a song (type part of its name), jump to a time |
| Ctrl+Z, Ctrl+B | first, last song |
| L, Shift+L | open songs, add a folder |
| S, R | shuffle, repeat |
| Alt+G, Alt+E | equalizer, playlist (G and E alone work too) |
| Alt+F, Alt+S, Alt+3, F1, Alt+F4 | menu, skins, file info, about, exit |
| Ctrl+D, Ctrl+T, Ctrl+W, Ctrl+Tab | double size, time played or left, roll up, next window |
| number pad (Num Lock on) | 4 5 6 previous, play, next; 7 9 back, forward; 8 2 volume; 1 3 ten songs back, on; 0 open |

| In the playlist | |
|---|---|
| Enter, Del, Ctrl+Del, Ctrl+Shift+Del | play, remove, keep only the selected, remove all |
| Alt+up, Alt+down | move the selected songs |
| Ctrl+A, Ctrl+I | select all, invert |
| Ctrl+N, Ctrl+O, Ctrl+S | new, open, save list |

| In the equalizer | |
|---|---|
| 1 ... 0, Q ... P | raise, lower a band |
| `` ` ``, Tab | raise, lower the preamp |
| N, A, S | on or off, auto, presets |

`owlwave=1` in `OWLAMP.INI` sends the sound straight to the OwlWave driver. Settings and the playlist are kept in `OWLAMP.INI` and `OWLAMP.M3U`, next to the program.

## Build

`./build.sh` on Linux with [Open Watcom](https://github.com/open-watcom/open-watcom-v2) in `/opt/watcom` (or set `WATCOM`).

| File | |
|---|---|
| `skin.c` | skins: BMP, zip and color files |
| `defskin.c` | the built-in look, drawn at startup |
| `ui.c` | the three windows; does not depend on the system |
| `os2main.c` | Presentation Manager: windows, painting, menus, dialogs, settings |
| `player.c` | decode and output threads, equalizer |
| `mmpm.c` | sound through MMPM/2: a looping playlist in memory |
| `install.c`, `install.rc` | the installer |
| `input.c` | file formats |
| `mp3.c`, `minimp3.h` | the MP3 decoder, [minimp3](https://github.com/lieff/minimp3) |
| `uitest.c` | runs the interface on Linux and writes pictures: `gcc -o uitest uitest.c ui.c skin.c defskin.c -lm` |
| `owlamp.rc`, `owlamp.h` | icon and dialogs |
| `art/mkico.py` | makes the OS/2 icon |

A release: put the new programs into `deploy/`, write `notes/<version>.md`, and push a tag with the version number. GitHub
makes the zip and the release (`.github/workflows/release.yml`).

## License

GPL-2.0, see [LICENSE](LICENSE). The MP3 decoder, `minimp3.h`, is in the public domain (CC0). Winamp is a trademark of its owner; OwlAmp is not connected with it and contains
none of its code or artwork.
