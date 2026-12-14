CC       = cc
HOSTCC   = cc
GCC_COMPAT = 0
COMPAT_0 =
COMPAT_1 = -DNIRCC_GCC_COMPAT
CFLAGS   = -std=c89 -pedantic -Wall -Wextra -g $(COMPAT_$(GCC_COMPAT))
DRVFLAGS = $(COMPAT_$(GCC_COMPAT))
PREFIX   = /usr/local
BITS     = 64
SELFDIR  = build/self

CC1SRC = src/gen.c src/lex.c src/main.c src/parse.c src/peep.c \
         src/pp.c src/target.c src/type.c src/util.c
CC1OBJ = src/gen.o src/lex.o src/main.o src/parse.o src/peep.o \
         src/pp.o src/target.o src/type.o src/util.o

.SUFFIXES: .c .o

all: nircc cc

nircc: $(CC1OBJ)
	$(CC) -o $@ $(CC1OBJ)

.c.o:
	$(CC) $(CFLAGS) -c -o $@ $<

$(CC1OBJ): src/cc.h

cc: driver/driver.c
	$(HOSTCC) -std=c99 -Wall -Wextra -O1 $(DRVFLAGS) -o $@ driver/driver.c

install: all
	mkdir -p $(PREFIX)/bin
	cp nircc $(PREFIX)/bin/nircc
	cp cc $(PREFIX)/bin/cc

clean:
	rm -f $(CC1OBJ) nircc cc
	rm -rf build

test: all
	@OPT=-O0 BITS=$(BITS) sh tests/run.sh all
	@OPT=-O1 BITS=$(BITS) sh tests/run.sh all

bootstrap: all
	@BITS=$(BITS) OPT=-O0 sh tools/bootstrap.sh
	@BITS=$(BITS) OPT=-O1 sh tools/bootstrap.sh

self: all
	mkdir -p $(SELFDIR)
	for f in $(CC1SRC); do \
		obj="$(SELFDIR)/$${f#src/}"; \
		obj="$${obj%.c}.o"; \
		echo "  SELF $$f"; \
		./cc -c -m$(BITS) -o "$$obj" "$$f" || exit 1; \
	done
	./cc -m$(BITS) -o $(SELFDIR)/nircc $(SELFDIR)/*.o
	@echo "  built $(SELFDIR)/nircc with ./cc"
	@NIRCC=$(SELFDIR)/nircc BITS=$(BITS) sh tests/run.sh all

check: test self bootstrap

.PHONY: all install clean test self bootstrap check

