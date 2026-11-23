#include <stdio.h>
#include "poker.h"

int main(void) {
    Player player;
    Card community[5];

    player.hole_cards[0] = (Card){HEARTS, ACE};
    player.hole_cards[1] = (Card){DIAMONDS, KING};

    community[0] = (Card){CLUBS, NINE};
    community[1] = (Card){SPADES, SEVEN};
    community[2] = (Card){HEARTS, FIVE};
    community[3] = (Card){DIAMONDS, THREE};
    community[4] = (Card){CLUBS, TWO};

    HandResult result = evaluate_hand(&player, community);

    if (result.rank != HIGH_CARD) {
        printf("ERROR: High card test failed.\n");
        return 1;
    }

    printf("High card test passed.\n");

    player.hole_cards[0] = (Card){HEARTS, ACE};
    player.hole_cards[1] = (Card){DIAMONDS, ACE};

    result = evaluate_hand(&player, community);

    if (result.rank != ONE_PAIR) {
        printf("ERROR: One pair test failed.\n");
        return 1;
    }

    printf("One pair test passed.\n");

    player.hole_cards[0] = (Card){HEARTS, ACE};
    player.hole_cards[1] = (Card){DIAMONDS, KING};

    community[0] = (Card){CLUBS, ACE};
    community[1] = (Card){SPADES, KING};
    community[2] = (Card){HEARTS, FIVE};
    community[3] = (Card){DIAMONDS, THREE};
    community[4] = (Card){CLUBS, TWO};

    result = evaluate_hand(&player, community);

    if (result.rank != TWO_PAIR) {
        printf("ERROR: Two pair test failed.\n");
        return 1;
    }

    printf("Two pair test passed.\n");

    player.hole_cards[0] = (Card){HEARTS, ACE};
    player.hole_cards[1] = (Card){DIAMONDS, ACE};

    community[0] = (Card){CLUBS, ACE};
    community[1] = (Card){SPADES, KING};
    community[2] = (Card){HEARTS, FIVE};
    community[3] = (Card){DIAMONDS, THREE};
    community[4] = (Card){CLUBS, TWO};

    result = evaluate_hand(&player, community);

    if (result.rank != THREE_OF_A_KIND) {
        printf("ERROR: Three of a kind test failed.\n");
        return 1;
    }

    printf("Three of a kind test passed.\n");

    player.hole_cards[0] = (Card){HEARTS, FIVE};
    player.hole_cards[1] = (Card){DIAMONDS, SIX};

    community[0] = (Card){CLUBS, SEVEN};
    community[1] = (Card){SPADES, EIGHT};
    community[2] = (Card){HEARTS, NINE};
    community[3] = (Card){DIAMONDS, KING};
    community[4] = (Card){CLUBS, TWO};

    result = evaluate_hand(&player, community);

    if (result.rank != STRAIGHT) {
        printf("ERROR: Straight test failed.\n");
        return 1;
    }

    printf("Straight test passed.\n");

    player.hole_cards[0] = (Card){HEARTS, ACE};
    player.hole_cards[1] = (Card){HEARTS, KING};

    community[0] = (Card){HEARTS, NINE};
    community[1] = (Card){HEARTS, SEVEN};
    community[2] = (Card){HEARTS, FIVE};
    community[3] = (Card){DIAMONDS, THREE};
    community[4] = (Card){CLUBS, TWO};

    result = evaluate_hand(&player, community);

    if (result.rank != FLUSH) {
        printf("ERROR: Flush test failed.\n");
        return 1;
    }

    printf("Flush test passed.\n");

    player.hole_cards[0] = (Card){HEARTS, ACE};
    player.hole_cards[1] = (Card){DIAMONDS, ACE};

    community[0] = (Card){CLUBS, ACE};
    community[1] = (Card){SPADES, KING};
    community[2] = (Card){HEARTS, KING};
    community[3] = (Card){DIAMONDS, THREE};
    community[4] = (Card){CLUBS, TWO};

    result = evaluate_hand(&player, community);

    if (result.rank != FULL_HOUSE) {
        printf("ERROR: Full house test failed.\n");
        return 1;
    }

    printf("Full house test passed.\n");

    player.hole_cards[0] = (Card){HEARTS, ACE};
    player.hole_cards[1] = (Card){DIAMONDS, ACE};

    community[0] = (Card){CLUBS, ACE};
    community[1] = (Card){SPADES, ACE};
    community[2] = (Card){HEARTS, KING};
    community[3] = (Card){DIAMONDS, THREE};
    community[4] = (Card){CLUBS, TWO};

    result = evaluate_hand(&player, community);

    if (result.rank != FOUR_OF_A_KIND) {
        printf("ERROR: Four of a kind test failed.\n");
        return 1;
    }

    printf("Four of a kind test passed.\n");

    player.hole_cards[0] = (Card){HEARTS, FIVE};
    player.hole_cards[1] = (Card){HEARTS, SIX};

    community[0] = (Card){HEARTS, SEVEN};
    community[1] = (Card){HEARTS, EIGHT};
    community[2] = (Card){HEARTS, NINE};
    community[3] = (Card){DIAMONDS, KING};
    community[4] = (Card){CLUBS, TWO};

    result = evaluate_hand(&player, community);

    if (result.rank != STRAIGHT_FLUSH) {
        printf("ERROR: Straight flush test failed.\n");
        return 1;
    }

    printf("Straight flush test passed.\n");

    player.hole_cards[0] = (Card){HEARTS, TEN};
    player.hole_cards[1] = (Card){HEARTS, JACK};

    community[0] = (Card){HEARTS, QUEEN};
    community[1] = (Card){HEARTS, KING};
    community[2] = (Card){HEARTS, ACE};
    community[3] = (Card){DIAMONDS, THREE};
    community[4] = (Card){CLUBS, TWO};

    result = evaluate_hand(&player, community);

    if (result.rank != ROYAL_FLUSH) {
        printf("ERROR: Royal flush test failed.\n");
        return 1;
    }

    printf("Royal flush test passed.\n");

    printf("\nAll hand evaluation tests passed!\n");

    return 0;
}
