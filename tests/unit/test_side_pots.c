/*
 * test_side_pots.c
 *
 * Hand-built showdowns that check resolve_showdown() pays the right people:
 *   1. A short all-in player with the best hand wins only the main pot;
 *      the side pot goes to the best hand among the players who paid into it.
 *   2. Two players with the same hand split the pot; the odd chip goes to
 *      one of them, and a folded player's chips stay in the pot.
 *   3. An uncalled bet is returned to the player who made it.
 */

#include <stdio.h>
#include "poker.h"

static int failures = 0;

static Card C(int rank, int suit) {
    Card c = { (Suit)suit, (Rank)rank };
    return c;
}

static void check(const char *name, int got, int expected) {
    if (got == expected) {
        printf("  PASS  %s = %d\n", name, got);
    } else {
        printf("  FAIL  %s = %d, expected %d\n", name, got, expected);
        failures++;
    }
}

/* Put a 3-player table straight into the SHOWDOWN state. */
static void setup(Game *g, const int bets[3], const int chips_left[3],
                  Card hole[3][2], Card board[5]) {
    initialize_game(g, 1000, 5, 10);
    add_player(g, "Ana");
    add_player(g, "Ben");
    add_player(g, "Cal");

    g->pot = 0;
    for (int i = 0; i < 3; i++) {
        g->players[i].total_bet = bets[i];
        g->players[i].chips = chips_left[i];
        g->players[i].hole_cards[0] = hole[i][0];
        g->players[i].hole_cards[1] = hole[i][1];
        g->pot += bets[i];
    }

    for (int i = 0; i < 5; i++) {
        g->community_cards[i] = board[i];
    }
    g->community_card_count = 5;
    g->stage = SHOWDOWN;
}

int main(void) {
    printf("test_side_pots\n");

    /* 1. Ana is all-in for 100 with Aces; Ben (Kings) and Cal (junk) each
     *    put in 300. Main pot 3 x 100 = 300 -> Ana.
     *    Side pot 2 x 200 = 400 -> Ben (beats Cal). */
    {
        Game g;
        int bets[3] = { 100, 300, 300 };
        int left[3] = { 0, 700, 700 };
        Card hole[3][2] = { { C(14, 0), C(14, 1) },
                            { C(13, 0), C(13, 1) },
                            { C(2, 2), C(7, 3) } };
        Card board[5] = { C(9, 3), C(4, 0), C(11, 1), C(3, 2), C(12, 3) };

        setup(&g, bets, left, hole, board);
        resolve_showdown(&g);

        check("side pot: Ana (main pot only)", g.players[0].chips, 300);
        check("side pot: Ben (700 + side pot 400)", g.players[1].chips, 1100);
        check("side pot: Cal", g.players[2].chips, 700);
    }

    /* 2. Board is a straight to the Ace, so Ana and Ben tie; Cal folded
     *    after putting in 1. Pot 51 + 51 + 1 = 103 -> 52 / 51. */
    {
        Game g;
        int bets[3] = { 51, 51, 1 };
        int left[3] = { 0, 0, 0 };
        Card hole[3][2] = { { C(2, 0), C(3, 1) },
                            { C(2, 2), C(3, 3) },
                            { C(14, 0), C(14, 1) } };
        Card board[5] = { C(10, 0), C(11, 1), C(12, 2), C(13, 3), C(14, 2) };

        setup(&g, bets, left, hole, board);
        g.players[2].folded = true;
        resolve_showdown(&g);

        check("split pot: Ana (gets the odd chip)", g.players[0].chips, 52);
        check("split pot: Ben", g.players[1].chips, 51);
        check("split pot: Cal (folded)", g.players[2].chips, 0);
    }

    /* 3. Ben bet 500 but the most anyone else put in was 200, so 300 was
     *    never called and goes back to Ben. Ana wins the 3 x 200 = 600 pot. */
    {
        Game g;
        int bets[3] = { 200, 500, 200 };
        int left[3] = { 0, 0, 0 };
        Card hole[3][2] = { { C(14, 0), C(14, 1) },
                            { C(13, 0), C(13, 1) },
                            { C(2, 2), C(7, 3) } };
        Card board[5] = { C(9, 3), C(4, 0), C(11, 1), C(3, 2), C(12, 3) };

        setup(&g, bets, left, hole, board);
        resolve_showdown(&g);

        check("uncalled bet: Ana wins pot", g.players[0].chips, 600);
        check("uncalled bet: Ben refunded", g.players[1].chips, 300);
        check("uncalled bet: pot emptied", g.pot, 0);
    }

    printf(failures == 0 ? "test_side_pots: ALL PASSED\n"
                         : "test_side_pots: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
