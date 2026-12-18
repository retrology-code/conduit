# Conduit for Linux/X11. Needs libX11, libGL (Mesa) headers.
CC ?= cc
CFLAGS ?= -O2 -Wall -std=c99 -D_DEFAULT_SOURCE
CORE = ../core/engine.c ../core/geometry.c ../core/scene.c ../core/render_gl11.c

conduit: conduit_x11.c $(CORE) ../core/conduit.h ../core/render_gl11.h
	$(CC) $(CFLAGS) -o $@ conduit_x11.c $(CORE) -lGL -lX11 -lm

test: ../core/test_core.c
	$(CC) $(CFLAGS) -o test_core ../core/test_core.c ../core/engine.c ../core/geometry.c ../core/scene.c -lm && ./test_core

install: conduit
	install -Dm755 conduit $(DESTDIR)/usr/local/bin/conduit
	install -Dm644 conduit.xml $(DESTDIR)/usr/share/xscreensaver/config/conduit.xml

clean:
	rm -f conduit test_core
