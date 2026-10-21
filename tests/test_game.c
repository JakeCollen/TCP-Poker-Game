#include <stdio.h>
#include "poker.h"

int main(void) {
    Game game;

    initialize_game(&game, 1000, 5, 10);

    if (game.player_count != 0) {
        printf("ERROR: Game should start with no players.\n");
        return 1;
    }

    if (game.pot != 0 || game.community_card_count != 0) {
        printf("ERROR: Game was not initialized correctly.\n");
        return 1;
    }

    if (!add_player(&game, "Jake")) {
        printf("ERROR: Could not add first player.\n");
        return 1;
    }
    
    if (!add_player(&game, "Player2")) {
        printf("ERROR: Could not add second player.\n");
        return 1;
    }

    printf("Players: %s and %s\n", game.players[0].name, game.players[1].name);

    printf("Starting chips: %d\n", game.players[0].chips);
    printf("Blinds: %d/%d\n", game.small_blind, game.big_blind);

    printf("Success: game initialized correctly.\n");
    return 0;
}