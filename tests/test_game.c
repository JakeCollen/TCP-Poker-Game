
#include <stdio.h>
#include "poker.h"

int main(void) {
    Game game;

    initialize_game(&game, 1000, 5, 10);

    if (game.player_count != 0 || game.pot != 0 || game.community_card_count != 0 || game.stage != PREFLOP) {
        printf("ERROR: Game initialization failed.\n");
        return 1;
    }

    if (!add_player(&game, "Jake") || !add_player(&game, "Player2")) {
        printf("ERROR: Could not add players.\n");
        return 1;
    }

    printf("Players: %s and %s\n", game.players[0].name, game.players[1].name);

    if (!post_blinds(&game)) {
        printf("ERROR: Could not post blinds.\n");
        return 1;
    }

    printf("Pot after blinds: %d\n", game.pot);

    if (!deal_hole_cards(&game)) {
        printf("ERROR: Could not deal hole cards.\n");
        return 1;
    }

    printf("Successfully dealt hole cards.\n");

    set_first_to_act(&game, true);

    if (game.current_player != game.dealer_position) {
        printf("ERROR: Incorrect pre-flop turn order.\n");
        return 1;
    }

    printf("First to act pre-flop: %s\n", game.players[game.current_player].name);

    if (!player_action(&game, 0, ACTION_CALL, 0)) {
        printf("ERROR: Jake could not call.\n");
        return 1;
    }

    if (!player_action(&game, 1, ACTION_CHECK, 0)) {
        printf("ERROR: Player2 could not check.\n");
        return 1;
    }

    if (!betting_round_complete(&game)) {
        printf("ERROR: Pre-flop betting did not complete.\n");
        return 1;
    }

    if (!advance_stage(&game) || game.stage != FLOP || game.community_card_count != 3) {
        printf("ERROR: Could not advance to flop.\n");
        return 1;
    }

    printf("Flop dealt successfully.\n");

    for (int i = 0; i < 3; i++) {
        if (!player_action(&game, 0, ACTION_CHECK, 0) || !player_action(&game, 1, ACTION_CHECK, 0)) {
            printf("ERROR: Post-flop betting failed.\n");
            return 1;
        }

        if (!betting_round_complete(&game)) {
            printf("ERROR: Post-flop betting did not complete.\n");
            return 1;
        }

        if (!advance_stage(&game)) {
            printf("ERROR: Could not advance to next stage.\n");
            return 1;
        }
    }

    if (game.stage != SHOWDOWN || game.community_card_count != 5) {
        printf("ERROR: Showdown was not reached correctly.\n");
        return 1;
    }

    printf("River dealt successfully.\n");
    printf("All five community cards were dealt.\n");
    printf("Success: all game tests passed.\n");

    return 0;
}
