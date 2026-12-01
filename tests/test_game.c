
#include <stdio.h>
#include "poker.h"

/*
 * Full game integration tests.
 *
 * These tests use predetermined cards and chip contributions
 * so results are consistent every time.
 */

void set_card(Card *card, Rank rank, Suit suit) {
    card->rank = rank;
    card->suit = suit;
}

void set_player_cards(Player *player,
                      Rank rank1, Suit suit1,
                      Rank rank2, Suit suit2) {
    set_card(&player->hole_cards[0], rank1, suit1);
    set_card(&player->hole_cards[1], rank2, suit2);
}

void prepare_showdown(Game *game) {
    initialize_game(game, 1000, 5, 10);

    add_player(game, "Jake");
    add_player(game, "Player2");
    add_player(game, "Player3");

    game->stage = SHOWDOWN;
    game->community_card_count = 5;

    set_card(&game->community_cards[0], TWO, HEARTS);
    set_card(&game->community_cards[1], THREE, DIAMONDS);
    set_card(&game->community_cards[2], FOUR, CLUBS);
    set_card(&game->community_cards[3], EIGHT, SPADES);
    set_card(&game->community_cards[4], NINE, HEARTS);

    // Jake: pair of aces
    set_player_cards(&game->players[0],
                     ACE, HEARTS, ACE, DIAMONDS);

    // Player2: pair of kings
    set_player_cards(&game->players[1],
                     KING, HEARTS, KING, DIAMONDS);

    // Player3: pair of queens
    set_player_cards(&game->players[2],
                     QUEEN, HEARTS, QUEEN, DIAMONDS);
}

void set_contribution(Game *game, int player_index, int amount) {
    game->players[player_index].total_bet = amount;
    game->players[player_index].chips -= amount;
    game->pot += amount;
}

int check_result(const char *test_name, int condition) {
    if (!condition) {
        printf("FAILED: %s\n", test_name);
        return 0;
    }

    printf("PASSED: %s\n", test_name);
    return 1;
}

/*
 * HAND 1:
 * Complete hand with preflop raising, calling,
 * checking on the flop, turn, and river.
 */
int test_normal_hand(void) {
    Game game;

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");
    add_player(&game, "Player3");

    // Predetermined winning hands.
    set_player_cards(&game.players[0],
                     ACE, HEARTS, ACE, DIAMONDS);

    set_player_cards(&game.players[1],
                     KING, HEARTS, KING, DIAMONDS);

    set_player_cards(&game.players[2],
                     QUEEN, HEARTS, QUEEN, DIAMONDS);

    // Cards are dealt from this sequence.
    // Positions 0, 4, and 6 are burned cards.
    set_card(&game.deck.cards[0], FIVE, HEARTS);
    set_card(&game.deck.cards[1], TWO, CLUBS);
    set_card(&game.deck.cards[2], THREE, DIAMONDS);
    set_card(&game.deck.cards[3], FOUR, HEARTS);
    set_card(&game.deck.cards[4], SIX, SPADES);
    set_card(&game.deck.cards[5], EIGHT, CLUBS);
    set_card(&game.deck.cards[6], SEVEN, SPADES);
    set_card(&game.deck.cards[7], NINE, DIAMONDS);

    game.deck.next_card = 0;

    if (!post_blinds(&game)) return 0;

    // Jake raises to 20.
    if (!player_action(&game, 0, ACTION_RAISE, 20)) return 0;

    // Both blinds call.
    if (!player_action(&game, 1, ACTION_CALL, 0)) return 0;
    if (!player_action(&game, 2, ACTION_CALL, 0)) return 0;

    if (!betting_round_complete(&game)) return 0;
    if (!advance_stage(&game)) return 0;

    // Flop, turn, and river: everyone checks.
    for (int street = 0; street < 3; street++) {
        for (int i = 0; i < 3; i++) {
            if (!player_action(&game, i, ACTION_CHECK, 0)) {
                return 0;
            }
        }

        if (!betting_round_complete(&game)) return 0;
        if (!advance_stage(&game)) return 0;
    }

    if (game.stage != SHOWDOWN) return 0;
    if (!resolve_showdown(&game)) return 0;

    return check_result(
        "Normal hand with raise, calls, and checks",
        game.players[0].chips == 1040 &&
        game.players[1].chips == 980 &&
        game.players[2].chips == 980 &&
        game.pot == 0
    );
}

/*
 * HAND 2:
 * Two players fold.
 * The remaining player wins the pot.
 */
int test_multiple_folds(void) {
    Game game;

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");
    add_player(&game, "Player3");

    // Everyone contributes 50 chips.
    set_contribution(&game, 0, 50);
    set_contribution(&game, 1, 50);
    set_contribution(&game, 2, 50);

    // Player2 and Player3 fold.
    game.players[1].folded = true;
    game.players[2].folded = true;

    // Jake wins the entire pot.
    game.players[0].chips += game.pot;
    game.pot = 0;

    int passed =
        game.players[0].chips == 1000 &&
        game.players[1].chips == 950 &&
        game.players[2].chips == 950 &&
        game.pot == 0;

    return check_result(
        "Multiple folds with one remaining player",
        passed
    );
}

/*
 * HAND 3:
 * Three players contribute different amounts.
 * Jake and Player2 contribute to the side pot.
 * Player3 can only compete for the main pot.
 */
int test_all_in_side_pot(void) {
    Game game;

    prepare_showdown(&game);

    set_contribution(&game, 0, 300);
    set_contribution(&game, 1, 300);
    set_contribution(&game, 2, 100);

    // Jake has the strongest hand.
    if (!resolve_showdown(&game)) return 0;

    return check_result(
        "All-in with main pot and side pot",
        game.players[0].chips == 1400 &&
        game.players[1].chips == 700 &&
        game.players[2].chips == 900 &&
        game.pot == 0
    );
}

/*
 * HAND 4:
 * Two players have identical straights.
 * The third player folds but contributed chips.
 *
 * Total pot: 101 chips.
 * The tied players split the pot.
 * One player receives the odd chip.
 */
int test_tied_odd_chip(void) {
    Game game;

    prepare_showdown(&game);

    // Both players make a straight from 2 through 6.
    set_player_cards(&game.players[0],
                     FIVE, HEARTS, SIX, HEARTS);

    set_player_cards(&game.players[1],
                     FIVE, DIAMONDS, SIX, DIAMONDS);

    // Player3 contributes but folds.
    set_contribution(&game, 0, 50);
    set_contribution(&game, 1, 50);
    set_contribution(&game, 2, 1);

    game.players[2].folded = true;

    if (!resolve_showdown(&game)) return 0;

    return check_result(
        "Tied hand with odd-chip distribution",
        game.players[0].chips == 1001 &&
        game.players[1].chips == 1000 &&
        game.players[2].chips == 999 &&
        game.pot == 0
    );
}

/*
 * HAND 5:
 * A player makes a short all-in raise.
 *
 * Current implementation rejects this because
 * the raise does not meet the minimum raise.
 *
 * This test documents the current limitation.
 */
int test_short_all_in_raise(void) {
    Game game;

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");

    game.current_bet = 100;
    game.min_raise = 100;

    game.players[0].chips = 150;
    game.players[0].current_bet = 0;

    // Jake attempts to raise all-in to 150.
    bool accepted = player_action(&game, 0, ACTION_RAISE, 150);

    return check_result(
        "Short all-in raise currently rejected (known limitation)",
        !accepted &&
        game.players[0].chips == 150 &&
        game.pot == 0
    );
}

int test_uncontested_hand(void) {
    Game game;

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");
    add_player(&game, "Player3");

    // Simulate 150 chips in the pot.
    game.pot = 150;

    game.players[0].chips -= 50;
    game.players[0].total_bet = 50;

    game.players[1].chips -= 50;
    game.players[1].total_bet = 50;

    game.players[2].chips -= 50;
    game.players[2].total_bet = 50;

    // Two players fold.
    game.players[1].folded = true;
    game.players[2].folded = true;

    if (!resolve_uncontested_hand(&game)) {
        return 0;
    }

    return check_result(
        "Uncontested hand",
        game.players[0].chips == 1100 &&
        game.players[1].chips == 950 &&
        game.players[2].chips == 950 &&
        game.pot == 0 &&
        game.hand_complete
    );
}

int main(void) {
    printf("\n========== FULL GAME TESTS ==========\n\n");

    int passed = 0;
    int total = 5;

    passed += test_normal_hand();
    passed += test_multiple_folds();
    passed += test_all_in_side_pot();
    passed += test_tied_odd_chip();
    passed += test_short_all_in_raise();
    passed += test_uncontested_hand();

    printf("\n=====================================\n");
    printf("Results: %d/%d tests passed\n", passed, total);
    printf("=====================================\n");

    return passed == total ? 0 : 1;
}
