#!/bin/sh
# build.sh - owlamp.exe with Open Watcom, cross from Linux. Output: out/
set -e
cd "$(dirname "$0")"
WATCOM=${WATCOM:-/opt/watcom}; export WATCOM
PATH=$WATCOM/binl64:$PATH; export PATH
INCLUDE=$WATCOM/h:$WATCOM/h/os2; export INCLUDE
mkdir -p out
CF="-q -bt=os2 -bm -5r -mf -fp5 -fpi87 -otexan -s -zq -wx -we -wcd=202"
F=
for f in os2main player mmpm ui skin defskin input; do wcc386 $CF -fo=out/$f.obj $f.c; F="$F file out/$f.obj"; done
# -sg: the decoder has 16K of locals, and OS/2 commits a stack only page by page
wcc386 -q -bt=os2 -bm -5r -mf -fp5 -fpi87 -otexan -s -sg -zq -za99 -w0 -fo=out/mp3.obj mp3.c; F="$F file out/mp3.obj"
wlink op q system os2v2_pm name out/owlamp.exe op stack=131072 op map=out/owlamp.map $F
wrc -q -bt=os2 -r -fo=out/owlamp.res owlamp.rc
wrc -q -bt=os2 out/owlamp.res out/owlamp.exe
ls -l out/owlamp.exe
wcc386 $CF -fo=out/install.obj install.c
wlink op q system os2v2_pm name out/install.exe op stack=65536 file out/install.obj
wrc -q -bt=os2 -r -fo=out/install.res install.rc
wrc -q -bt=os2 out/install.res out/install.exe
ls -l out/install.exe
