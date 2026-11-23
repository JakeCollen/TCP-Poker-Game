
CC = gcc
CFLAGS = -Wall -Wextra -Wpedantic -std=c11 -g -Iinclude
LDFLAGS =

BUILD_DIR = build

GAME_SRC = src/game/game.c \
           src/game/deck.c \
           src/game/hand_eval.c

COMMON_SRC = src/common/protocol.c

CLIENT_SRC = src/client/client.c
SERVER_SRC = src/server/server.c
DECK_TEST_SRC = tests/test_deck.c
TEST_SRC = tests/test_game.c
HAND_TEST_SRC = tests/test_hand_eval.c

GAME_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(GAME_SRC))
COMMON_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(COMMON_SRC))

CLIENT_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(CLIENT_SRC))
SERVER_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(SERVER_SRC))
DECK_TEST_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(DECK_TEST_SRC))
TEST_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(TEST_SRC))
HAND_TEST_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(HAND_TEST_SRC))

.PHONY: all client server test clean

all: test

client: $(BUILD_DIR)/poker_client

server: $(BUILD_DIR)/poker_server

$(BUILD_DIR)/poker_client: $(CLIENT_OBJ) $(COMMON_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/poker_server: $(SERVER_OBJ) $(COMMON_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/test_deck_eval: $(DECK_TEST_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test_hand_eval: $(BUILD_DIR)/test_hand_eval
	./$(BUILD_DIR)/test_hand_eval

$(BUILD_DIR)/test_game: $(TEST_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test: $(BUILD_DIR)/test_game
	./$(BUILD_DIR)/test_game

$(BUILD_DIR)/test_hand_eval: $(HAND_TEST_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test_hand_eval: $(BUILD_DIR)/test_hand_eval
	./$(BUILD_DIR)/test_hand_eval

$(BUILD_DIR)/%.o: %.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
