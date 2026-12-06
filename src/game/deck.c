/*
 * deck.c
 *
 * Building, shuffling and dealing from a 52-card deck.
 */

#include <stdlib.h>
#include <stdio.h>
#include "poker.h"

/* Fill the deck in order: every rank of hearts, then diamonds, and so on. */
void initialize_deck(Deck *deck) {
    int index = 0;

    for (int suit = HEARTS; suit <= SPADES; suit++) {
        for (int rank = TWO; rank <= ACE; rank++) {
            deck->cards[index].suit = (Suit)suit;
            deck->cards[index].rank = (Rank)rank;
            index++;
        }
    }

    deck->next_card = 0;
}

/*
 * Fisher-Yates shuffle: walk from the last card to the first, swapping each
 * card with a randomly chosen card at or before it. Every ordering of the
 * deck is equally likely (as long as rand() is fair).
 *
 * rand() is seeded once at startup in server.c (seed_random). It is fine for
 * a class game but is not cryptographically secure.
 */
void shuffle_deck(Deck *deck) {
    for (int i = DECK_SIZE - 1; i > 0; i--) {
        int j = rand() % (i + 1);       /* random position 0..i */

        Card temp = deck->cards[i];
        deck->cards[i] = deck->cards[j];
        deck->cards[j] = temp;
    }

    deck->next_card = 0;
}

/* Take the top card. Returns false if the deck is empty (cannot happen in
 * Hold'em: 10 players x 2 + 5 board + 3 burns = 28 cards at most). */
bool deal_card(Deck *deck, Card *card) {
    if (deck->next_card >= DECK_SIZE) {
        return false;
    }

    *card = deck->cards[deck->next_card];
    deck->next_card++;

    return true;
}
