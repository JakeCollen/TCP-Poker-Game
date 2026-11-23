#include "poker.h"

static int find_straight_high(int counts[15]) {
    int consecutive = 0;

    for (int rank = ACE; rank >= FIVE; rank--) {
        if (counts[rank] > 0) {
            consecutive++;

            if (consecutive == 5) {
                return rank + 4;
            }
        } else {
            consecutive = 0;
        }
    }

    if (counts[ACE] > 0 &&
        counts[FIVE] > 0 &&
        counts[FOUR] > 0 &&
        counts[THREE] > 0 &&
        counts[TWO] > 0) {
        return FIVE;
    }

    return 0;
}

HandResult evaluate_hand(Player *player, Card *community_cards) {
    HandResult result = {0};

    Card cards[7];

    int rank_counts[15] = {0};
    int suit_counts[4] = {0};
    int suit_ranks[4][15] = {0};

    cards[0] = player->hole_cards[0];
    cards[1] = player->hole_cards[1];

    for (int i = 0; i < 5; i++) {
        cards[i + 2] = community_cards[i];
    }

    for (int i = 0; i < 7; i++) {
        int rank = cards[i].rank;
        int suit = cards[i].suit;

        rank_counts[rank]++;
        suit_counts[suit]++;
        suit_ranks[suit][rank]++;
    }

    int flush_suit = -1;

    for (int suit = HEARTS; suit <= SPADES; suit++) {
        if (suit_counts[suit] >= 5) {
            flush_suit = suit;
            break;
        }
    }

    if (flush_suit != -1) {
        int straight_high = find_straight_high(suit_ranks[flush_suit]);

        if (straight_high > 0) {
            if (straight_high == ACE) {
                result.rank = ROYAL_FLUSH;
            } else {
                result.rank = STRAIGHT_FLUSH;
            }

            result.tiebreakers[0] = straight_high;
            return result;
        }
    }

    for (int rank = ACE; rank >= TWO; rank--) {
        if (rank_counts[rank] == 4) {
            result.rank = FOUR_OF_A_KIND;
            result.tiebreakers[0] = rank;

            for (int kicker = ACE; kicker >= TWO; kicker--) {
                if (kicker != rank && rank_counts[kicker] > 0) {
                    result.tiebreakers[1] = kicker;
                    break;
                }
            }

            return result;
        }
    }

    int three = 0;
    int pair = 0;

    for (int rank = ACE; rank >= TWO; rank--) {
        if (rank_counts[rank] >= 3 && three == 0) {
            three = rank;
        } else if (rank_counts[rank] >= 2 && pair == 0) {
            pair = rank;
        }
    }

    if (three != 0 && pair != 0) {
        result.rank = FULL_HOUSE;
        result.tiebreakers[0] = three;
        result.tiebreakers[1] = pair;
        return result;
    }

    if (flush_suit != -1) {
        result.rank = FLUSH;

        int index = 0;

        for (int rank = ACE; rank >= TWO && index < 5; rank--) {
            if (suit_ranks[flush_suit][rank] > 0) {
                result.tiebreakers[index++] = rank;
            }
        }

        return result;
    }

    int straight_high = find_straight_high(rank_counts);

    if (straight_high > 0) {
        result.rank = STRAIGHT;
        result.tiebreakers[0] = straight_high;
        return result;
    }

    if (three != 0) {
        result.rank = THREE_OF_A_KIND;
        result.tiebreakers[0] = three;

        int index = 1;

        for (int rank = ACE; rank >= TWO && index < 3; rank--) {
            if (rank != three && rank_counts[rank] > 0) {
                result.tiebreakers[index++] = rank;
            }
        }

        return result;
    }

    int first_pair = 0;
    int second_pair = 0;

    for (int rank = ACE; rank >= TWO; rank--) {
        if (rank_counts[rank] >= 2) {
            if (first_pair == 0) {
                first_pair = rank;
            } else {
                second_pair = rank;
                break;
            }
        }
    }

    if (second_pair != 0) {
        result.rank = TWO_PAIR;
        result.tiebreakers[0] = first_pair;
        result.tiebreakers[1] = second_pair;

        for (int rank = ACE; rank >= TWO; rank--) {
            if (rank != first_pair && rank != second_pair &&
                rank_counts[rank] > 0) {
                result.tiebreakers[2] = rank;
                break;
            }
        }

        return result;
    }

    if (first_pair != 0) {
        result.rank = ONE_PAIR;
        result.tiebreakers[0] = first_pair;

        int index = 1;

        for (int rank = ACE; rank >= TWO && index < 4; rank--) {
            if (rank != first_pair && rank_counts[rank] > 0) {
                result.tiebreakers[index++] = rank;
            }
        }

        return result;
    }

    result.rank = HIGH_CARD;

    int index = 0;

    for (int rank = ACE; rank >= TWO && index < 5; rank--) {
        if (rank_counts[rank] > 0) {
            result.tiebreakers[index++] = rank;
        }
    }

    return result;
}

int compare_hands(HandResult hand1, HandResult hand2) {
    if (hand1.rank > hand2.rank) {
        return 1;
    }

    if (hand1.rank < hand2.rank) {
        return -1;
    }

    for (int i = 0; i < 5; i++) {
        if (hand1.tiebreakers[i] > hand2.tiebreakers[i]) {
            return 1;
        }

        if (hand1.tiebreakers[i] < hand2.tiebreakers[i]) {
            return -1;
        }
    }

    return 0;
}

ShowdownResult evaluate_showdown(Game *game) {
    ShowdownResult result = {0};
    HandResult player_hands[MAX_PLAYERS];
    bool evaluated[MAX_PLAYERS] = {false};

    for (int i = 0; i < game->player_count; i++) {
        if (game->players[i].active && !game->players[i].folded) {
            player_hands[i] = evaluate_hand(
                &game->players[i],
                game->community_cards
            );
            evaluated[i] = true;
        }
    }

    while (1) {
        int best_player = -1;

        for (int i = 0; i < game->player_count; i++) {
            if (!evaluated[i]) {
                continue;
            }

            if (best_player == -1 ||
                compare_hands(player_hands[i],
                              player_hands[best_player]) > 0) {
                best_player = i;
            }
        }

        if (best_player == -1) {
            break;
        }

        HandGroup *group = &result.groups[result.group_count];

        for (int i = 0; i < game->player_count; i++) {
            if (evaluated[i] &&
                compare_hands(player_hands[i],
                              player_hands[best_player]) == 0) {
                group->player_indices[group->count] = i;
                group->count++;
                evaluated[i] = false;
            }
        }

        result.group_count++;
    }

    return result;
}