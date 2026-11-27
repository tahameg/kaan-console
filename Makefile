# Plain make, no pkg-config / CMake. Links only the system EGL, GLESv2, X11 and libm.
CC      ?= cc
CFLAGS  ?= -O2 -std=c11 -Wall -Wextra -Wno-missing-field-initializers -D_POSIX_C_SOURCE=200809L
CPPFLAGS += -Iinclude -Isrc -Isrc/platform
CORE    := src/app.c src/scene.c src/ui2d.c src/models.c src/geom.c src/data.c src/png.c src/obj.c src/platform/egl_context.c
HDRS    := $(wildcard include/*.h src/*.h src/platform/*.h)
FONT    ?= /usr/share/fonts/truetype/noto/NotoSans-Bold.ttf

all: build/kaan-console build/kaan-shots

build/kaan-console: $(CORE) src/main.c src/platform/platform_x11.c $(HDRS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) src/main.c src/platform/platform_x11.c -o $@ -lEGL -lGLESv2 -lX11 -lm

build/kaan-shots: $(CORE) src/shots.c src/platform/platform_headless.c $(HDRS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) src/shots.c src/platform/platform_headless.c -o $@ -lEGL -lGLESv2 -lm

build/bakefont: tools/bakefont.c | build
	$(CC) $(CFLAGS) $< -o $@ -lm

# regenerate the embedded SDF font atlas from a TTF
font: build/bakefont
	build/bakefont $(FONT) > src/font_data.h

shots: build/kaan-shots
	mkdir -p shots && build/kaan-shots shots

build:
	mkdir -p build

clean:
	rm -rf build

.PHONY: all font shots clean
