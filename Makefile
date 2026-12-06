CC     ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -O2
CFLAGS += -Iinclude

COMMON = src/common/protocol.c src/common/render.c \
         src/game/deck.c src/game/hand_eval.c src/game/betting.c src/game/game.c
HEADERS = $(wildcard include/*.h)

all: build/server build/client

build/server: src/server/server.c $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ src/server/server.c $(COMMON)

build/client: src/client/client.c $(COMMON) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ src/client/client.c $(COMMON)

clean:
	rm -rf build

.PHONY: all clean
