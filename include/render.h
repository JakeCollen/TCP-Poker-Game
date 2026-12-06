/*
 * render.h
 *
 * Turns the server's game events into text a person can read (the table,
 * your cards, "Ben raises to 40", ...). The server keeps one Renderer per
 * player and sends them the result, so players only need `nc` or telnet.
 */

#ifndef RENDER_H
#define RENDER_H

#include <stddef.h>
#include <stdbool.h>
#include "poker.h"
#include "protocol.h"

typedef struct {
    char name[MAX_NAME_LEN + 1];
    int chips;
    int bet;
    char status[8];
} SeatView;

typedef struct {
    char stage[16];
    int pot;
    int current_bet;
    int dealer;
    int small_blind;
    int big_blind;
    int turn;
    int count;
    SeatView seats[MAX_PLAYERS];
    int seats_read;
    char board[MAX_COMMUNITY_CARDS][3];
    int board_count;
    bool receiving;         /* between TABLE and ENDTABLE */
} TableView;

typedef struct {
    char my_name[MAX_NAME_LEN + 1];
    char hole[HOLE_CARDS][3];
    bool have_hole;
    TableView table;
} Renderer;

void renderer_init(Renderer *r);

/*
 * Feed one protocol line (it is modified). The text to show, possibly empty
 * or several lines, is written to `out` (always '\0'-terminated).
 */
void renderer_feed(Renderer *r, char *line, char *out, size_t size);

#endif
