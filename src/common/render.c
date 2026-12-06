/*
 * render.c -- game event lines -> human readable text. See render.h.
 *
 * The server builds short event lines such as
 *     HOLE 7C 9D
 *     TABLE PREFLOP 15 10 0 0 1 0 2
 * and feeds each one to the receiving player's Renderer. The Renderer turns
 * them into what the player sees in nc, e.g. "Your cards: 7c 9d" and the
 * drawn table. Some lines only update the Renderer's memory (the table is
 * collected line by line and drawn when ENDTABLE arrives).
 */

// Ask for POSIX declarations while compiling with -std=c11.
#define _POSIX_C_SOURCE 200809L

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "render.h"

/* ---- Output buffer helper --------------------------------------------- */

/* A text buffer being filled in: where it is, how big, how much is used. */
typedef struct {
    char *buf;
    size_t size;
    size_t len;
} Out;

/*
 * put() works like printf, but appends to an Out buffer and never writes
 * past its end. The __attribute__ lets gcc check the format string like it
 * does for printf.
 */
static void put(Out *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void put(Out *o, const char *fmt, ...) {
    // Buffer already full: silently drop extra text instead of overflowing.
    if (o->len + 1 >= o->size) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(o->buf + o->len, o->size - o->len, fmt, args);
    va_end(args);

    if (n > 0) {
        o->len += (size_t)n;

        // vsnprintf returns how much it WANTED to write; clamp if it was cut off.
        if (o->len >= o->size) {
            o->len = o->size - 1;
        }
    }
}

/* ---- Cards ------------------------------------------------------------- */

/* Print one card in a friendly form: "TD" becomes "10d", "AH" becomes
 * "Ah". Anything that is not a valid card is printed unchanged. */
static void put_card(Out *o, const char *code) {
    static const char letters[] = "hdcs";
    Card card;

    if (!card_from_string(code, &card)) {
        put(o, "%s", code);
        return;
    }

    if (code[0] == 'T') put(o, "10"); else put(o, "%c", code[0]);
    put(o, "%c", letters[card.suit]);
}

static void put_cards(Out *o, char cards[][3], int count) {
    for (int i = 0; i < count; i++) {
        if (i > 0) put(o, " ");
        put_card(o, cards[i]);
    }
}

/* "PREFLOP" -> "Pre-flop", etc. */
static const char *pretty_stage(const char *stage) {
    if (strcmp(stage, "PREFLOP") == 0) return "Pre-flop";
    if (strcmp(stage, "FLOP") == 0) return "Flop";
    if (strcmp(stage, "TURN") == 0) return "Turn";
    if (strcmp(stage, "RIVER") == 0) return "River";
    if (strcmp(stage, "SHOWDOWN") == 0) return "Showdown";
    return stage;
}

/* ---- Table ------------------------------------------------------------- */

/*
 * Draw the whole table from the TableView collected so far:
 *
 *   ========== Flop | Pot: 40 | Bet to match: 0 ==========
 *   Board: 7c 9h Jd
 *
 *    > D/SB   Jake      980 chips   <- you
 *      BB     Maddox    980 chips
 *
 *   Your cards: Qs Qc
 *
 * ">" marks whose turn it is; D/SB/BB are the dealer and blinds.
 */
static void put_table(Out *o, const Renderer *r) {
    const TableView *t = &r->table;

    put(o, "\n========== %s | Pot: %d | Bet to match: %d ==========\n",
        pretty_stage(t->stage), t->pot, t->current_bet);

    put(o, "Board: ");
    if (t->board_count == 0) {
        put(o, "(no cards yet)");
    } else {
        put_cards(o, (char (*)[3])t->board, t->board_count);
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
        // my_name was saved from NAMEOK, so each player sees their own marker.
        if (strcmp(seat->name, r->my_name) == 0) put(o, "   <- you");

        put(o, "\n");
    }

    // Only this player's Renderer ever received their HOLE line, so their
    // cards appear here and nobody else's do.
    if (r->have_hole) {
        put(o, "\nYour cards: ");
        put_cards(o, (char (*)[3])r->hole, HOLE_CARDS);
        put(o, "\n");
    }
}

/* ---- Messages ---------------------------------------------------------- */

/* Start a fresh Renderer for a newly connected player (all fields zero). */
void renderer_init(Renderer *r) {
    memset(r, 0, sizeof(*r));
}

/* "ACTION Jake RAISE 40 ALLIN" -> "Jake raises to 40 (all-in!)." */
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

/*
 * Handle one event line for this player. The first word (the "tag") says
 * what kind of event it is; the rest are its fields, read with
 * next_token(). Whatever should be shown is written to `out`, which may
 * be empty (for lines that only update the Renderer's state).
 */
void renderer_feed(Renderer *r, char *line, char *out, size_t size) {
    Out o = { out, size, 0 };
    char *cursor = line;
    char *tag;

    if (size == 0) return;
    out[0] = '\0';

    tag = next_token(&cursor);

    if (tag == NULL || tag[0] == '#') return;   /* blank or comment line */

    TableView *t = &r->table;

    // Our name was accepted: remember it so the table can mark "<- you".
    if (strcmp(tag, "NAMEOK") == 0) {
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
    // A new hand: forget the previous hand's cards.
    else if (strcmp(tag, "HAND") == 0) {
        char *number = next_token(&cursor);
        char *dealer = next_token(&cursor);
        r->have_hole = false;
        put(&o, "\n######## Hand #%s (dealer: %s) ########\n",
            number ? number : "?", dealer ? dealer : "?");
    }
    // Our private cards: store them; they are shown with the table.
    else if (strcmp(tag, "HOLE") == 0) {
        char *first = next_token(&cursor);
        char *second = next_token(&cursor);

        if (first && second) {
            snprintf(r->hole[0], sizeof(r->hole[0]), "%s", first);
            snprintf(r->hole[1], sizeof(r->hole[1]), "%s", second);
            r->have_hole = true;
        }
    }
    // Start of a table snapshot. TABLE, then one SEAT line per player,
    // then BOARD, then ENDTABLE. Fields are saved until ENDTABLE arrives.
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
    // One player's seat: name, chips, bet this street, status.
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
    // Community cards ("-" means none yet).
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
    // Sent only to the player whose turn it is: show what they can do.
    // Fields: amount to call, minimum and maximum raise-to, seconds left.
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
    // Showdown: a player's cards and hand name, e.g. "Jake shows Qs Qc - ..."
    else if (strcmp(tag, "REVEAL") == 0) {
        char *name = next_token(&cursor);
        char *first = next_token(&cursor);
        char *second = next_token(&cursor);

        if (name && first && second) {
            put(&o, "%s shows ", name);
            put_card(&o, first);
            put(&o, " ");
            put_card(&o, second);
            put(&o, " - %s\n", skip_spaces(cursor));
        }
    }
    // Pot awarded. With no hand description, everyone else folded.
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
