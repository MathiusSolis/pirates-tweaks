# PiratesTweaks: build with the i686 MinGW-w64 toolchain (Arch/CachyOS: pacman -S mingw-w64-gcc python)
CC      = i686-w64-mingw32-gcc
PYTHON  = python3
CFLAGS  = -O2 -Wall -Wextra
LDFLAGS = -shared -s -static-libgcc
VERSION = 1.1

all: PiratesTweaks.asi

PiratesTweaks.asi: src/piratestweaks.c src/caves.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ src/piratestweaks.c -lm -ldinput8 -ldxguid

dist: PiratesTweaks.asi
	@mkdir -p dist
	$(PYTHON) -c "import zipfile; z=zipfile.ZipFile('dist/PiratesTweaks-$(VERSION).zip','w',zipfile.ZIP_DEFLATED); [z.write(f) for f in ('PiratesTweaks.asi','PiratesTweaks.ini','PiratesTweaks-launch.sh','README.md','README.es.md','LICENSE')]; z.close()"
	@echo "dist/PiratesTweaks-$(VERSION).zip"

clean:
	rm -rf PiratesTweaks.asi dist

.PHONY: all dist clean
