#include <stdlib.h>
#include <stdio.h>
#include "poker.h"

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

void shuffle_deck(Deck *deck) {
    for (int i = DECK_SIZE - 1; i > 0; i--) {
        int j = rand() % (i + 1);

        Card temp = deck->cards[i];
        deck->cards[i] = deck->cards[j];
        deck->cards[j] = temp;
    }

    deck->next_card = 0;
}

bool deal_card(Deck *deck, Card *card) {
    if (deck->next_card >= DECK_SIZE) {
        return false;
    }

    *card = deck->cards[deck->next_card];
    deck->next_card++;

    return true;
}