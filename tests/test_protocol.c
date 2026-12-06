#include <stdio.h>
#include <string.h>
#include "protocol.h"

static int tests_run = 0;
static int tests_passed = 0;

static void check(const char *name, int condition) {
    tests_run++;

    if (condition) {
        tests_passed++;
        printf("PASSED: %s\n", name);
    } else {
        printf("FAILED: %s\n", name);
    }
}

static void test_commands(void) {
    Command cmd;

    check("parse FOLD (case-insensitive)",
          parse_command("fOlD", &cmd) && cmd.type == CMD_FOLD);
    check("parse CHECK with surrounding spaces",
          parse_command("  check  ", &cmd) && cmd.type == CMD_CHECK);
    check("parse CALL / ALLIN / START / TABLE / QUIT",
          parse_command("CALL", &cmd) && cmd.type == CMD_CALL &&
          parse_command("allin", &cmd) && cmd.type == CMD_ALLIN &&
          parse_command("START", &cmd) && cmd.type == CMD_START &&
          parse_command("table", &cmd) && cmd.type == CMD_TABLE &&
          parse_command("quit", &cmd) && cmd.type == CMD_QUIT);
    check("parse RAISE 50",
          parse_command("RAISE 50", &cmd) &&
          cmd.type == CMD_RAISE && cmd.amount == 50);
    check("BET is an alias for RAISE",
          parse_command("bet 25", &cmd) &&
          cmd.type == CMD_RAISE && cmd.amount == 25);
    check("RAISE rejects missing, zero, negative and junk amounts",
          !parse_command("RAISE", &cmd) &&
          !parse_command("RAISE 0", &cmd) &&
          !parse_command("RAISE -5", &cmd) &&
          !parse_command("RAISE 12abc", &cmd) &&
          !parse_command("RAISE 5 6", &cmd));
    check("no-argument commands reject extra words",
          !parse_command("call me later", &cmd) &&
          !parse_command("fold now", &cmd));
    check("parse NAME",
          parse_command("NAME Jake", &cmd) &&
          cmd.type == CMD_NAME && strcmp(cmd.text, "Jake") == 0);
    check("NAME needs exactly one word",
          !parse_command("NAME", &cmd) &&
          !parse_command("NAME two words", &cmd));
    check("parse CHAT keeps the whole message",
          parse_command("CHAT   good luck, everyone!  ", &cmd) &&
          cmd.type == CMD_CHAT &&
          strcmp(cmd.text, "good luck, everyone!") == 0);
    check("empty CHAT, empty line and unknown verb are invalid",
          !parse_command("CHAT", &cmd) &&
          !parse_command("", &cmd) &&
          !parse_command("   ", &cmd) &&
          !parse_command("DANCE", &cmd) &&
          cmd.type == CMD_INVALID);
}

static void test_names(void) {
    check("valid names",
          valid_player_name("Jake") && valid_player_name("a_b-9"));
    check("invalid names",
          !valid_player_name("") &&
          !valid_player_name("has space") &&
          !valid_player_name("semi;colon") &&
          !valid_player_name("abcdefghijklmnop") /* 16 chars */);
}

static void test_linebuf(void) {
    LineBuffer lb;
    char line[MAX_LINE];

    linebuf_init(&lb);

    linebuf_append(&lb, "FOL", 3);
    check("partial line produces nothing yet",
          linebuf_pop(&lb, line, sizeof(line)) == 0);

    linebuf_append(&lb, "D\r\nCHECK\nRAI", 12);
    check("completed line is returned without CRLF",
          linebuf_pop(&lb, line, sizeof(line)) == 1 &&
          strcmp(line, "FOLD") == 0);
    check("second line in the same chunk",
          linebuf_pop(&lb, line, sizeof(line)) == 1 &&
          strcmp(line, "CHECK") == 0);
    check("trailing partial line is kept",
          linebuf_pop(&lb, line, sizeof(line)) == 0);

    linebuf_append(&lb, "SE 40\n", 6);
    check("partial line completes later",
          linebuf_pop(&lb, line, sizeof(line)) == 1 &&
          strcmp(line, "RAISE 40") == 0);

    char big[MAX_LINE + 10];
    memset(big, 'x', sizeof(big));
    linebuf_init(&lb);
    linebuf_append(&lb, big, sizeof(big));
    check("over-long line without newline is an error",
          linebuf_pop(&lb, line, sizeof(line)) == -1);

    linebuf_init(&lb);
    check("append refuses to overflow the buffer",
          !linebuf_append(&lb, big, LINEBUF_SIZE + 1));
}

static void test_cards(void) {
    Card card;
    char text[3];

    int ok = 1;

    for (int suit = HEARTS; suit <= SPADES; suit++) {
        for (int rank = TWO; rank <= ACE; rank++) {
            Card original = { (Suit)suit, (Rank)rank };
            card_to_string(original, text);

            if (!card_from_string(text, &card) ||
                card.rank != original.rank || card.suit != original.suit) {
                ok = 0;
            }
        }
    }

    check("all 52 cards survive a text round trip", ok);

    Card ace_hearts = { HEARTS, ACE };
    Card ten_spades = { SPADES, TEN };
    card_to_string(ace_hearts, text);
    int first = strcmp(text, "AH") == 0;
    card_to_string(ten_spades, text);
    check("card text format", first && strcmp(text, "TS") == 0);

    check("bad card strings are rejected",
          !card_from_string("", &card) &&
          !card_from_string("A", &card) &&
          !card_from_string("1H", &card) &&
          !card_from_string("AX", &card) &&
          !card_from_string("AHH", &card));
}

static void test_describe_hand(void) {
    char text[64];
    HandResult hand = {0};

    hand.rank = ONE_PAIR;
    hand.tiebreakers[0] = KING;
    describe_hand(hand, text, sizeof(text));
    check("describe pair", strcmp(text, "Pair of Kings") == 0);

    hand.rank = FULL_HOUSE;
    hand.tiebreakers[0] = SIX;
    hand.tiebreakers[1] = TWO;
    describe_hand(hand, text, sizeof(text));
    check("describe full house",
          strcmp(text, "Full House (Sixes over Twos)") == 0);

    hand.rank = STRAIGHT;
    hand.tiebreakers[0] = FIVE;
    describe_hand(hand, text, sizeof(text));
    check("describe wheel straight",
          strcmp(text, "Straight (Five high)") == 0);

    hand.rank = ROYAL_FLUSH;
    describe_hand(hand, text, sizeof(text));
    check("describe royal flush", strcmp(text, "Royal Flush") == 0);
}

int main(void) {
    printf("\n========== PROTOCOL TESTS ==========\n\n");

    test_commands();
    test_names();
    test_linebuf();
    test_cards();
    test_describe_hand();

    printf("\n====================================\n");
    printf("Results: %d/%d tests passed\n", tests_passed, tests_run);
    printf("====================================\n");

    return tests_passed == tests_run ? 0 : 1;
}
