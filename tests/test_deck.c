#include <stdio.h>
#include <stdlib.h>
#include "poker.h"

int main(void) {
    Deck deck;
    Card card;

    srand(42);

    initialize_deck(&deck);
    shuffle_deck(&deck);

    for (int i = 0; i < DECK_SIZE; i++) {
        if (!deal_card(&deck, &card)) {
            printf("ERROR: Deck ran out too early.\n");
            return 1;
        }

        printf("Card %d: rank=%d, suit=%d\n", i+1, card.rank, card.suit);

    }

    if (deal_card(&deck, &card)) {
            printf("ERROR: Dealt more than 52 cards.\n");
            return 1;
    }

    printf("Success: dealt exactly 52 cards.\n");
    return 0;
}