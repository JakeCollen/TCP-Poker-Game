/*
 * protocol.h
 *
 * Everything the client and server must agree on: the wire format, the
 * command parser, and small helpers for sending and receiving lines.
 *
 * The protocol is plain text, one message per line ('\n' terminated), so it
 * can be tested by hand with `nc localhost 8080`.
 *
 * CLIENT -> SERVER
 *   NAME <name>        join the table (1-15 chars: letters, digits, _ -)
 *   START              host only: start the game (needs 2+ named players)
 *   FOLD
 *   CHECK
 *   CALL
 *   RAISE <amount>     raise TO <amount> total this street (BET is an alias)
 *   ALLIN
 *   CHAT <text>
 *   TABLE              resend the table snapshot
 *   QUIT
 *
 * SERVER -> CLIENT
 *   WELCOME <id>
 *   NAMEOK <name>
 *   MSG <text>                          notice for everybody
 *   ERROR <text>                        private error
 *   CHAT <name> <text>
 *   HAND <number> <dealer>              a new hand begins
 *   HOLE <card> <card>                  private: your hole cards
 *   TABLE <stage> <pot> <bet> <dealer> <sb> <bb> <turn> <count>
 *   SEAT <index> <name> <chips> <bet> <ACTIVE|FOLDED|ALLIN>   (x count)
 *   BOARD <cards...>|-                  community cards
 *   ENDTABLE
 *   YOURTURN <to_call> <min_raise_to> <max_raise_to> <seconds>   private
 *   ACTION <name> FOLD|CHECK|CALL <n>|BET <n>|RAISE <n> [ALLIN]
 *   REVEAL <name> <card> <card> <hand description>
 *   WIN <name> <amount> [hand description]
 *   OUT <name>                          eliminated
 *   GAMEOVER <winner>
 *
 * Cards are two characters, rank then suit: 2-9 T J Q K A, and H D C S
 * (for example "AH" or "TD").
 */

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h>
#include <stdbool.h>
#include "poker.h"

#define DEFAULT_PORT 8080
#define MAX_LINE 1024
#define LINEBUF_SIZE (MAX_LINE * 2)
#define MAX_NAME_LEN 15
#define MAX_CHAT_LEN 200

/* ---- Sending ---------------------------------------------------------- */

/* Send every byte, even when send() only accepts part of it. -1 on error. */
int send_all(int fd, const char *data, int length);
void send_message(int fd, const char *message);

/* ---- Receiving: reassemble lines from a TCP byte stream --------------- */

typedef struct {
    char data[LINEBUF_SIZE];
    int len;
} LineBuffer;

void linebuf_init(LineBuffer *lb);

/* Append received bytes. Returns false if the buffer would overflow. */
bool linebuf_append(LineBuffer *lb, const char *bytes, int count);

/*
 * Remove one complete line (without "\r\n") into `line`.
 * Returns 1 if a line was produced, 0 if more data is needed,
 * -1 if the pending line is longer than MAX_LINE.
 */
int linebuf_pop(LineBuffer *lb, char *line, size_t size);

/* ---- Parsing ---------------------------------------------------------- */

typedef enum {
    CMD_INVALID,
    CMD_NAME,
    CMD_START,
    CMD_FOLD,
    CMD_CHECK,
    CMD_CALL,
    CMD_RAISE,
    CMD_ALLIN,
    CMD_CHAT,
    CMD_TABLE,
    CMD_QUIT
} CommandType;

typedef struct {
    CommandType type;
    int amount;              /* CMD_RAISE */
    char text[MAX_LINE];     /* CMD_NAME (the name) and CMD_CHAT (the text) */
} Command;

/* Parse one client line. Verbs are case-insensitive. */
bool parse_command(const char *line, Command *cmd);
bool valid_player_name(const char *name);

/* Split off the next space-separated token (modifies the string). */
char *next_token(char **cursor);
char *skip_spaces(char *s);
bool str_ieq(const char *a, const char *b);

/* ---- Cards and names -------------------------------------------------- */

void card_to_string(Card card, char out[3]);
bool card_from_string(const char *text, Card *card);
const char *stage_name(GameStage stage);
const char *hand_rank_name(HandRank rank);

/* e.g. "Pair of Kings", "Flush (Ace high)", "Full House (Kings over Twos)" */
void describe_hand(HandResult hand, char *out, size_t size);

#endif
