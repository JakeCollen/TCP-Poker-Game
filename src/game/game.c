/*
 * game.c
 *
 * The core No-Limit Hold'em rules: setting up the table, dealing, checking
 * whether a fold/check/call/raise is legal, moving between streets, and
 * paying out the pot (including side pots) at the end of a hand.
 *
 * This file only changes the Game struct. It never sends anything over the
 * network; the server calls these functions and then tells players what
 * happened.
 */
#include <string.h>
#include <stdio.h>
#include "poker.h"

/* Reset the table to an empty, unstarted state. Called when a new game
 * begins (server.c: lobby_reset). */
void initialize_game(Game *game, int starting_chips, int small_blind, int big_blind) {
    initialize_deck(&game->deck);

    game->stage = PREFLOP;
    game->hand_complete = false;
    game->player_count = 0;
    game->community_card_count = 0;
    game->pot = 0;
    game->current_player = 0;
    game->dealer_position = 0;

    game->starting_chips = starting_chips;
    game->small_blind = small_blind;
    game->big_blind = big_blind;

    game->current_bet = 0;
    // Until someone raises, the minimum raise is one big blind.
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

/* Seat a new player at the next free index with a full stack.
 * Returns false if the table is full or the name is empty. */
bool add_player(Game *game, const char* name) {
    if (game->player_count >= MAX_PLAYERS) {
        return false;
    }

    if (name == NULL || name[0] == '\0') {
        return false;
    }

    Player *player = &game->players[game->player_count];

    // Copy the name safely: strncpy plus a manual terminator, so a long name
    // cannot overflow the buffer.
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

/* Shuffle, then deal two private cards to every player, one at a time
 * around the table (like a real dealer). */
bool deal_hole_cards(Game *game) {
    if (game->player_count < 2) {
        return false;
    }

    shuffle_deck(&game->deck);

    game->deck.next_card = 0;

    // First card to everyone, then the second card to everyone.
    for (int round = 0; round < HOLE_CARDS; round++) {
        for (int i = 0; i < game->player_count; i++) {
            if (!deal_card(&game->deck, &game->players[i].hole_cards[round])) {
                return false;
            }
        }
    }

    return true;
}

/* Deal the flop (count == 3) or the turn/river (count == 1).
 * The checks make sure cards come out in the right order: the flop only on
 * an empty board, the turn/river only after the flop. */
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

    // Burn one card face down before each street, as in a real casino.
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

/*
 * Apply one player's decision, if it is legal. Returns false (and changes
 * nothing) when it is not; server.c then explains why to the player.
 *
 * raise_amount is the TOTAL the player wants to have bet on this street
 * ("raise to 60"), not the extra amount on top.
 *
 * Key fields:
 *   game->current_bet    the bet everyone must match on this street
 *   player->current_bet  what this player has put in on this street
 *   amount_to_call       the difference between the two
 */
bool player_action(Game *game, int player_index, ActionType action, int raise_amount) {
    if (game->hand_complete) {
        return false;
    }

    if (player_index < 0 || player_index >= game->player_count) {
        return false;
    }

    Player *player = &game->players[player_index];

    if (!player->active || player->folded || player->chips <= 0) {
        return false;
    }

    // Already acted and nobody has raised since: nothing more to do.
    if (player->acted_this_round && player->current_bet == game->current_bet) {
        return false;
    }

    int amount_to_call = game->current_bet - player->current_bet;

    switch (action) {
        case ACTION_FOLD:
            player->folded = true;
            player->acted_this_round = true;
            // If only one player is left, they win the pot right away.
            resolve_uncontested_hand(game);
            return true;
        
        case ACTION_CHECK:
            // You can only check when there is nothing to call.
            if (amount_to_call != 0) {
                return false;
            }

            player->acted_this_round = true;
            return true;

        case ACTION_CALL:
            // You can only call when there is something to call.
            if (amount_to_call <= 0) {
                return false;
            }

            // Not enough chips to call in full: call all-in for what they have.
            if (amount_to_call > player->chips) {
                amount_to_call = player->chips;
            }

            // Move the chips from the player into the pot.
            player->chips -= amount_to_call;
            player->current_bet += amount_to_call;
            player->total_bet += amount_to_call;
            game->pot += amount_to_call;
            player->acted_this_round = true;
            return true;

        case ACTION_RAISE: {
            // A raise must be bigger than the current bet.
            if (raise_amount <= game->current_bet) {
                return false;
            }

            // Someone went all-in for less than a full raise, so betting was not
            // "reopened": players who already acted may only call or fold.
            if (player->acted_this_round) {
                return false;
            }

            // Chips needed on top of what this player already bet this street.
            int amount_to_add = raise_amount - player->current_bet;

            if (amount_to_add > player->chips) {
                return false;
            }

            // How much this raises the bet by. A legal raise must be at least as big
            // as the last raise (min_raise), unless the player is going all-in.
            int raise_increment = raise_amount - game->current_bet;

            bool full_raise = raise_increment >= game->min_raise;
            bool short_all_in = amount_to_add == player->chips;

            if (!full_raise && !short_all_in) {
                return false;
            }

            player->chips -= amount_to_add;
            player->current_bet = raise_amount;
            player->total_bet += amount_to_add;
            game->pot += amount_to_add;

            game->current_bet = raise_amount;
            player->acted_this_round = true;

            // A full raise sets the new minimum raise and "reopens" the betting:
            // everyone else who can still bet must act again.
            if (full_raise) {
                game->min_raise = raise_increment;

                for (int i = 0; i < game->player_count; i++) {
                    if (i != player_index &&
                        game->players[i].active &&
                        !game->players[i].folded &&
                        game->players[i].chips > 0) {

                        game->players[i].acted_this_round = false;
                    }
                }
            }

            return true;
        }

        default:
            return false;
    }
}

/* Start a new street: nobody has bet or acted yet. */
void start_betting_round(Game *game) {
    game->current_bet = 0;
    game->min_raise = game->big_blind;

    for (int i = 0; i < game->player_count; i++) {
        game->players[i].current_bet = 0;
        game->players[i].acted_this_round = false;
    }
}

/* Take the forced small and big blind bets at the start of a hand.
 * A player who cannot afford a blind posts what they have (all-in). */
bool post_blinds(Game *game) {
    if (game->player_count < 2) {
        return false;
    }

    int small_blind_player;
    int big_blind_player;

    get_blind_positions(game, &small_blind_player, &big_blind_player);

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

    /* A short-stacked big blind must not leave the bet to match below the small blind. */
    game->current_bet = big_amount > small_amount ? big_amount : small_amount;
    game->min_raise = game->big_blind;

    return true;
}

/*
 * Decide who acts first on this street:
 *   - preflop, heads-up (2 players): the dealer, who is also the small blind
 *   - preflop, 3+ players: the seat after the big blind ("under the gun"),
 *     which is dealer + 3
 *   - after the flop: the first seat after the dealer
 * Then skip anyone who has folded or is all-in. current_player = -1 means
 * nobody can act (everyone left is all-in).
 */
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
        // The % wraps around the table: after the last seat comes seat 0.
        int position = (start_position + i) % game->player_count;
        Player *player = &game->players[position];

        if (player->active && !player->folded && player->chips > 0) {
            game->current_player = position;
            return;
        }
    }
    
    game->current_player = -1;
}

/* Move current_player to the next seat that can still act (not folded,
 * not all-in), going clockwise. Returns false if there is nobody. */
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

/* The street is over when every player who can still bet has acted AND
 * has matched the current bet. Folded and all-in players are skipped. */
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

/*
 * Betting on this street is finished: deal the next street's cards and
 * start a new betting round. After the river, move to SHOWDOWN.
 *
 * If everyone left is all-in, nobody can bet, so it calls itself again to
 * run out the remaining cards straight to the showdown.
 */
bool advance_stage(Game *game) {
    if (game->hand_complete) {
        return false;
    }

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
        // Nobody can act: deal the next street immediately.
        return advance_stage(game);
    }

    return true;
}

/*
 * Split the chips in the middle into a main pot and side pots.
 *
 * Side pots exist because an all-in player can only win as much from each
 * opponent as they put in themselves. Example: Ana is all-in for 100, Ben
 * and Cal each bet 300.
 *   Main pot: 100 from each of the 3 = 300   (Ana, Ben, Cal can win it)
 *   Side pot: 200 more from Ben and Cal = 400 (only Ben and Cal can win it)
 *
 * Method: take the bet levels from smallest to largest. Each level makes one
 * pot, holding everyone's chips between the previous level and this one.
 * Only players who reached that level and have not folded may win it.
 * Folded players' chips still count toward the pots they paid into.
 */
int calculate_pots(Game *game, Pot pots[MAX_PLAYERS]) {
    int pot_count = 0;
    int previous_bet = 0;

    while (1) {
        int smallest_bet = 0;

        for (int i = 0; i < game->player_count; i++) {
            int bet = game->players[i].total_bet;

            if (bet > previous_bet &&
                (smallest_bet == 0 || bet < smallest_bet)) {
                smallest_bet = bet;
            }
        }

        // No bet above the previous level: every chip has been assigned.
        if (smallest_bet == 0) {
            break;
        }

        int contributors = 0;

        for (int i = 0; i < game->player_count; i++) {
            if (game->players[i].total_bet >= smallest_bet) {
                contributors++;
            }
        }

        // Only one player bet this much: no one called it, so it is not a pot
        // (return_uncalled_bets already gave that excess back).
        if (contributors < 2) {
            break;
        }

        int contribution = smallest_bet - previous_bet;

        Pot *pot = &pots[pot_count];
        pot->amount = 0;
        pot->eligible_count = 0;

        for (int i = 0; i < game->player_count; i++) {
            int bet = game->players[i].total_bet;
            int amount = bet - previous_bet;

            if (amount < 0) {
                amount = 0;
            }

            if (amount > contribution) {
                amount = contribution;
            }

            pot->amount += amount;

            // Eligible to win this pot: paid the full level and still in the hand.
            if (bet >= smallest_bet &&
                !game->players[i].folded &&
                game->players[i].active) {
                pot->eligible_players[pot->eligible_count++] = i;
            }
        }

        previous_bet = smallest_bet;
        pot_count++;
    }

    return pot_count;
}

/*
 * If one player bet more than anyone else could call (e.g. bet 500 when the
 * only caller had 200 left), the extra 300 was never matched. It goes back
 * to the bettor instead of into a pot.
 */
void return_uncalled_bets(Game *game) {
    int highest_bet = 0;
    int second_highest_bet = 0;
    int highest_player = -1;

    for (int i = 0; i < game->player_count; i++) {
        int bet = game->players[i].total_bet;

        if (bet > highest_bet) {
            second_highest_bet = highest_bet;
            highest_bet = bet;
            highest_player = i;
        } else if (bet > second_highest_bet) {
            second_highest_bet = bet;
        }
    }

    if (highest_player == -1) {
        return;
    }

    int refund = highest_bet - second_highest_bet;

    if (refund <= 0) {
        return;
    }

    Player *player = &game->players[highest_player];

    player->chips += refund;
    player->total_bet -= refund;
    game->pot -= refund;
}

/*
 * Pay each pot to the best hand among the players eligible for it.
 * result.groups lists hands best-first, so for each pot we walk down the
 * groups until we find one with an eligible player. Tied players split
 * the pot; any odd chips left over go one each to the first winners.
 */
bool award_pots(Game *game, Pot pots[MAX_PLAYERS], int pot_count, ShowdownResult result) {

    for (int p = 0; p < pot_count; p++) {
        int winners[MAX_PLAYERS];
        int winner_count = 0;

        for (int g = 0; g < result.group_count; g++) {
            winner_count = 0;

            for (int i = 0; i < result.groups[g].count; i++) {
                int player_index = result.groups[g].player_indices[i];

                for (int j = 0; j < pots[p].eligible_count; j++) {
                    if (player_index == pots[p].eligible_players[j]) {
                        winners[winner_count++] = player_index;
                        break;
                    }
                }
            }

            if (winner_count > 0) {
                break;
            }
        }

        if (winner_count == 0) {
            return false;
        }

        // Split evenly; % gives the odd chips that do not divide equally.
        int share = pots[p].amount / winner_count;
        int remainder = pots[p].amount % winner_count;

        for (int i = 0; i < winner_count; i++) {
            int player_index = winners[i];

            game->players[player_index].chips += share;

            if (remainder > 0) {
                game->players[player_index].chips++;
                remainder--;
            }
        }
    }

    game->pot = 0;

    for (int i = 0; i < game->player_count; i++) {
        game->players[i].total_bet = 0;
        game->players[i].current_bet = 0;
    }

    return true;
}

/* If everyone except one player has folded, that player wins the whole pot
 * without showing their cards. Returns false if 2+ players are still in. */
bool resolve_uncontested_hand(Game *game) {
    int remaining_players = 0;
    int winner_index = -1;

    for (int i=0; i < game->player_count; i++) {
        Player *player = &game->players[i];

        if (player->active && !player->folded) {
            remaining_players++;
            winner_index = i;
        }
    }

    if (remaining_players != 1) {
        return false;
    }

    game->players[winner_index].chips += game->pot;

    game->pot = 0;

    for (int i = 0; i < game->player_count; i++) {
        game->players[i].current_bet = 0;
        game->players[i].total_bet = 0;
        game->players[i].acted_this_round = false;
    }

    game->hand_complete = true;
    game->current_player = -1;

    return true;
}

/*
 * End of the hand with 2+ players left: refund any uncalled bet, build the
 * main and side pots, rank the hands, and pay out.
 */
bool resolve_showdown(Game *game) {
    if (game->stage != SHOWDOWN || game->hand_complete) {
        return false;
    }

    return_uncalled_bets(game);

    Pot pots[MAX_PLAYERS];
    int pot_count = calculate_pots(game, pots);

    if (pot_count == 0) {
        return false;
    }

    ShowdownResult result = evaluate_showdown(game);

    if (!award_pots(game, pots, pot_count, result)) {
        return false;
    }

    game->hand_complete = true;
    game->current_player = -1;

    return true;
}