# frieNDS companion (second screen for supported games)
#   make x86/frieNDS-companion       PC build, links the system SDL2
#   make aarch64/frieNDS-companion   RG DS build; links against a stub so only the device's libSDL2-2.0.so.0 is needed
SDL_CFLAGS ?= -I/usr/include
CFLAGS = -O2 -Wall -Wno-unused-result -Wno-format-truncation -I../libfrieNDS
SRC = main.c draw.c emerald.c ra.c gba.c party_gfx.c emerald_gfx.c actions.c pad.c
x86/frieNDS-companion: $(SRC) draw.h emerald.h charmap.h gba.h party_gfx.h pad.h
	mkdir -p x86 && gcc $(CFLAGS) $(SDL_CFLAGS) -o $@ $(SRC) -lSDL2 -lm
aarch64/libSDL2-2.0.so.0: sdlstub.c
	mkdir -p aarch64 && aarch64-linux-gnu-gcc -shared -fPIC -Wl,-soname,libSDL2-2.0.so.0 -o $@ $<
aarch64/frieNDS-companion: $(SRC) draw.h emerald.h charmap.h gba.h party_gfx.h pad.h aarch64/libSDL2-2.0.so.0
	aarch64-linux-gnu-gcc $(CFLAGS) $(SDL_CFLAGS) -D_REENTRANT -DSDL_DISABLE_IMMINTRIN_H -DSDL_DISABLE_MMINTRIN_H -DSDL_DISABLE_XMMINTRIN_H -DSDL_DISABLE_EMMINTRIN_H -DSDL_DISABLE_PMMINTRIN_H -DSDL_DISABLE_MM3DNOW_H -s -o $@ $(SRC) aarch64/libSDL2-2.0.so.0 -lm
clean:
	rm -rf x86 aarch64
