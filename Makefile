CC = gcc
CFLAGS = -Wall -Wextra -Wpedantic -std=c11 -g -Iinclude
LDFLAGS =

BUILD_DIR = build

GAME_SRC = src/game/game.c \
           src/game/deck.c \
           src/game/hand_eval.c \
           src/game/betting.c

COMMON_SRC = src/common/protocol.c

CLIENT_SRC = src/client/client.c
SERVER_SRC = src/server/server.c
DECK_TEST_SRC = tests/test_deck.c
TEST_SRC = tests/test_game.c
HAND_TEST_SRC = tests/test_hand_eval.c
BETTING_TEST_SRC = tests/test_betting.c
PROTOCOL_TEST_SRC = tests/test_protocol.c

GAME_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(GAME_SRC))
COMMON_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(COMMON_SRC))

CLIENT_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(CLIENT_SRC))
SERVER_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(SERVER_SRC))
DECK_TEST_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(DECK_TEST_SRC))
TEST_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(TEST_SRC))
HAND_TEST_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(HAND_TEST_SRC))
BETTING_TEST_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(BETTING_TEST_SRC))
PROTOCOL_TEST_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(PROTOCOL_TEST_SRC))

.PHONY: all client server test test_deck test_game test_hand_eval test_betting test_protocol smoke clean

# `make` builds the game; `make test` runs every unit test suite;
# `make smoke` runs an end-to-end test against a real server.
all: client server

client: $(BUILD_DIR)/poker_client

server: $(BUILD_DIR)/poker_server

$(BUILD_DIR)/poker_client: $(CLIENT_OBJ) $(COMMON_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/poker_server: $(SERVER_OBJ) $(COMMON_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

# ---- Tests ----

test: test_deck test_hand_eval test_game test_betting test_protocol

$(BUILD_DIR)/test_deck: $(DECK_TEST_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test_deck: $(BUILD_DIR)/test_deck
	./$(BUILD_DIR)/test_deck > /dev/null && echo "Deck test passed."

$(BUILD_DIR)/test_game: $(TEST_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test_game: $(BUILD_DIR)/test_game
	./$(BUILD_DIR)/test_game

$(BUILD_DIR)/test_hand_eval: $(HAND_TEST_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test_hand_eval: $(BUILD_DIR)/test_hand_eval
	./$(BUILD_DIR)/test_hand_eval

$(BUILD_DIR)/test_betting: $(BETTING_TEST_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test_betting: $(BUILD_DIR)/test_betting
	./$(BUILD_DIR)/test_betting

$(BUILD_DIR)/test_protocol: $(PROTOCOL_TEST_OBJ) $(COMMON_OBJ) $(GAME_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

test_protocol: $(BUILD_DIR)/test_protocol
	./$(BUILD_DIR)/test_protocol

smoke: client server
	python3 tests/smoke_test.py

$(BUILD_DIR)/%.o: %.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
