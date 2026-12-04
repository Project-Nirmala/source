CC = cc
CFLAGS = -std=c89 -pedantic -Wall -Wextra -g
SRC = $(wildcard src/*.c)
OBJ = $(SRC:.c=.o)

all: niras

niras: $(OBJ)
	$(CC) -o $@ $(OBJ)

$(OBJ): src/as.h
src/itab.o src/insn.o: src/insn.h

clean:
	rm -f src/*.o niras

test: all
	sh tests/run.sh

.PHONY: all clean test
