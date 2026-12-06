/*
 * dump_hands.c
 *
 * Deals N random 7-card hands with the real deck code and prints each one
 * together with what evaluate_hand() scored it, one hand per line:
 *
 *     rank,suit rank,suit ... (7 cards) | category tb0 tb1 tb2 tb3 tb4
 *
 * reference_eval.py reads this and checks every hand against an independent
 * brute-force evaluator.
 *
 * Usage: dump_hands <count> <seed> | python3 reference_eval.py
 */

#include <stdio.h>
#include <stdlib.h>
#include "poker.h"

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <count> <seed>\n", argv[0]);
        return 2;
    }

    int count = atoi(argv[1]);
    srand((unsigned)atoi(argv[2]));

    for (int k = 0; k < count; k++) {
        Deck deck;
        Player player;
        Card board[5];

        initialize_deck(&deck);
        shuffle_deck(&deck);

        deal_card(&deck, &player.hole_cards[0]);
        deal_card(&deck, &player.hole_cards[1]);
        for (int i = 0; i < 5; i++) {
            deal_card(&deck, &board[i]);
        }

        HandResult h = evaluate_hand(&player, board);

        printf("%d,%d %d,%d", player.hole_cards[0].rank, player.hole_cards[0].suit,
               player.hole_cards[1].rank, player.hole_cards[1].suit);
        for (int i = 0; i < 5; i++) {
            printf(" %d,%d", board[i].rank, board[i].suit);
        }

        printf(" | %d", h.rank);
        for (int i = 0; i < 5; i++) {
            printf(" %d", h.tiebreakers[i]);
        }
        printf("\n");
    }

    return 0;
}
