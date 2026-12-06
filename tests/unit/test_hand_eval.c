/*
 * test_hand_eval.c
 *
 * Hand-picked cases for evaluate_hand() and compare_hands(), including the
 * low straights (2-6, 3-7, 4-8) that an earlier version scored as high card.
 *
 * Build and run:  make test   (or see tests/run_tests.sh)
 */

#include <stdio.h>
#include "poker.h"

static int failures = 0;

static Card C(int rank, int suit) {
    Card c = { (Suit)suit, (Rank)rank };
    return c;
}

/* Evaluate 2 hole cards + 5 board cards. */
static HandResult eval7(Card h1, Card h2, Card b[5]) {
    Player p;
    p.hole_cards[0] = h1;
    p.hole_cards[1] = h2;
    return evaluate_hand(&p, b);
}

static void expect(const char *name, HandResult got, HandRank rank, int top) {
    if (got.rank == rank && got.tiebreakers[0] == top) {
        printf("  PASS  %s\n", name);
    } else {
        printf("  FAIL  %s: got rank %d top %d, expected rank %d top %d\n",
               name, got.rank, got.tiebreakers[0], rank, top);
        failures++;
    }
}

int main(void) {
    printf("test_hand_eval\n");

    /* Suits: 0 hearts, 1 diamonds, 2 clubs, 3 spades. Ranks: 2..14 (A). */

    /* Straights from every starting point (mixed suits). Hole cards are the
     * two lowest cards; the board has the other three plus two unrelated
     * cards that cannot extend the straight. */
    {
        struct { int low; int filler1; int filler2; } cases[] = {
            { 2, 13, 9 }, { 3, 13, 9 }, { 4, 13, 10 }, { 5, 2, 13 },
            { 6, 2, 13 }, { 7, 2, 3 }, { 8, 2, 3 }, { 9, 2, 3 }, { 10, 2, 3 },
        };

        for (int i = 0; i < 9; i++) {
            int low = cases[i].low;
            Card b[5] = { C(low + 2, 2), C(low + 3, 3), C(low + 4, 0),
                          C(cases[i].filler1, 1), C(cases[i].filler2, 2) };
            char name[40];

            snprintf(name, sizeof(name), "straight %d-%d", low, low + 4);
            expect(name, eval7(C(low, 0), C(low + 1, 1), b), STRAIGHT, low + 4);
        }
    }

    /* The wheel: A-2-3-4-5, high card is the 5. */
    {
        Card b[5] = { C(3, 2), C(4, 3), C(5, 0), C(9, 1), C(13, 2) };
        expect("wheel A-5", eval7(C(14, 0), C(2, 1), b), STRAIGHT, 5);
    }

    /* Straight flush and royal flush. */
    {
        Card b[5] = { C(4, 0), C(5, 0), C(6, 0), C(13, 1), C(9, 2) };
        expect("straight flush 2-6", eval7(C(2, 0), C(3, 0), b),
               STRAIGHT_FLUSH, 6);
    }
    {
        Card b[5] = { C(12, 3), C(13, 3), C(14, 3), C(2, 1), C(3, 2) };
        expect("royal flush", eval7(C(10, 3), C(11, 3), b), ROYAL_FLUSH, 14);
    }

    /* Other categories. */
    {
        Card b[5] = { C(9, 2), C(9, 3), C(2, 0), C(5, 1), C(7, 2) };
        expect("four of a kind", eval7(C(9, 0), C(9, 1), b), FOUR_OF_A_KIND, 9);
    }
    {
        Card b[5] = { C(13, 2), C(7, 3), C(7, 0), C(2, 1), C(4, 2) };
        expect("full house K over 7", eval7(C(13, 0), C(13, 1), b),
               FULL_HOUSE, 13);
    }
    {
        /* Two sets of three: the lower set plays as the pair. */
        Card b[5] = { C(13, 2), C(7, 3), C(7, 0), C(7, 1), C(4, 2) };
        HandResult r = eval7(C(13, 0), C(13, 1), b);
        expect("two trips -> full house", r, FULL_HOUSE, 13);
    }
    {
        Card b[5] = { C(2, 0), C(9, 0), C(11, 0), C(4, 1), C(5, 2) };
        expect("flush, ace high", eval7(C(14, 0), C(6, 0), b), FLUSH, 14);
    }
    {
        Card b[5] = { C(8, 2), C(8, 3), C(2, 0), C(11, 1), C(4, 2) };
        expect("three of a kind", eval7(C(8, 0), C(13, 1), b),
               THREE_OF_A_KIND, 8);
    }
    {
        Card b[5] = { C(8, 2), C(3, 3), C(3, 0), C(11, 1), C(4, 2) };
        expect("two pair", eval7(C(8, 0), C(13, 1), b), TWO_PAIR, 8);
    }
    {
        Card b[5] = { C(8, 2), C(3, 3), C(10, 0), C(11, 1), C(4, 2) };
        expect("one pair", eval7(C(8, 0), C(13, 1), b), ONE_PAIR, 8);
    }
    {
        Card b[5] = { C(8, 2), C(3, 3), C(10, 0), C(11, 1), C(4, 2) };
        expect("high card", eval7(C(2, 0), C(13, 1), b), HIGH_CARD, 13);
    }

    /* compare_hands: kicker decides, and exact ties return 0. */
    {
        Card b[5] = { C(14, 2), C(14, 3), C(9, 0), C(6, 1), C(2, 2) };
        HandResult king = eval7(C(13, 0), C(4, 1), b);
        HandResult queen = eval7(C(12, 0), C(4, 2), b);
        HandResult king2 = eval7(C(13, 1), C(4, 3), b);

        if (compare_hands(king, queen) == 1 && compare_hands(queen, king) == -1 &&
            compare_hands(king, king2) == 0) {
            printf("  PASS  compare_hands kicker and tie\n");
        } else {
            printf("  FAIL  compare_hands kicker and tie\n");
            failures++;
        }
    }

    printf(failures == 0 ? "test_hand_eval: ALL PASSED\n"
                         : "test_hand_eval: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
