OwlAmp 0.2 - a music player for OS/2 Warp with classic Winamp 2.x skins

INSTALLING
  Run INSTALL.EXE from the folder you unpacked it into (a CD or network drive
  is fine too). Pick a drive and folder, press Install. No CONFIG.SYS changes,
  no restart. Run it again and press Remove to take OwlAmp off; your skins and
  songs stay.
  Without the window:   INSTALL C:\OWLAMP /Q      to remove:   INSTALL /R /Q

SOUND
  Goes through OS/2 multimedia (MMPM/2), so any sound card OS/2 has a driver
  for will do. Press F1 while a song plays to see what is in use.
  On a ThinkPad with the OwlWave driver, owlwave=1 in OWLAMP.INI skips MMPM/2.

PLAYS
  MP3, MP2 and WAV files, and M3U and PLS lists. MP3 needs a Pentium 75 or
  faster.

SKINS
  Put Winamp 2.x skins (folders or .WSZ files) into the SKINS folder, then
  right-click, Skins. None are included.

KEYS
  Z X C V B     previous, play, pause, stop, next
  arrows        5 seconds back or forward, volume up or down
  J, Ctrl+J     jump to a song, jump to a time
  L, Shift+L    open songs, add a folder
  S, R          shuffle, repeat
  Alt+G, Alt+E  equalizer, playlist
  Ctrl+D        double size
  F1, Alt+F4    about, exit
  All of them:  https://github.com/csulaguy/owlamp

Free software under the GNU GPL version 2, see LICENSE.TXT. The MP3 decoder is
minimp3 (public domain). Not connected with Winamp or its owner.
