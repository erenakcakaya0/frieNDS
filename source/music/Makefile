# frieNDS music (player, app and in-game panel in one program)
#   make x86/frieNDS-music       PC build, links the system SDL2
#   make aarch64/frieNDS-music   RG DS build; links against a stub so only the device's libSDL2-2.0.so.0 is needed
SDL_CFLAGS ?= -I/usr/include
CFLAGS = -O2 -Wall -Wno-unused-result -Wno-format-truncation -Wno-unused-function -I../libfrieNDS -I../companion
SRC = main.c player.c decode.c tags.c ../companion/draw.c ../companion/pad.c
HDR = music.h decode.h tags.h ../companion/draw.h ../companion/pad.h
x86/frieNDS-music: $(SRC) $(HDR)
	mkdir -p x86 && gcc $(CFLAGS) $(SDL_CFLAGS) -o $@ $(SRC) -lSDL2 -lm -ldl -lpthread
aarch64/libSDL2-2.0.so.0: sdlstub.c
	mkdir -p aarch64 && aarch64-linux-gnu-gcc -shared -fPIC -Wl,-soname,libSDL2-2.0.so.0 -o $@ $<
aarch64/frieNDS-music: $(SRC) $(HDR) aarch64/libSDL2-2.0.so.0
	aarch64-linux-gnu-gcc $(CFLAGS) $(SDL_CFLAGS) -D_REENTRANT -DSDL_DISABLE_IMMINTRIN_H -DSDL_DISABLE_MMINTRIN_H -DSDL_DISABLE_XMMINTRIN_H -DSDL_DISABLE_EMMINTRIN_H -DSDL_DISABLE_PMMINTRIN_H -DSDL_DISABLE_MM3DNOW_H -s -o $@ $(SRC) aarch64/libSDL2-2.0.so.0 -lm -ldl -lpthread
clean:
	rm -rf x86 aarch64
