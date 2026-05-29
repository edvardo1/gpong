CC?=cc
LD=gcc
WFLAGS= \
	-Wall -Wextra -Wpedantic \
	-ggdb \
	-Wshadow -Wstrict-prototypes \
	-Wvla -Werror \
	-std=c11 -pedantic

CFLAGS= \
	-I./include \
	$(WFLAGS) \
	$(shell pkg-config --cflags sdl3) \
	$(EXTRACFLAGS)

LIBS=$(shell pkg-config --libs sdl3) -lm

bin/gpong: obj/gpong.o obj/stb_truetype.o obj/acyacsl.o
	$(LD) $(CFLAGS) -o $@ $^ $(LIBS)

obj/gpong.o: src/gpong.c include/acyacsl.h include/gooey.h include/npfont.h include/npunicode.h obj
	$(CC) $(CFLAGS) -c -o $@ $<

obj/acyacsl.o: src/acyacsl.c include/acyacsl.h obj
	$(CC) $(CFLAGS) -c -o $@ $<

obj/stb_truetype.o: src/stb_truetype.c include/stb_truetype.h obj
	$(CC) $(CFLAGS) -c -o $@ $<

bin:
	mkdir -p bin

obj:
	mkdir -p obj
