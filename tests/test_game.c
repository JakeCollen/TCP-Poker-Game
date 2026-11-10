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

    if (!post_blinds(&game)) {
        printf("ERROR: Could not post blinds.\n");
        return 1;
    }

    printf("Pot after blinds: %d\n", game.pot);
    printf("Jake's remaining chips: %d\n", game.players[0].chips);
    printf("Player2's remaining chips: %d\n", game.players[1].chips);

    set_first_to_act(&game, true);

    printf("First to act preflop: %s\n", game.players[game.current_player].name);

    if (!advance_turn(&game)) {
        printf("ERROR: Could not advance turn.\n");
        return 1;
    }

    printf("Next player : %s\n", game.players[game.current_player].name);

    set_first_to_act(&game, false);

    printf("First to act postflop: %s\n", game.players[game.current_player].name);

    start_betting_round(&game);

    if (betting_round_complete(&game)) {
        printf("ERROR: Betting round completed too early.\n");
        return 1;
    }

    if (!player_action(&game, 0, ACTION_CHECK, 0)) {
        printf("ERROR: Jake could not check.\n");
        return 1;
    }

    if (!player_action(&game, 1, ACTION_CHECK, 0)) {
        printf("ERROR: Player2 could not check.\n");
        return 1;
    }

    if (!betting_round_complete(&game)) {
        printf("ERROR: Betting round should be complete.\n");
        return 1;
    }

    printf("Success: betting round completion tests passed.\n");

    if (!deal_hole_cards(&game)) {
        printf("ERROR: Could not deal hole cards.\n");
        return 1;
    }

    printf("Jake's cards: rank=%d suit=%d, rank%d suit=%d\n", game.players[0].hole_cards[0].rank, game.players[0].hole_cards[0].suit, game.players[0].hole_cards[1].rank, game.players[0].hole_cards[1].suit);
    printf("Player2's cards: rank=%d suit=%d, rank%d suit=%d\n", game.players[1].hole_cards[0].rank, game.players[1].hole_cards[0].suit, game.players[1].hole_cards[1].rank, game.players[1].hole_cards[1].suit);

    if (!deal_community_cards(&game, 3)) {
        printf("ERROR: Could not deal the flop.\n");
        return 1;
    }

    if (!deal_community_cards(&game, 1)) {
        printf("ERROR: Could not deal the turn.\n");
        return 1;
    } 

    if (!deal_community_cards(&game, 1)) {
        printf("ERROR: Could not deal the river.\n");
        return 1;
    }

    printf("Success: game working correctly.\n");
    return 0;
}