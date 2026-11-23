
#include <stdio.h>
#include "poker.h"

// 1. Test returning uncalled bets
int test_uncalled_bets(void) {
    Game game;
    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");
    add_player(&game, "Player3");

    game.players[0].total_bet = 500;
    game.players[1].total_bet = 300;
    game.players[2].total_bet = 100;

    game.pot = 900;

    return_uncalled_bets(&game);

    if (game.players[0].chips != 1200 ||
        game.players[0].total_bet != 300 ||
        game.pot != 700) {
        printf("FAIL: Uncalled bet return\n");
        return 0;
    }

    printf("Uncalled bet test passed.\n");
    return 1;
}

// 2. Test calculating main and side pots
int test_calculate_pots(void) {
    Game game;
    Pot pots[MAX_PLAYERS];

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");
    add_player(&game, "Player3");

    game.players[0].total_bet = 300;
    game.players[1].total_bet = 300;
    game.players[2].total_bet = 100;

    game.pot = 700;

    int pot_count = calculate_pots(&game, pots);

    if (pot_count != 2 ||
        pots[0].amount != 300 ||
        pots[1].amount != 400 ||
        pots[0].eligible_count != 3 ||
        pots[1].eligible_count != 2) {
        printf("FAIL: Side pot calculation\n");
        return 0;
    }

    printf("Side pot calculation test passed.\n");
    return 1;
}

// 3. Test awarding pots to the strongest player
int test_award_pots(void) {
    Game game;
    Pot pots[MAX_PLAYERS];
    ShowdownResult result = {0};

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");
    add_player(&game, "Player3");

    pots[0].amount = 300;
    pots[0].eligible_count = 3;
    pots[0].eligible_players[0] = 0;
    pots[0].eligible_players[1] = 1;
    pots[0].eligible_players[2] = 2;

    pots[1].amount = 400;
    pots[1].eligible_count = 2;
    pots[1].eligible_players[0] = 0;
    pots[1].eligible_players[1] = 1;

    result.groups[0].player_indices[0] = 0;
    result.groups[0].count = 1;

    result.groups[1].player_indices[0] = 1;
    result.groups[1].count = 1;

    result.groups[2].player_indices[0] = 2;
    result.groups[2].count = 1;

    result.group_count = 3;
    game.pot = 700;

    if (!award_pots(&game, pots, 2, result)) {
        printf("FAIL: award_pots returned false\n");
        return 0;
    }

    if (game.players[0].chips != 1700 ||
        game.players[1].chips != 1000 ||
        game.players[2].chips != 1000 ||
        game.pot != 0) {
        printf("FAIL: Incorrect pot distribution\n");
        return 0;
    }

    printf("Pot distribution test passed.\n");
    return 1;
}

// 4. Test splitting a pot between tied players
int test_split_pot(void) {
    Game game;
    Pot pots[MAX_PLAYERS];
    ShowdownResult result = {0};

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");

    pots[0].amount = 500;
    pots[0].eligible_count = 2;
    pots[0].eligible_players[0] = 0;
    pots[0].eligible_players[1] = 1;

    result.groups[0].player_indices[0] = 0;
    result.groups[0].player_indices[1] = 1;
    result.groups[0].count = 2;
    result.group_count = 1;

    game.pot = 500;

    if (!award_pots(&game, pots, 1, result)) {
        printf("FAIL: award_pots returned false\n");
        return 0;
    }

    if (game.players[0].chips != 1250 ||
        game.players[1].chips != 1250 ||
        game.pot != 0) {
        printf("FAIL: Incorrect split pot distribution\n");
        return 0;
    }

    printf("Split pot test passed.\n");
    return 1;
}

// 5. Test odd-chip distribution
int test_odd_chip(void) {
    Game game;
    Pot pots[MAX_PLAYERS];
    ShowdownResult result = {0};

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");

    pots[0].amount = 501;
    pots[0].eligible_count = 2;
    pots[0].eligible_players[0] = 0;
    pots[0].eligible_players[1] = 1;

    result.groups[0].player_indices[0] = 0;
    result.groups[0].player_indices[1] = 1;
    result.groups[0].count = 2;
    result.group_count = 1;

    game.pot = 501;

    if (!award_pots(&game, pots, 1, result)) {
        printf("FAIL: award_pots returned false\n");
        return 0;
    }

    if (game.players[0].chips != 1251 ||
        game.players[1].chips != 1250) {
        printf("FAIL: Incorrect odd-chip distribution\n");
        return 0;
    }

    printf("Odd-chip test passed.\n");
    return 1;
}

// 6. Test complete showdown resolution
int test_resolve_showdown(void) {
    Game game;

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");
    add_player(&game, "Player3");

    game.stage = SHOWDOWN;

    game.players[0].total_bet = 300;
    game.players[1].total_bet = 300;
    game.players[2].total_bet = 100;

    game.pot = 700;

    game.players[0].hole_cards[0] = (Card){HEARTS, ACE};
    game.players[0].hole_cards[1] = (Card){DIAMONDS, ACE};

    game.players[1].hole_cards[0] = (Card){HEARTS, KING};
    game.players[1].hole_cards[1] = (Card){DIAMONDS, KING};

    game.players[2].hole_cards[0] = (Card){HEARTS, QUEEN};
    game.players[2].hole_cards[1] = (Card){DIAMONDS, QUEEN};

    game.community_cards[0] = (Card){CLUBS, TWO};
    game.community_cards[1] = (Card){SPADES, FIVE};
    game.community_cards[2] = (Card){HEARTS, SEVEN};
    game.community_cards[3] = (Card){CLUBS, NINE};
    game.community_cards[4] = (Card){SPADES, JACK};
    game.community_card_count = 5;

    if (!resolve_showdown(&game)) {
        printf("FAIL: resolve_showdown returned false\n");
        return 0;
    }

    if (game.players[0].chips != 1700 ||
        game.players[1].chips != 1000 ||
        game.players[2].chips != 1000 ||
        game.pot != 0) {
        printf("FAIL: Incorrect showdown results\n");
        return 0;
    }

    printf("Resolve showdown test passed.\n");
    return 1;
}

// 7. Test all-in side pot distribution
int test_all_in_side_pot(void) {
    Game game;
    Pot pots[MAX_PLAYERS];
    ShowdownResult result = {0};

    initialize_game(&game, 1000, 5, 10);

    add_player(&game, "Jake");
    add_player(&game, "Player2");
    add_player(&game, "Player3");

    pots[0].amount = 300;
    pots[0].eligible_count = 3;
    pots[0].eligible_players[0] = 0;
    pots[0].eligible_players[1] = 1;
    pots[0].eligible_players[2] = 2;

    pots[1].amount = 400;
    pots[1].eligible_count = 2;
    pots[1].eligible_players[0] = 0;
    pots[1].eligible_players[1] = 1;

    result.groups[0].player_indices[0] = 0;
    result.groups[0].player_indices[1] = 2;
    result.groups[0].count = 2;

    result.groups[1].player_indices[0] = 1;
    result.groups[1].count = 1;

    result.group_count = 2;
    game.pot = 700;

    if (!award_pots(&game, pots, 2, result)) {
        printf("FAIL: award_pots returned false\n");
        return 0;
    }

    if (game.players[0].chips != 1550 ||
        game.players[1].chips != 1000 ||
        game.players[2].chips != 1150) {
        printf("FAIL: Incorrect all-in side pot distribution\n");
        return 0;
    }

    printf("All-in side pot test passed.\n");
    return 1;
}

int main(void) {
    Game game;

    // 1. Game initialization
    initialize_game(&game, 1000, 5, 10);

    if (game.player_count != 0 ||
        game.pot != 0 ||
        game.community_card_count != 0 ||
        game.stage != PREFLOP) {
        printf("FAIL: Game initialization\n");
        return 1;
    }

    printf("Game initialization passed.\n");

    // 2. Adding players
    if (!add_player(&game, "Jake") ||
        !add_player(&game, "Player2") ||
        game.player_count != 2) {
        printf("FAIL: Player addition\n");
        return 1;
    }

    printf("Player addition passed.\n");

    // 3. Posting blinds
    if (!post_blinds(&game) ||
        game.pot != 15 ||
        game.players[0].chips != 995 ||
        game.players[1].chips != 990) {
        printf("FAIL: Blind posting\n");
        return 1;
    }

    printf("Blind posting passed.\n");

    // 4. Pre-flop turn order
    set_first_to_act(&game, true);

    if (game.current_player != 0 ||
        !advance_turn(&game) ||
        game.current_player != 1) {
        printf("FAIL: Turn order\n");
        return 1;
    }

    printf("Turn order passed.\n");

    // 5. Dealing hole cards
    if (!deal_hole_cards(&game)) {
        printf("FAIL: Hole card dealing\n");
        return 1;
    }

    printf("Hole card dealing passed.\n");

    // 6. Dealing community cards
    if (!deal_community_cards(&game, 3) ||
        game.community_card_count != 3 ||
        !deal_community_cards(&game, 1) ||
        game.community_card_count != 4 ||
        !deal_community_cards(&game, 1) ||
        game.community_card_count != 5) {
        printf("FAIL: Community card dealing\n");
        return 1;
    }

    printf("Community card dealing passed.\n");

    // 7. Betting round completion
    Game betting_test;
    initialize_game(&betting_test, 1000, 5, 10);
    add_player(&betting_test, "Jake");
    add_player(&betting_test, "Player2");

    betting_test.current_bet = 10;
    betting_test.players[0].current_bet = 10;
    betting_test.players[1].current_bet = 10;
    betting_test.players[0].acted_this_round = true;
    betting_test.players[1].acted_this_round = false;

    if (betting_round_complete(&betting_test)) {
        printf("FAIL: Betting round completed too early\n");
        return 1;
    }

    betting_test.players[1].acted_this_round = true;

    if (!betting_round_complete(&betting_test)) {
        printf("FAIL: Betting round should be complete\n");
        return 1;
    }

    printf("Betting round completion passed.\n");

    // 8. Stage progression
    Game stage_test;
    initialize_game(&stage_test, 1000, 5, 10);
    add_player(&stage_test, "Jake");
    add_player(&stage_test, "Player2");

    if (!deal_hole_cards(&stage_test) ||
        !post_blinds(&stage_test)) {
        printf("FAIL: Stage progression setup\n");
        return 1;
    }

    for (int stage = 0; stage < 4; stage++) {
        for (int i = 0; i < stage_test.player_count; i++) {
            stage_test.players[i].acted_this_round = true;
            stage_test.players[i].current_bet = stage_test.current_bet;
        }

        if (!advance_stage(&stage_test)) {
            printf("FAIL: Stage progression at stage %d\n", stage);
            return 1;
        }
    }

    if (stage_test.stage != SHOWDOWN) {
        printf("FAIL: Game did not reach showdown\n");
        return 1;
    }

    printf("Stage progression passed.\n");

    // 9. Pot and showdown tests
    if (!test_uncalled_bets() ||
        !test_calculate_pots() ||
        !test_award_pots() ||
        !test_split_pot() ||
        !test_odd_chip() ||
        !test_resolve_showdown() ||
        !test_all_in_side_pot()) {
        return 1;
    }

    printf("\nAll game tests passed successfully!\n");
    return 0;
}
