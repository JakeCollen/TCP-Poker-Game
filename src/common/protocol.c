/*
 * protocol.c -- message format, line buffering and parsing for the server.
 *
 * The networking "plumbing" shared by the server:
 *   - send_all():   make sure every byte of a message is written to the socket
 *   - LineBuffer:   rebuild whole lines from the TCP byte stream
 *   - parsing:      turn a line of text into a Command
 *   - card / hand names for display
 */

/*
 * Compiling with -std=c11 hides non-standard-C declarations. This asks the
 * system headers to also declare the POSIX (Unix) ones we rely on.
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>

#include "protocol.h"

/*
 * MSG_NOSIGNAL tells send() not to raise SIGPIPE if the other side has
 * closed the connection; send() just returns an error instead. Linux has
 * it; macOS does not, so there it is defined as 0 and the server relies on
 * ignoring SIGPIPE in main() instead.
 */
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

/* ---- Sending ---------------------------------------------------------- */

/*
 * Send all bytes, even when send() only sends part of them.
 *
 * TCP gives no guarantee that one send() call writes everything: if the
 * kernel's socket buffer is nearly full it may accept only some bytes and
 * return that count. So we loop, advancing past what was sent, until the
 * whole message is out. Returns -1 if the connection fails.
 */
int send_all(int fd, const char *data, int length) {
    int total = 0;

    while (total < length) {
        // Try to send what is left; n is how many bytes the kernel accepted.
        int n = send(fd, data + total,
                     length - total, MSG_NOSIGNAL);

        // -1 = error (e.g. the player disconnected); stop trying.
        if (n <= 0)
            return -1;

        total += n;
    }

    return 0;
}

/* Convenience wrapper: send a C string (without its '\0'). */
void send_message(int fd, const char *message) {
    send_all(fd, message, (int)strlen(message));
}

/* ---- Line buffering --------------------------------------------------- */

/*
 * Line buffering.
 *
 * TCP is a byte STREAM, not a sequence of messages. If a player types
 * "call" and presses Enter, one recv() might return "ca", the next "ll\r\n";
 * or two quick lines might arrive together in one recv(). Each player
 * therefore has a LineBuffer: received bytes are appended to it, and
 * complete lines (ending in '\n') are taken off the front one at a time.
 */
void linebuf_init(LineBuffer *lb) {
    lb->len = 0;
}

/* Add newly received bytes to the end of the buffer. Returns false if they
 * do not fit (someone sent a huge amount without a newline); the server
 * then disconnects that player. */
bool linebuf_append(LineBuffer *lb, const char *bytes, int count) {
    if (count < 0 || lb->len + count > LINEBUF_SIZE) {
        return false;
    }

    memcpy(lb->data + lb->len, bytes, (size_t)count);
    lb->len += count;

    return true;
}

/* Take one complete line off the front of the buffer, if there is one.
 * Returns 1 = got a line, 0 = no full line yet (wait for more data),
 * -1 = line too long. */
int linebuf_pop(LineBuffer *lb, char *line, size_t size) {
    int newline = -1;

    for (int i = 0; i < lb->len; i++) {
        if (lb->data[i] == '\n') {
            newline = i;
            break;
        }
    }

    // No newline yet: the line is still arriving. If the buffer is already
    // full without one, the "line" is too long.
    if (newline < 0) {
        return lb->len >= MAX_LINE ? -1 : 0;
    }

    if (newline >= MAX_LINE) {
        return -1;
    }

    int length = newline;

    // nc/telnet may end lines with "\r\n"; drop the '\r' as well.
    if (length > 0 && lb->data[length - 1] == '\r') {
        length--;
    }

    if ((size_t)length >= size) {
        length = (int)size - 1;
    }

    memcpy(line, lb->data, (size_t)length);
    line[length] = '\0';

    // Shift the remaining bytes (the start of the next line, if any) to the
    // front of the buffer. memmove is used because the regions overlap.
    memmove(lb->data, lb->data + newline + 1,
            (size_t)(lb->len - newline - 1));
    lb->len -= newline + 1;

    return 1;
}

/* ---- Tokenizing and parsing ------------------------------------------- */

/* Return a pointer to the first character that is not a space or tab. */
char *skip_spaces(char *s) {
    while (*s == ' ' || *s == '\t') {
        s++;
    }

    return s;
}

/*
 * Split off the next word. Works like a simpler strtok(): it writes a '\0'
 * after the word and moves *cursor past it, so calling it repeatedly
 * returns each word in turn. Returns NULL when there are no words left.
 */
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

/* Case-insensitive string equality ("CALL" == "call"). */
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

/* Parse a positive whole number for a raise. strtol reports where it
 * stopped in `end`; if that is not the end of the text, there was junk
 * after the number (e.g. "40abc"), so it is rejected. */
static bool parse_amount(const char *text, int *amount) {
    char *end;
    long value = strtol(text, &end, 10);

    if (*text == '\0' || *end != '\0' || value < 1 || value > 1000000000L) {
        return false;
    }

    *amount = (int)value;
    return true;
}

/* Names are 1-15 characters: letters, digits, _ or -. No spaces or symbols,
 * so a name is always one word and is safe to print. */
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

/*
 * Turn one line of text into a Command. The server's input handler
 * (server.c: handle_line) converts what a player types into one of these
 * lines first, e.g. "raise 40" -> "RAISE 40". Returns false if the line
 * is not a valid command.
 */
bool parse_command(const char *line, Command *cmd) {
    char work[MAX_LINE];

    memset(cmd, 0, sizeof(*cmd));
    cmd->type = CMD_INVALID;

    if (line == NULL) {
        return false;
    }

    // Work on a copy, because next_token() modifies the string.
    strncpy(work, line, sizeof(work) - 1);
    work[sizeof(work) - 1] = '\0';

    char *cursor = work;
    char *verb = next_token(&cursor);

    if (verb == NULL) {
        return false;
    }

    // CHAT keeps the whole rest of the line (spaces included) as the message.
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

    // RAISE/BET need exactly one number after them.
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

/*
 * Cards as two characters: rank then suit, e.g. "AH" = Ace of Hearts,
 * "TD" = Ten of Diamonds. The position of a character in these strings
 * gives its enum value.
 */
static const char RANK_CHARS[] = "23456789TJQKA";
static const char SUIT_CHARS[] = "HDCS";

/* Card -> "AH". rank - TWO turns 2..14 into the index 0..12. */
void card_to_string(Card card, char out[3]) {
    out[0] = RANK_CHARS[card.rank - TWO];
    out[1] = SUIT_CHARS[card.suit];
    out[2] = '\0';
}

/* "AH" -> Card. strchr finds the character in the table above; subtracting
 * the start of the table gives its index. */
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

/* Name of a street, used in the TABLE game event. */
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

/* Rank names for hand descriptions: "Ace" (singular) and "Aces" (plural). */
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

/* Human-readable hand name shown at showdown, e.g. "Pair of Kings" or
 * "Full House (Kings over Twos)". t[] are the tiebreakers from
 * evaluate_hand(): t[0] is the main rank of the hand. */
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
