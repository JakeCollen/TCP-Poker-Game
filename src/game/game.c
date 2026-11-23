#include <string.h>
#include <stdio.h>
#include "poker.h"

void initialize_game(Game *game, int starting_chips, int small_blind, int big_blind) {
    initialize_deck(&game->deck);

    game->stage = PREFLOP;
    game->player_count = 0;
    game->community_card_count = 0;
    game->pot = 0;
    game->current_player = 0;
    game->dealer_position = 0;

    game->starting_chips = starting_chips;
    game->small_blind = small_blind;
    game->big_blind = big_blind;

    game->current_bet = 0;
    game->min_raise = big_blind;

    for (int i = 0; i < MAX_COMMUNITY_CARDS; i++) {
        game->community_cards[i].rank = TWO;
        game->community_cards[i].suit = HEARTS;
    }

    for (int i = 0; i < MAX_PLAYERS; i++) {
        game->players[i].name[0] = '\0';
        game->players[i].chips = starting_chips;
        game->players[i].folded = false;
        game->players[i].active = false;
        game->players[i].current_bet = 0;
        game->players[i].total_bet = 0;
        game->players[i].acted_this_round = false;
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
    player->current_bet = 0;
    player->total_bet = 0;
    player->acted_this_round = false;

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

bool player_action(Game *game, int player_index, ActionType action, int raise_amount) {
    if (player_index < 0 || player_index >= game->player_count) {
        return false;
    }

    Player *player = &game->players[player_index];

    if (!player->active || player->folded || player->chips <= 0) {
        return false;
    }

    if (player->acted_this_round) {
        return false;
    }

    int amount_to_call = game->current_bet - player->current_bet;

    switch (action) {
        case ACTION_FOLD:
            player->folded = true;
            player->acted_this_round = true;
            return true;
        
        case ACTION_CHECK:
            if (amount_to_call != 0) {
                return false;
            }

            player->acted_this_round = true;
            return true;

        case ACTION_CALL:
            if (amount_to_call <= 0) {
                return false;
            }

            if (amount_to_call > player->chips) {
                amount_to_call = player->chips;
            }

            player->chips -= amount_to_call;
            player->current_bet += amount_to_call;
            player->total_bet += amount_to_call;
            game->pot += amount_to_call;
            player->acted_this_round = true;
            return true;

        case ACTION_RAISE: {
            if (raise_amount <= game->current_bet) {
                return false;
            }

            int amount_to_add = raise_amount - player->current_bet;

            if (amount_to_add > player->chips) {
                return false;
            }

            if (raise_amount - game->current_bet < game->min_raise) {
                return false;
            }

            int raise_increment = raise_amount - game->current_bet;

            player->chips -= amount_to_add;
            player->current_bet = raise_amount;
            player->total_bet += amount_to_add;
            game->pot += amount_to_add;

            game->min_raise = raise_increment;
            game->current_bet = raise_amount;

            player->acted_this_round = true;

            for (int i = 0; i < game->player_count; i++) {
                if (i != player_index && game->players[i].active && !game->players[i].folded) {
                    game->players[i].acted_this_round = false;
                }
            }

            return true;
        }

        default:
            return false;
    }
}

void start_betting_round(Game *game) {
    game->current_bet = 0;
    game->min_raise = game->big_blind;

    for (int i = 0; i < game->player_count; i++) {
        game->players[i].current_bet = 0;
        game->players[i].acted_this_round = false;
    }
}

bool post_blinds(Game *game) {
    if (game->player_count < 2) {
        return false;
    }

    int small_blind_player;
    int big_blind_player;
    
    if (game->player_count == 2) {
        small_blind_player = game->dealer_position;
        big_blind_player = (game->dealer_position + 1) % game->player_count;
    } else {
        small_blind_player = (game->dealer_position + 1) % game->player_count;
        big_blind_player = (game->dealer_position + 2) % game->player_count;
    }

    

    Player *small = &game->players[small_blind_player];
    Player *big = &game->players[big_blind_player];

    if (!small->active || small->folded || !big->active || big->folded) {
        return false;
    }

    int small_amount = game->small_blind;
    if (small_amount > small->chips) {
        small_amount = small->chips;
    }


    int big_amount = game->big_blind;
    if (big_amount > big->chips) {
        big_amount = big->chips;
    }

    small->chips -= small_amount;
    small->current_bet += small_amount;
    small->total_bet += small_amount;
    game->pot += small_amount;

    big->chips -= big_amount;
    big->current_bet += big_amount;
    big->total_bet += big_amount;
    game->pot += big_amount;

    game->current_bet = big_amount;
    game->min_raise = game->big_blind;

    return true;
}

void set_first_to_act(Game *game, bool preflop) {
    int start_position;

    if (preflop && game->player_count == 2) {
        start_position = game->dealer_position;
    } else if (preflop) {
        start_position = (game->dealer_position + 3) % game->player_count;
    } else {
        start_position = (game->dealer_position + 1) % game->player_count;
    }

    for (int i=0; i < game->player_count; i++) {
        int position = (start_position + i) % game->player_count;
        Player *player = &game->players[position];

        if (player->active && !player->folded && player->chips > 0) {
            game->current_player = position;
            return;
        }
    }
    
    game->current_player = -1;
}

bool advance_turn(Game *game) {
    if (game->player_count < 2 || game->current_player < 0) {
        return false;
    }

    for (int i = 1; i < game->player_count; i++) {
        int position = (game->current_player + i)
                       % game->player_count;

        Player *player = &game->players[position];

        if (player->active && !player->folded && player->chips > 0) {
            game->current_player = position;
            return true;
        }
    }

    return false;
}

bool betting_round_complete(Game *game) {
    for (int i = 0; i < game->player_count; i++) {
        Player *player = &game->players[i];

        if (!player->active || player->folded) {
            continue;
        }

        if (player->chips == 0) {
            continue;
        }

        if (!player->acted_this_round) {
            return false;
        }

        if (player->current_bet != game->current_bet) {
            return false;
        }
    }

    return true;
}

bool advance_stage(Game *game) {
    if (!betting_round_complete(game)) {
        return false;
    }

    switch (game->stage) {
        case PREFLOP:
            if (!deal_community_cards(game, 3)) {
                return false;
            }
            game->stage = FLOP;
            break;
        
        case FLOP:
            if (!deal_community_cards(game, 1)) {
                return false;
            }
            game->stage = TURN;
            break;

        case TURN:
            if (!deal_community_cards(game, 1)) {
                return false;
            }
            game->stage = RIVER;
            break;

        case RIVER:
            game->stage = SHOWDOWN;
            return true;

        case SHOWDOWN:
            return false;
    }

    start_betting_round(game);
    set_first_to_act(game, false);

    if (game->current_player == -1) {
        return advance_stage(game);
    }

    return true;
}