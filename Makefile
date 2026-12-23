CC      ?= gcc
CFLAGS  ?= -O2 -g -Wall -Wextra -std=c11 -D_GNU_SOURCE -Iinclude
LDFLAGS ?=

SRC = src/policy.c src/audit.c src/module.c src/km.c src/daemon.c src/su.c src/boot_import.c src/kctl.c src/apps.c
OBJ = $(SRC:.c=.o)

BIN = build/rinux

all: $(BIN)

$(BIN): $(OBJ) src/main.o
	@mkdir -p build
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

test: $(BIN)
	./tests/run_tests.sh

clean:
	rm -f $(OBJ) src/main.o $(BIN)

.PHONY: all test clean
