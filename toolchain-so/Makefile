CC = cc
HOSTCC = cc
CFLAGS = -std=c89 -pedantic -Wall -Wextra -g
CC1SRC = $(wildcard src/*.c)
CC1OBJ = $(CC1SRC:.c=.o)
BITS ?= 64
SELFDIR = build/self
SELFOBJ = $(patsubst src/%.c,$(SELFDIR)/%.o,$(CC1SRC))

all: nircc cc niras nirld

nircc: $(CC1OBJ)
	$(CC) -o $@ $(CC1OBJ)

$(CC1OBJ): src/cc.h

cc: driver/driver.c
	$(HOSTCC) -std=c99 -Wall -Wextra -O1 -o $@ driver/driver.c

niras:
	$(MAKE) -C as CC="$(CC)"
	cp as/niras niras

nirld:
	$(MAKE) -C ld CC="$(CC)"
	cp ld/nirld nirld

clean:
	rm -f src/*.o nircc cc niras nirld
	$(MAKE) -C as clean
	$(MAKE) -C ld clean
	rm -rf build

# nircc test-suite with the host assembler/linker
test: all
	@OPT=-O0 BITS=$(BITS) sh tests/run.sh all
	@OPT=-O1 BITS=$(BITS) sh tests/run.sh all

# nircc test-suite with niras + nirld (static, musl), no host as/ld
test-native: all
	@NATIVE=1 OPT=-O0 NIRAS=./niras NIRLD=./nirld sh tests/run.sh all
	@NATIVE=1 OPT=-O2 NIRAS=./niras NIRLD=./nirld sh tests/run.sh all

test-as: niras
	@sh as/tests/run.sh

test-ld: nirld
	@cd ld && sh tests/run.sh

bootstrap: all
	@BITS=$(BITS) OPT=-O0 sh tools/bootstrap.sh
	@BITS=$(BITS) OPT=-O1 sh tools/bootstrap.sh

# nircc -> niras -> nirld, three stages, no host as/ld
bootstrap-native: all
	@sh tools/bootstrap-native.sh

$(SELFDIR)/%.o: src/%.c src/cc.h nircc cc
	@mkdir -p $(SELFDIR)
	@echo "  SELF $<"
	@./cc -c -m$(BITS) -o $@ $<

self: all $(SELFOBJ)
	@./cc -m$(BITS) -o $(SELFDIR)/nircc $(SELFOBJ)
	@echo "  built $(SELFDIR)/nircc with ./cc (niras + nirld when available)"
	@NIRCC=$(SELFDIR)/nircc BITS=$(BITS) sh tests/run.sh all

check: test test-native test-as test-ld self bootstrap bootstrap-native

.PHONY: all clean test test-native test-as test-ld self bootstrap bootstrap-native check niras nirld
