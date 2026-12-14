include config.mk

BIN = pkg pkgparallel
LIB = pkgbuild pkgadd
OBJ = pkg.o cmd_update.o cmd_query.o cmd_resolve.o cmd_delete.o \
      cmd_install.o common.o

all: $(BIN) $(LIB)

$(OBJ) pkgbuild.o pkgadd.o: common.h config.h
pkg.o cmd_update.o cmd_query.o cmd_resolve.o cmd_delete.o cmd_install.o: cmds.h

.c.o:
	$(CC) $(CFLAGS) -c $<

pkg: $(OBJ)
	$(CC) -o $@ $(OBJ) $(LDFLAGS)

pkgbuild: pkgbuild.o common.o
	$(CC) -o $@ pkgbuild.o common.o $(LDFLAGS)

pkgadd: pkgadd.o common.o
	$(CC) -o $@ pkgadd.o common.o $(LDFLAGS)

pkgparallel: pkgparallel.o
	$(CC) -o $@ pkgparallel.o $(LDFLAGS)

clean:
	rm -f $(BIN) $(LIB) *.o

install: all
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(LIBEXEC)
	cp -f $(BIN) $(DESTDIR)$(PREFIX)/bin
	cp -f $(LIB) $(DESTDIR)$(LIBEXEC)

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/pkg $(DESTDIR)$(PREFIX)/bin/pkgparallel
	rm -rf $(DESTDIR)$(LIBEXEC)

.PHONY: all clean install uninstall
