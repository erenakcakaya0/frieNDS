SDL_CFLAGS ?= -I/usr/include
CFLAGS = -O2 -fPIC -fvisibility=hidden -Wall -Wno-misleading-indentation -Wno-unused-result -Wno-format-truncation -Wno-stringop-overflow
SRC = hooks.c gfx.c avatar3d.c settings.c input.c cartridge.c keyboard.c account.c display.c
all: x86/libfrieNDS.so aarch64/libfrieNDS.so
x86/libfrieNDS.so: $(SRC) common.h gl.h
	mkdir -p x86 && gcc $(CFLAGS) -shared -Wl,-z,lazy -o $@ $(SRC) -lm -ldl -lpthread
aarch64/libfrieNDS.so: $(SRC) common.h gl.h
	mkdir -p aarch64 && aarch64-linux-gnu-gcc $(CFLAGS) $(SDL_CFLAGS) -D_REENTRANT -DSDL_DISABLE_IMMINTRIN_H -DSDL_DISABLE_MMINTRIN_H -DSDL_DISABLE_XMMINTRIN_H -DSDL_DISABLE_EMMINTRIN_H -DSDL_DISABLE_PMMINTRIN_H -DSDL_DISABLE_MM3DNOW_H -shared -Wl,-z,lazy -s -o $@ $(SRC) -lm -ldl -lpthread
