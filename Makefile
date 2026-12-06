CC     ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -O2
CFLAGS += -Iinclude

COMMON = src/common/protocol.c src/common/render.c \
         src/game/deck.c src/game/hand_eval.c src/game/betting.c src/game/game.c
HEADERS = $(wildcard include/*.h)

all: build/server

build/server: src/server/server.c $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ src/server/server.c $(COMMON)

# Build the server and run every test (see tests/run_tests.sh).
test: build/server
	bash tests/run_tests.sh

clean:
	rm -rf build

.PHONY: all clean test
