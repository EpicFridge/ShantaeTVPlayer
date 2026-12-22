#!/bin/sh
# Needs mingw-w64. On Windows (MSYS2) use windres and gcc instead.
P=x86_64-w64-mingw32-
${P}windres app.rc app.o && ${P}gcc -O2 -s -static -municode -mwindows -o ShantaeTV.exe win.c pad.c core.c app.o -lhid -lwinmm -lgdi32 -lm
