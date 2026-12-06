/*
 * hand_eval.c
 *
 * Scores poker hands. Each player has 7 cards available (2 hole cards + 5
 * community cards) and plays the best 5 of them.
 *
 * Approach: instead of trying all 21 five-card combinations, count how many
 * of each rank and each suit the 7 cards contain, then check the hand
 * categories from strongest to weakest and return the first one that fits.
 */

#include "poker.h"

/*
 * Given counts[rank] (how many cards of each rank we have), return the high
 * card of the best straight, or 0 if there is none.
 *
 * It walks down from Ace to Two counting a run of consecutive ranks; when
 * the run reaches 5, `rank` is the bottom card, so the top card is rank + 4.
 * Walking from the top means the first straight found is the highest one.
 *
 * The Ace can also play low (A-2-3-4-5, "the wheel"), which is checked
 * separately at the end; that straight's high card is the 5.
 */
static int find_straight_high(int counts[15]) {
    int consecutive = 0;

    for (int rank = ACE; rank >= TWO; rank--) {
        if (counts[rank] > 0) {
            consecutive++;

            if (consecutive == 5) {
                return rank + 4;
            }
        } else {
            consecutive = 0;        /* run broken: start counting again */
        }
    }

    /* The wheel: A-2-3-4-5 */
    if (counts[ACE] > 0 &&
        counts[FIVE] > 0 &&
        counts[FOUR] > 0 &&
        counts[THREE] > 0 &&
        counts[TWO] > 0) {
        return FIVE;
    }

    return 0;
}

/*
 * Return the value of the best 5-card hand this player can make.
 * Categories are tested strongest first, so the first match is the answer.
 * Tiebreakers hold the ranks that decide between two hands of the same
 * category, most important first (e.g. pair rank, then kickers).
 */
HandResult evaluate_hand(Player *player, Card *community_cards) {
    HandResult result = {0};

    Card cards[7];

    /* Tally tables, indexed by rank (2..14) and suit (0..3). */
    int rank_counts[15] = {0};      /* how many cards of each rank */
    int suit_counts[4] = {0};       /* how many cards of each suit */
    int suit_ranks[4][15] = {0};    /* which ranks appear in each suit */

    /* Gather the 7 cards: 2 hole cards + 5 on the board. */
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

    /* A flush needs 5+ cards of one suit (only one suit can have 5 of 7). */
    int flush_suit = -1;

    for (int suit = HEARTS; suit <= SPADES; suit++) {
        if (suit_counts[suit] >= 5) {
            flush_suit = suit;
            break;
        }
    }

    /* Straight flush / royal flush: a straight made only from flush cards. */
    if (flush_suit != -1) {
        int straight_high = find_straight_high(suit_ranks[flush_suit]);

        if (straight_high > 0) {
            if (straight_high == ACE) {
                result.rank = ROYAL_FLUSH;      /* 10-J-Q-K-A suited */
            } else {
                result.rank = STRAIGHT_FLUSH;
            }

            result.tiebreakers[0] = straight_high;
            return result;
        }
    }

    /* Four of a kind, plus the highest other card as the kicker. */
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

    /* Find the best three-of-a-kind and the best pair (scanning high to
     * low). A second set of three also counts as the "pair" here, e.g.
     * K-K-K-7-7-7 makes Kings full of Sevens. */
    int three = 0;
    int pair = 0;

    for (int rank = ACE; rank >= TWO; rank--) {
        if (rank_counts[rank] >= 3 && three == 0) {
            three = rank;
        } else if (rank_counts[rank] >= 2 && pair == 0) {
            pair = rank;
        }
    }

    /* Full house: three of one rank + two of another. */
    if (three != 0 && pair != 0) {
        result.rank = FULL_HOUSE;
        result.tiebreakers[0] = three;
        result.tiebreakers[1] = pair;
        return result;
    }

    /* Flush: the 5 highest cards of the flush suit decide ties. */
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

    /* Straight: five consecutive ranks, any suits. */
    int straight_high = find_straight_high(rank_counts);

    if (straight_high > 0) {
        result.rank = STRAIGHT;
        result.tiebreakers[0] = straight_high;
        return result;
    }

    /* Three of a kind + the two highest other cards as kickers. */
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

    /* Look for the two highest pairs. */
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

    /* Two pair: high pair, low pair, then one kicker. */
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

    /* One pair + three kickers. */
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

    /* Nothing else: high card, the 5 highest ranks decide ties. */
    result.rank = HIGH_CARD;

    int index = 0;

    for (int rank = ACE; rank >= TWO && index < 5; rank--) {
        if (rank_counts[rank] > 0) {
            result.tiebreakers[index++] = rank;
        }
    }

    return result;
}

/*
 * Compare two hands like strcmp: 1 if hand1 wins, -1 if hand2 wins,
 * 0 if they are exactly equal (a split pot).
 * Category first, then tiebreakers one by one.
 */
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

/*
 * Rank every player still in the hand, from best to worst, grouping players
 * with identical hands together.
 *
 * Example: Ana has a flush, Ben and Cal both have the same straight, Dee has
 * a pair  ->  groups = [ {Ana}, {Ben, Cal}, {Dee} ].
 *
 * We need the full ordering (not just the winner) because of side pots: if
 * the winner was all-in for a small amount, the side pot goes to the best
 * hand among the players who were eligible for it.
 *
 * Method: repeatedly find the best hand left, move every player tied with
 * it into a new group, and repeat until nobody is left.
 */
ShowdownResult evaluate_showdown(Game *game) {
    ShowdownResult result = {0};
    HandResult player_hands[MAX_PLAYERS];
    bool evaluated[MAX_PLAYERS] = {false};   /* true = scored, not grouped yet */

    /* Score every player who has not folded. */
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
        /* Find the best remaining hand. */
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
            break;                  /* everyone has been grouped */
        }

        /* Everyone exactly tied with that hand joins this group. */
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
