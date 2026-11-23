
#include <stdio.h>
#include "poker.h"

int main(void) {
    Game game;

    // 1. Test game initialization
    initialize_game(&game, 1000, 5, 10);

    if (game.player_count != 0 || game.pot != 0 ||
        game.community_card_count != 0 || game.stage != PREFLOP) {
        printf("ERROR: Game initialization failed.\n");
        return 1;
    }

    printf("Game initialization passed.\n");

    // 2. Test adding players
    if (!add_player(&game, "Jake") ||
        !add_player(&game, "Player2")) {
        printf("ERROR: Could not add players.\n");
        return 1;
    }

    if (game.player_count != 2) {
        printf("ERROR: Incorrect player count.\n");
        return 1;
    }

    printf("Player addition passed.\n");

    // 3. Test posting blinds
    if (!post_blinds(&game)) {
        printf("ERROR: Could not post blinds.\n");
        return 1;
    }

    if (game.pot != 15 ||
        game.players[0].chips != 995 ||
        game.players[1].chips != 990) {
        printf("ERROR: Blind posting produced incorrect results.\n");
        return 1;
    }

    printf("Blind posting passed.\n");

    // 4. Test pre-flop turn order
    set_first_to_act(&game, true);

    if (game.current_player != 0) {
        printf("ERROR: Incorrect first pre-flop player.\n");
        return 1;
    }

    if (!advance_turn(&game) || game.current_player != 1) {
        printf("ERROR: Could not advance to next player.\n");
        return 1;
    }

    printf("Turn order passed.\n");

    // 5. Test dealing hole cards
    if (!deal_hole_cards(&game)) {
        printf("ERROR: Could not deal hole cards.\n");
        return 1;
    }

    printf("Hole card dealing passed.\n");

    // 6. Test dealing community cards
    if (!deal_community_cards(&game, 3) ||
        game.community_card_count != 3) {
        printf("ERROR: Could not deal flop.\n");
        return 1;
    }

    if (!deal_community_cards(&game, 1) ||
        game.community_card_count != 4) {
        printf("ERROR: Could not deal turn.\n");
        return 1;
    }

    if (!deal_community_cards(&game, 1) ||
        game.community_card_count != 5) {
        printf("ERROR: Could not deal river.\n");
        return 1;
    }

    printf("Community card dealing passed.\n");

    // 7. Test betting round completion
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
        printf("ERROR: Betting round completed too early.\n");
        return 1;
    }

    betting_test.players[1].acted_this_round = true;

    if (!betting_round_complete(&betting_test)) {
        printf("ERROR: Betting round should be complete.\n");
        return 1;
    }

    printf("Betting round completion passed.\n");

    // 8. Test complete stage progression
    Game stage_test;
    initialize_game(&stage_test, 1000, 5, 10);
    add_player(&stage_test, "Jake");
    add_player(&stage_test, "Player2");

    if (!deal_hole_cards(&stage_test) || !post_blinds(&stage_test)) {
        printf("ERROR: Could not prepare stage progression test.\n");
        return 1;
    }

    // Complete pre-flop betting
    for (int i = 0; i < stage_test.player_count; i++) {
        stage_test.players[i].acted_this_round = true;
        stage_test.players[i].current_bet = stage_test.current_bet;
    }

    if (!advance_stage(&stage_test) ||
        stage_test.stage != FLOP ||
        stage_test.community_card_count != 3) {
        printf("ERROR: Could not advance to flop.\n");
        return 1;
    }

    // Complete flop betting
    for (int i = 0; i < stage_test.player_count; i++) {
        stage_test.players[i].acted_this_round = true;
        stage_test.players[i].current_bet = stage_test.current_bet;
    }

    if (!advance_stage(&stage_test) ||
        stage_test.stage != TURN ||
        stage_test.community_card_count != 4) {
        printf("ERROR: Could not advance to turn.\n");
        return 1;
    }

    // Complete turn betting
    for (int i = 0; i < stage_test.player_count; i++) {
        stage_test.players[i].acted_this_round = true;
        stage_test.players[i].current_bet = stage_test.current_bet;
    }

    if (!advance_stage(&stage_test) ||
        stage_test.stage != RIVER ||
        stage_test.community_card_count != 5) {
        printf("ERROR: Could not advance to river.\n");
        return 1;
    }

    // Complete river betting
    for (int i = 0; i < stage_test.player_count; i++) {
        stage_test.players[i].acted_this_round = true;
        stage_test.players[i].current_bet = stage_test.current_bet;
    }

    if (!advance_stage(&stage_test) ||
        stage_test.stage != SHOWDOWN) {
        printf("ERROR: Could not advance to showdown.\n");
        return 1;
    }

    printf("Stage progression passed.\n");

    printf("\nAll game tests passed successfully!\n");

    return 0;
}
