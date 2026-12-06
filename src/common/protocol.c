/*
 * protocol.c -- code shared by the poker client and server.
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>

#include "protocol.h"

/* macOS has no MSG_NOSIGNAL; main() ignores SIGPIPE there instead. */
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

/* ---- Sending ---------------------------------------------------------- */

// Send all bytes, including when send() sends only part
int send_all(int fd, const char *data, int length) {
    int total = 0;

    while (total < length) {
        int n = send(fd, data + total,
                     length - total, MSG_NOSIGNAL);

        if (n <= 0)
            return -1;

        total += n;
    }

    return 0;
}

void send_message(int fd, const char *message) {
    send_all(fd, message, (int)strlen(message));
}

/* ---- Line buffering --------------------------------------------------- */

void linebuf_init(LineBuffer *lb) {
    lb->len = 0;
}

bool linebuf_append(LineBuffer *lb, const char *bytes, int count) {
    if (count < 0 || lb->len + count > LINEBUF_SIZE) {
        return false;
    }

    memcpy(lb->data + lb->len, bytes, (size_t)count);
    lb->len += count;

    return true;
}

int linebuf_pop(LineBuffer *lb, char *line, size_t size) {
    int newline = -1;

    for (int i = 0; i < lb->len; i++) {
        if (lb->data[i] == '\n') {
            newline = i;
            break;
        }
    }

    if (newline < 0) {
        return lb->len >= MAX_LINE ? -1 : 0;
    }

    if (newline >= MAX_LINE) {
        return -1;
    }

    int length = newline;

    if (length > 0 && lb->data[length - 1] == '\r') {
        length--;
    }

    if ((size_t)length >= size) {
        length = (int)size - 1;
    }

    memcpy(line, lb->data, (size_t)length);
    line[length] = '\0';

    memmove(lb->data, lb->data + newline + 1,
            (size_t)(lb->len - newline - 1));
    lb->len -= newline + 1;

    return 1;
}

/* ---- Tokenizing and parsing ------------------------------------------- */

char *skip_spaces(char *s) {
    while (*s == ' ' || *s == '\t') {
        s++;
    }

    return s;
}

char *next_token(char **cursor) {
    char *s = skip_spaces(*cursor);

    if (*s == '\0') {
        *cursor = s;
        return NULL;
    }

    char *start = s;

    while (*s != '\0' && *s != ' ' && *s != '\t') {
        s++;
    }

    if (*s != '\0') {
        *s = '\0';
        s++;
    }

    *cursor = s;
    return start;
}

bool str_ieq(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }

        a++;
        b++;
    }

    return *a == *b;
}

static bool parse_amount(const char *text, int *amount) {
    char *end;
    long value = strtol(text, &end, 10);

    if (*text == '\0' || *end != '\0' || value < 1 || value > 1000000000L) {
        return false;
    }

    *amount = (int)value;
    return true;
}

bool valid_player_name(const char *name) {
    size_t length = strlen(name);

    if (length < 1 || length > MAX_NAME_LEN) {
        return false;
    }

    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)name[i];

        if (!isalnum(c) && c != '_' && c != '-') {
            return false;
        }
    }

    return true;
}

bool parse_command(const char *line, Command *cmd) {
    char work[MAX_LINE];

    memset(cmd, 0, sizeof(*cmd));
    cmd->type = CMD_INVALID;

    if (line == NULL) {
        return false;
    }

    strncpy(work, line, sizeof(work) - 1);
    work[sizeof(work) - 1] = '\0';

    char *cursor = work;
    char *verb = next_token(&cursor);

    if (verb == NULL) {
        return false;
    }

    if (str_ieq(verb, "NAME")) {
        char *name = next_token(&cursor);

        if (name == NULL || next_token(&cursor) != NULL) {
            return false;
        }

        cmd->type = CMD_NAME;
        strncpy(cmd->text, name, sizeof(cmd->text) - 1);
        return true;
    }

    if (str_ieq(verb, "CHAT")) {
        char *text = skip_spaces(cursor);
        size_t length = strlen(text);

        while (length > 0 && (text[length - 1] == ' ' ||
                              text[length - 1] == '\t')) {
            text[--length] = '\0';
        }

        if (length == 0) {
            return false;
        }

        cmd->type = CMD_CHAT;
        strncpy(cmd->text, text, sizeof(cmd->text) - 1);
        return true;
    }

    if (str_ieq(verb, "RAISE") || str_ieq(verb, "BET")) {
        char *amount = next_token(&cursor);

        if (amount == NULL || next_token(&cursor) != NULL ||
            !parse_amount(amount, &cmd->amount)) {
            return false;
        }

        cmd->type = CMD_RAISE;
        return true;
    }

    /* Everything else takes no arguments. */
    CommandType type = CMD_INVALID;

    if (str_ieq(verb, "START"))      type = CMD_START;
    else if (str_ieq(verb, "FOLD"))  type = CMD_FOLD;
    else if (str_ieq(verb, "CHECK")) type = CMD_CHECK;
    else if (str_ieq(verb, "CALL"))  type = CMD_CALL;
    else if (str_ieq(verb, "ALLIN")) type = CMD_ALLIN;
    else if (str_ieq(verb, "TABLE")) type = CMD_TABLE;
    else if (str_ieq(verb, "QUIT"))  type = CMD_QUIT;

    if (type == CMD_INVALID || next_token(&cursor) != NULL) {
        return false;
    }

    cmd->type = type;
    return true;
}

/* ---- Cards and hand names --------------------------------------------- */

static const char RANK_CHARS[] = "23456789TJQKA";
static const char SUIT_CHARS[] = "HDCS";

void card_to_string(Card card, char out[3]) {
    out[0] = RANK_CHARS[card.rank - TWO];
    out[1] = SUIT_CHARS[card.suit];
    out[2] = '\0';
}

bool card_from_string(const char *text, Card *card) {
    if (text == NULL || strlen(text) != 2) {
        return false;
    }

    const char *rank = strchr(RANK_CHARS, toupper((unsigned char)text[0]));
    const char *suit = strchr(SUIT_CHARS, toupper((unsigned char)text[1]));

    if (rank == NULL || suit == NULL) {
        return false;
    }

    card->rank = (Rank)(TWO + (rank - RANK_CHARS));
    card->suit = (Suit)(suit - SUIT_CHARS);
    return true;
}

const char *stage_name(GameStage stage) {
    switch (stage) {
        case PREFLOP:  return "PREFLOP";
        case FLOP:     return "FLOP";
        case TURN:     return "TURN";
        case RIVER:    return "RIVER";
        case SHOWDOWN: return "SHOWDOWN";
    }

    return "UNKNOWN";
}

const char *hand_rank_name(HandRank rank) {
    switch (rank) {
        case HIGH_CARD:       return "High Card";
        case ONE_PAIR:        return "One Pair";
        case TWO_PAIR:        return "Two Pair";
        case THREE_OF_A_KIND: return "Three of a Kind";
        case STRAIGHT:        return "Straight";
        case FLUSH:           return "Flush";
        case FULL_HOUSE:      return "Full House";
        case FOUR_OF_A_KIND:  return "Four of a Kind";
        case STRAIGHT_FLUSH:  return "Straight Flush";
        case ROYAL_FLUSH:     return "Royal Flush";
    }

    return "Unknown";
}

static const char *rank_singular(int rank) {
    static const char *names[] = {
        "Two", "Three", "Four", "Five", "Six", "Seven", "Eight",
        "Nine", "Ten", "Jack", "Queen", "King", "Ace"
    };

    if (rank < TWO || rank > ACE) return "?";
    return names[rank - TWO];
}

static const char *rank_plural(int rank) {
    static const char *names[] = {
        "Twos", "Threes", "Fours", "Fives", "Sixes", "Sevens", "Eights",
        "Nines", "Tens", "Jacks", "Queens", "Kings", "Aces"
    };

    if (rank < TWO || rank > ACE) return "?";
    return names[rank - TWO];
}

void describe_hand(HandResult hand, char *out, size_t size) {
    const int *t = hand.tiebreakers;

    switch (hand.rank) {
        case HIGH_CARD:
            snprintf(out, size, "High Card (%s)", rank_singular(t[0]));
            break;
        case ONE_PAIR:
            snprintf(out, size, "Pair of %s", rank_plural(t[0]));
            break;
        case TWO_PAIR:
            snprintf(out, size, "Two Pair (%s and %s)",
                     rank_plural(t[0]), rank_plural(t[1]));
            break;
        case THREE_OF_A_KIND:
            snprintf(out, size, "Three of a Kind (%s)", rank_plural(t[0]));
            break;
        case STRAIGHT:
            snprintf(out, size, "Straight (%s high)", rank_singular(t[0]));
            break;
        case FLUSH:
            snprintf(out, size, "Flush (%s high)", rank_singular(t[0]));
            break;
        case FULL_HOUSE:
            snprintf(out, size, "Full House (%s over %s)",
                     rank_plural(t[0]), rank_plural(t[1]));
            break;
        case FOUR_OF_A_KIND:
            snprintf(out, size, "Four of a Kind (%s)", rank_plural(t[0]));
            break;
        case STRAIGHT_FLUSH:
            snprintf(out, size, "Straight Flush (%s high)",
                     rank_singular(t[0]));
            break;
        case ROYAL_FLUSH:
            snprintf(out, size, "Royal Flush");
            break;
    }
}
