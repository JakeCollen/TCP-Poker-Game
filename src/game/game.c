#include <string.h>
#include "poker.h"

void initialize_game(Game *game, int starting_chips, int small_blind, int big_blind) {
    initialize_deck(&game->deck);

    game->player_count = 0;
    game->community_card_count = 0;
    game->pot = 0;
    game->current_player = 0;
    game->dealer_position = 0;

    game->starting_chips = starting_chips;
    game->small_blind = small_blind;
    game->big_blind = big_blind;

    for (int i = 0; i < MAX_COMMUNITY_CARDS; i++) {
        game->community_cards[i].rank = TWO;
        game->community_cards[i].suit = HEARTS;
    }

    for (int i = 0; i < MAX_PLAYERS; i++) {
        game->players[i].name[0] = '\0';
        game->players[i].chips = starting_chips;
        game->players[i].folded = false;
        game->players[i].active = false;
    } 
}

bool add_player(Game *game, const char* name) {
    if (game->player_count >= MAX_PLAYERS) {
        return false;
    }

    if (name == NULL || name[0] == '\0') {
        return false;
    }

    Player *player = &game->players[game->player_count];

    strncpy(player->name, name, sizeof(player->name) - 1);
    player->name[sizeof(player->name) - 1] = '\0';

    player->chips = game->starting_chips;
    player->folded = false;
    player->active = true;

    game->player_count++;

    return true;
}

bool deal_hole_cards(Game *game) {
    if (game->player_count < 2) {
        return false;
    }

    shuffle_deck(&game->deck);

    game->deck.next_card = 0;

    for (int round = 0; round < HOLE_CARDS; round++) {
        for (int i = 0; i < game->player_count; i++) {
            if (!deal_card(&game->deck, &game->players[i].hole_cards[round])) {
                return false;
            }
        }
    }

    return true;
}

bool deal_community_cards(Game *game, int count) {
    if (count != 3 && count != 1) {
        return false;
    }

    if (game->community_card_count + count > MAX_COMMUNITY_CARDS) {
        return false;
    }

    if (count == 3 && game->community_card_count != 0) {
        return false;
    }

    if (count == 1 && game->community_card_count < 3) {
        return false;
    }

    Card burned_card;
    if (!deal_card(&game->deck, &burned_card)) {
        return false;
    }

    for (int i = 0; i < count; i++) {
        if (!deal_card(&game->deck, &game->community_cards[game->community_card_count])) {
            return false;
        }

        game->community_card_count++;
    }

    return true;
}