
CC = gcc
CFLAGS = -Wall -Wextra -Wpedantic -std=c11 -g -Iinclude
LDFLAGS =

BUILD_DIR = build

GAME_SRC = src/game/game.c \
           src/game/deck.c \
           src/game/betting.c \
           src/game/hand_eval.c

COMMON_SRC = src/common/protocol.c

CLIENT_SRC = src/client/client.c
SERVER_SRC = src/server/server.c
TEST_SRC = tests/test_game.c

GAME_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(GAME_SRC))
COMMON_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(COMMON_SRC))

CLIENT_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(CLIENT_SRC))
SERVER_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(SERVER_SRC))
TEST_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(TEST_SRC))

.PHONY: all client server test clean

all: client server

client: $(BUILD_DIR)/poker_client

server: $(BUILD_DIR)/poker_server

$(BUILD_DIR)/poker_client: $(CLIENT_OBJ) $(COMMON_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/poker_server: $(SERVER_OBJ) $(COMMON_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/test_game: $(TEST_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test: $(BUILD_DIR)/test_game
	./$(BUILD_DIR)/test_game

$(BUILD_DIR)/%.o: %.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
