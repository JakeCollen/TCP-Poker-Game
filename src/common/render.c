/*
 * render.c -- protocol lines -> human readable text. See render.h.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "render.h"

/* ---- Output buffer helper --------------------------------------------- */

typedef struct {
    char *buf;
    size_t size;
    size_t len;
} Out;

static void put(Out *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void put(Out *o, const char *fmt, ...) {
    if (o->len + 1 >= o->size) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(o->buf + o->len, o->size - o->len, fmt, args);
    va_end(args);

    if (n > 0) {
        o->len += (size_t)n;

        if (o->len >= o->size) {
            o->len = o->size - 1;
        }
    }
}

/* ---- Cards ------------------------------------------------------------- */

static void put_card(Out *o, const Renderer *r, const char *code) {
    static const char *symbols[] = { "\xE2\x99\xA5", "\xE2\x99\xA6",
                                     "\xE2\x99\xA3", "\xE2\x99\xA0" };
    static const char letters[] = "hdcs";
    Card card;

    if (!card_from_string(code, &card)) {
        put(o, "%s", code);
        return;
    }

    bool red = card.suit == HEARTS || card.suit == DIAMONDS;
    const char *rank = code[0] == 'T' ? "10" : NULL;

    if (r->color && red) put(o, "\033[31m");

    if (rank) put(o, "10"); else put(o, "%c", code[0]);

    if (r->unicode) put(o, "%s", symbols[card.suit]);
    else            put(o, "%c", letters[card.suit]);

    if (r->color && red) put(o, "\033[0m");
}

static void put_cards(Out *o, const Renderer *r, char cards[][3], int count) {
    for (int i = 0; i < count; i++) {
        if (i > 0) put(o, " ");
        put_card(o, r, cards[i]);
    }
}

static const char *pretty_stage(const char *stage) {
    if (strcmp(stage, "PREFLOP") == 0) return "Pre-flop";
    if (strcmp(stage, "FLOP") == 0) return "Flop";
    if (strcmp(stage, "TURN") == 0) return "Turn";
    if (strcmp(stage, "RIVER") == 0) return "River";
    if (strcmp(stage, "SHOWDOWN") == 0) return "Showdown";
    return stage;
}

/* ---- Table ------------------------------------------------------------- */

static void put_table(Out *o, const Renderer *r) {
    const TableView *t = &r->table;

    put(o, "\n========== %s | Pot: %d | Bet to match: %d ==========\n",
        pretty_stage(t->stage), t->pot, t->current_bet);

    put(o, "Board: ");
    if (t->board_count == 0) {
        put(o, "(no cards yet)");
    } else {
        put_cards(o, r, (char (*)[3])t->board, t->board_count);
    }
    put(o, "\n\n");

    for (int i = 0; i < t->seats_read; i++) {
        const SeatView *seat = &t->seats[i];
        char roles[16] = "";

        if (i == t->dealer) strcat(roles, "D");
        if (i == t->small_blind) strcat(roles, roles[0] ? "/SB" : "SB");
        if (i == t->big_blind) strcat(roles, roles[0] ? "/BB" : "BB");

        put(o, " %c %-6s %-15s %6d chips", i == t->turn ? '>' : ' ',
            roles, seat->name, seat->chips);

        if (seat->bet > 0) put(o, "   bet %d", seat->bet);
        if (strcmp(seat->status, "FOLDED") == 0) put(o, "   (folded)");
        if (strcmp(seat->status, "ALLIN") == 0) put(o, "   (ALL-IN)");
        if (strcmp(seat->name, r->my_name) == 0) put(o, "   <- you");

        put(o, "\n");
    }

    if (r->have_hole) {
        put(o, "\nYour cards: ");
        put_cards(o, r, (char (*)[3])r->hole, HOLE_CARDS);
        put(o, "\n");
    }
}

const char *render_help_text(void) {
    return "\nCommands:\n"
           "  fold | check | call | raise <total> | bet <total> | allin\n"
           "      (raise/bet amounts are the TOTAL you want to have bet this round)\n"
           "  /start   host only: start the game\n"
           "  /table   redraw the table\n"
           "  /help    show this help\n"
           "  /quit    disconnect\n"
           "  anything else is sent as chat to the table\n\n";
}

/* ---- Messages ---------------------------------------------------------- */

void renderer_init(Renderer *r, bool unicode, bool color) {
    memset(r, 0, sizeof(*r));
    r->unicode = unicode;
    r->color = color;
}

static void put_action(Out *o, char *cursor) {
    char *name = next_token(&cursor);
    char *verb = next_token(&cursor);
    char *amount = next_token(&cursor);
    char *flag = next_token(&cursor);

    if (name == NULL || verb == NULL) return;

    /* "CALL ALLIN" style: the amount token may actually be the flag */
    if (amount != NULL && strcmp(amount, "ALLIN") == 0) {
        flag = amount;
        amount = NULL;
    }

    const char *suffix = (flag != NULL && strcmp(flag, "ALLIN") == 0)
                             ? " (all-in!)" : "";

    if (strcmp(verb, "FOLD") == 0) put(o, "%s folds.\n", name);
    else if (strcmp(verb, "CHECK") == 0) put(o, "%s checks.\n", name);
    else if (strcmp(verb, "CALL") == 0)
        put(o, "%s calls %s%s.\n", name, amount ? amount : "", suffix);
    else if (strcmp(verb, "BET") == 0)
        put(o, "%s bets %s%s.\n", name, amount ? amount : "", suffix);
    else if (strcmp(verb, "RAISE") == 0)
        put(o, "%s raises to %s%s.\n", name, amount ? amount : "", suffix);
}

void renderer_feed(Renderer *r, char *line, char *out, size_t size) {
    Out o = { out, size, 0 };
    char *cursor = line;
    char *tag;

    if (size == 0) return;
    out[0] = '\0';

    tag = next_token(&cursor);

    if (tag == NULL || tag[0] == '#') return;   /* blank or comment line */

    TableView *t = &r->table;

    if (strcmp(tag, "WELCOME") == 0) {
        char *id = next_token(&cursor);
        put(&o, "Connected as player #%s.\n", id ? id : "?");
    }
    else if (strcmp(tag, "NAMEOK") == 0) {
        char *name = next_token(&cursor);
        if (name) snprintf(r->my_name, sizeof(r->my_name), "%s", name);
    }
    else if (strcmp(tag, "MSG") == 0) {
        put(&o, "%s\n", skip_spaces(cursor));
    }
    else if (strcmp(tag, "ERROR") == 0) {
        put(&o, "! %s\n", skip_spaces(cursor));
    }
    else if (strcmp(tag, "CHAT") == 0) {
        char *name = next_token(&cursor);
        put(&o, "[chat] %s: %s\n", name ? name : "?", skip_spaces(cursor));
    }
    else if (strcmp(tag, "HAND") == 0) {
        char *number = next_token(&cursor);
        char *dealer = next_token(&cursor);
        r->have_hole = false;
        put(&o, "\n######## Hand #%s (dealer: %s) ########\n",
            number ? number : "?", dealer ? dealer : "?");
    }
    else if (strcmp(tag, "HOLE") == 0) {
        char *first = next_token(&cursor);
        char *second = next_token(&cursor);

        if (first && second) {
            snprintf(r->hole[0], sizeof(r->hole[0]), "%s", first);
            snprintf(r->hole[1], sizeof(r->hole[1]), "%s", second);
            r->have_hole = true;
        }
    }
    else if (strcmp(tag, "TABLE") == 0) {
        char *stage = next_token(&cursor);
        char *pot = next_token(&cursor);
        char *bet = next_token(&cursor);
        char *dealer = next_token(&cursor);
        char *sb = next_token(&cursor);
        char *bb = next_token(&cursor);
        char *turn = next_token(&cursor);
        char *count = next_token(&cursor);

        if (!count) return;

        memset(t, 0, sizeof(*t));
        snprintf(t->stage, sizeof(t->stage), "%s", stage);
        t->pot = atoi(pot);
        t->current_bet = atoi(bet);
        t->dealer = atoi(dealer);
        t->small_blind = atoi(sb);
        t->big_blind = atoi(bb);
        t->turn = atoi(turn);
        t->count = atoi(count);
        t->receiving = true;
    }
    else if (strcmp(tag, "SEAT") == 0 && t->receiving) {
        char *index = next_token(&cursor);
        char *name = next_token(&cursor);
        char *chips = next_token(&cursor);
        char *bet = next_token(&cursor);
        char *status = next_token(&cursor);

        if (!status) return;

        int i = atoi(index);

        if (i >= 0 && i < MAX_PLAYERS) {
            SeatView *seat = &t->seats[i];
            snprintf(seat->name, sizeof(seat->name), "%s", name);
            seat->chips = atoi(chips);
            seat->bet = atoi(bet);
            snprintf(seat->status, sizeof(seat->status), "%s", status);

            if (i + 1 > t->seats_read) t->seats_read = i + 1;
        }
    }
    else if (strcmp(tag, "BOARD") == 0 && t->receiving) {
        char *card;

        t->board_count = 0;

        while ((card = next_token(&cursor)) != NULL &&
               t->board_count < MAX_COMMUNITY_CARDS) {
            if (strcmp(card, "-") == 0) continue;
            snprintf(t->board[t->board_count++], 3, "%s", card);
        }
    }
    else if (strcmp(tag, "ENDTABLE") == 0 && t->receiving) {
        /* Every table update is drawn for every player the moment it
         * arrives, so everybody sees the same cards and bets together. */
        t->receiving = false;
        put_table(&o, r);
    }
    else if (strcmp(tag, "YOURTURN") == 0) {
        char *call_text = next_token(&cursor);
        char *min_text = next_token(&cursor);
        char *max_text = next_token(&cursor);
        char *seconds_text = next_token(&cursor);

        if (!seconds_text) return;

        int to_call = atoi(call_text);
        int min_to = atoi(min_text);
        int max_to = atoi(max_text);
        int seconds = atoi(seconds_text);

        put(&o, "\n>>> YOUR TURN");
        if (seconds > 0) put(&o, " (%d seconds)", seconds);
        put(&o, "\n    Options: ");

        if (to_call > 0) put(&o, "fold | call %d", to_call);
        else             put(&o, "check");

        if (min_to > 0) {
            const char *verb = t->current_bet == 0 ? "bet" : "raise";

            if (min_to < max_to) {
                put(&o, " | %s <total> (min %d, max %d)", verb, min_to, max_to);
            }

            put(&o, " | allin (%d)", max_to);
        }

        put(&o, "\n");
    }
    else if (strcmp(tag, "ACTION") == 0) {
        put_action(&o, cursor);
    }
    else if (strcmp(tag, "REVEAL") == 0) {
        char *name = next_token(&cursor);
        char *first = next_token(&cursor);
        char *second = next_token(&cursor);

        if (name && first && second) {
            put(&o, "%s shows ", name);
            put_card(&o, r, first);
            put(&o, " ");
            put_card(&o, r, second);
            put(&o, " - %s\n", skip_spaces(cursor));
        }
    }
    else if (strcmp(tag, "WIN") == 0) {
        char *name = next_token(&cursor);
        char *amount = next_token(&cursor);
        char *how = skip_spaces(cursor);

        r->have_hole = false;

        if (name && amount) {
            if (*how) put(&o, "*** %s wins %s with %s ***\n", name, amount, how);
            else put(&o, "*** %s wins %s (everyone else folded) ***\n",
                     name, amount);
        }
    }
    else if (strcmp(tag, "OUT") == 0) {
        char *name = next_token(&cursor);
        put(&o, "%s is out of chips and has been eliminated.\n",
            name ? name : "?");
    }
    else if (strcmp(tag, "GAMEOVER") == 0) {
        char *name = next_token(&cursor);
        put(&o, "\n######## GAME OVER - %s wins! ########\n",
            name ? name : "?");
        r->have_hole = false;
    }
    else {
        /* Unknown message: show it rather than hiding it. */
        put(&o, "%s %s\n", tag, cursor);
    }
}
