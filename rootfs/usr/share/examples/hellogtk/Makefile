CC ?= cc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2 -Wall -Wextra

GTK_CFLAGS = $(shell $(PKG_CONFIG) --cflags gtk+-3.0)
GTK_LIBS = $(shell $(PKG_CONFIG) --static --libs gtk+-3.0)

all: hellogtk

hellogtk: hellogtk.c
	$(CC) $(CFLAGS) $(GTK_CFLAGS) -o $@ hellogtk.c $(GTK_LIBS)

clean:
	rm -f hellogtk

.PHONY: all clean
