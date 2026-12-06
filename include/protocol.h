/*
 * protocol.h
 *
 * The server's internal message format, the command parser, and helpers for
 * sending and receiving lines over TCP.
 *
 * Players connect with a plain terminal (`nc <host> 8080`). What they type is
 * turned into the commands below; the game events the server produces are
 * passed through render.c, which turns them into the text the player sees.
 *
 * COMMANDS (from what the player types)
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
 * GAME EVENTS (rendered to text before sending)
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
 *
 * Why use text lines internally? Each event is one simple, easy-to-debug
 * line, in the same spirit as HTTP or SMTP. The server builds these lines
 * and then each player's Renderer (render.c) turns them into a readable
 * table before they are sent, so private lines like HOLE are only ever
 * rendered for the one player they are sent to.
 */

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h>
#include <stdbool.h>
#include "poker.h"

#define DEFAULT_PORT 8080           /* TCP port unless one is given on the command line */
#define MAX_LINE 1024               /* longest line a player may send */
#define LINEBUF_SIZE (MAX_LINE * 2) /* room for a full line + start of the next */
#define MAX_NAME_LEN 15
#define MAX_CHAT_LEN 200            /* longer chat messages are cut off */

/* ---- Sending ---------------------------------------------------------- */

/* Send every byte, even when send() only accepts part of it. -1 on error. */
int send_all(int fd, const char *data, int length);
void send_message(int fd, const char *message);

/* ---- Receiving: reassemble lines from a TCP byte stream --------------- */

typedef struct {
    char data[LINEBUF_SIZE];    /* bytes received, not yet split into lines */
    int len;                    /* how many bytes of data[] are in use */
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

/* The kinds of command a player can give (see the list at the top). */
typedef enum {
    CMD_INVALID,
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

/* A parsed command. Only the field for that command type is used. */
typedef struct {
    CommandType type;
    int amount;              /* CMD_RAISE */
    char text[MAX_LINE];     /* CMD_CHAT (the text) */
} Command;

/* Parse one command line. Verbs are case-insensitive. */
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

/* e.g. "Pair of Kings", "Flush (Ace high)", "Full House (Kings over Twos)" */
void describe_hand(HandResult hand, char *out, size_t size);

#endif
