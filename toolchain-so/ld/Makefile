CC = cc
CFLAGS = -std=c89 -pedantic -Wall -Wextra -g
SRC = $(wildcard src/*.c)
OBJ = $(SRC:.c=.o)

all: nirld

nirld: $(OBJ)
	$(CC) -o $@ $(OBJ)

$(OBJ): src/ld.h src/nelf.h

clean:
	rm -f src/*.o nirld

test: all
	sh tests/run.sh

.PHONY: all clean test
