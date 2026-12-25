#!/bin/sh
# build.sh - owlamp.exe with Open Watcom, cross from Linux. Output: out/
# WAV_ONLY: the MP3 decoder is not connected yet.
set -e
cd "$(dirname "$0")"
WATCOM=${WATCOM:-/opt/watcom}; export WATCOM
PATH=$WATCOM/binl64:$PATH; export PATH
INCLUDE=$WATCOM/h:$WATCOM/h/os2; export INCLUDE
mkdir -p out
CF="-q -bt=os2 -bm -5r -mf -fp5 -fpi87 -otexan -s -zq -wx -we -wcd=202 -DWAV_ONLY"
F=
for f in os2main player ui skin defskin input; do wcc386 $CF -fo=out/$f.obj $f.c; F="$F file out/$f.obj"; done
wlink op q system os2v2_pm name out/owlamp.exe op stack=131072 op map=out/owlamp.map $F
wrc -q -bt=os2 -r -fo=out/owlamp.res owlamp.rc
wrc -q -bt=os2 out/owlamp.res out/owlamp.exe
ls -l out/owlamp.exe
