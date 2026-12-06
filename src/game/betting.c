/*
 * betting.c
 *
 * Hand-flow helpers built on top of the primitives in game.c.
 *
 * game.c knows how to apply one action, deal cards and settle pots.
 * This file answers "what happens next?": who acts, when a street is over,
 * when the board must simply be run out because everyone is all-in, and how
 * to set up the following hand (dealer rotation, removing busted players).
 *
 * Nothing here touches the network, so it is fully unit-testable.
 */

#include "poker.h"

/* Players who are still in the hand and have chips left to bet. */
int count_can_act(const Game *game) {
    int count = 0;

    for (int i = 0; i < game->player_count; i++) {
        const Player *player = &game->players[i];

        if (player->active && !player->folded && player->chips > 0) {
            count++;
        }
    }

    return count;
}

/* True if this player still owes the table a decision this street. */
bool player_needs_to_act(const Game *game, int player_index) {
    if (player_index < 0 || player_index >= game->player_count) {
        return false;
    }

    const Player *player = &game->players[player_index];

    if (!player->active || player->folded || player->chips <= 0) {
        return false;
    }

    return !(player->acted_this_round &&
             player->current_bet == game->current_bet);
}

/*
 * True when no further betting can happen this street.
 *
 * This is betting_round_complete() plus the "everyone else is all-in" case:
 * if at most one player can still bet and nobody is facing a bet, there is
 * nothing left to decide, so the street is closed.
 */
bool betting_over(Game *game) {
    if (betting_round_complete(game)) {
        return true;
    }

    if (count_can_act(game) >= 2) {
        return false;
    }

    for (int i = 0; i < game->player_count; i++) {
        Player *player = &game->players[i];

        if (player->active && !player->folded && player->chips > 0 &&
            player->current_bet < game->current_bet) {
            return false;   /* this player still has to call or fold */
        }
    }

    for (int i = 0; i < game->player_count; i++) {
        game->players[i].acted_this_round = true;
    }

    return true;
}

/* Move current_player to the next seat that owes a decision. */
bool advance_to_next_actor(Game *game) {
    for (int i = 0; i < game->player_count; i++) {
        if (!advance_turn(game)) {
            return false;
        }

        if (player_needs_to_act(game, game->current_player)) {
            return true;
        }
    }

    return false;
}

/*
 * Perform one transition of the hand and report what the caller should do.
 * Call repeatedly until it returns something other than STEP_NEW_STREET.
 */
StepResult step_hand(Game *game) {
    if (game->hand_complete) {
        return STEP_HAND_COMPLETE;
    }

    if (game->stage == SHOWDOWN) {
        return STEP_SHOWDOWN;
    }

    if (betting_over(game)) {
        if (!advance_stage(game)) {
            return STEP_ERROR;
        }

        return game->stage == SHOWDOWN ? STEP_SHOWDOWN : STEP_NEW_STREET;
    }

    if (!player_needs_to_act(game, game->current_player)) {
        if (!advance_to_next_actor(game)) {
            return STEP_ERROR;
        }
    }

    return STEP_ACTION_NEEDED;
}

/* Seat indices of the blinds for the current dealer position. */
void get_blind_positions(const Game *game, int *small_blind, int *big_blind) {
    if (game->player_count == 2) {
        /* Heads-up: the dealer posts the small blind. */
        *small_blind = game->dealer_position;
        *big_blind = (game->dealer_position + 1) % game->player_count;
    } else {
        *small_blind = (game->dealer_position + 1) % game->player_count;
        *big_blind = (game->dealer_position + 2) % game->player_count;
    }
}

/*
 * Reset the table and begin a new hand: shuffle, deal hole cards, post
 * blinds and point current_player at the first seat to act.
 * Every seated player must have chips (see prepare_next_hand).
 */
bool start_hand(Game *game) {
    int funded = 0;

    for (int i = 0; i < game->player_count; i++) {
        if (game->players[i].active && game->players[i].chips > 0) {
            funded++;
        }
    }

    if (funded < 2) {
        return false;
    }

    initialize_deck(&game->deck);

    game->stage = PREFLOP;
    game->hand_complete = false;
    game->community_card_count = 0;
    game->pot = 0;
    game->current_bet = 0;
    game->min_raise = game->big_blind;

    for (int i = 0; i < game->player_count; i++) {
        game->players[i].folded = false;
        game->players[i].current_bet = 0;
        game->players[i].total_bet = 0;
        game->players[i].acted_this_round = false;
    }

    if (!deal_hole_cards(game)) {
        return false;
    }

    start_betting_round(game);

    if (!post_blinds(game)) {
        return false;
    }

    set_first_to_act(game, true);

    return game->current_player != -1;
}

/*
 * Fold a player regardless of whose turn it is (used when someone
 * disconnects). Their chips stay in the pot.
 */
bool force_fold(Game *game, int player_index) {
    if (game->hand_complete ||
        player_index < 0 || player_index >= game->player_count) {
        return false;
    }

    Player *player = &game->players[player_index];

    if (!player->active || player->folded) {
        return false;
    }

    player->folded = true;
    player->acted_this_round = true;

    resolve_uncontested_hand(game);

    return true;
}

/*
 * Between hands: drop players who are out of chips or whose owner[] entry is
 * negative (disconnected), compact the seat array, and move the dealer
 * button to the next surviving player. owner[] is a parallel array (seat ->
 * whatever id the caller uses) and is compacted along with the players.
 *
 * Returns the number of players left.
 */
int prepare_next_hand(Game *game, int owner[MAX_PLAYERS]) {
    int count = game->player_count;

    if (count == 0) {
        return 0;
    }

    int next_dealer_old = -1;

    for (int step = 1; step <= count; step++) {
        int i = (game->dealer_position + step) % count;

        if (game->players[i].chips > 0 && owner[i] >= 0) {
            next_dealer_old = i;
            break;
        }
    }

    int write = 0;
    int new_dealer = 0;

    for (int read = 0; read < count; read++) {
        if (game->players[read].chips <= 0 || owner[read] < 0) {
            continue;
        }

        if (read == next_dealer_old) {
            new_dealer = write;
        }

        if (write != read) {
            game->players[write] = game->players[read];
            owner[write] = owner[read];
        }

        write++;
    }

    for (int i = write; i < MAX_PLAYERS; i++) {
        owner[i] = -1;
    }

    game->player_count = write;
    game->dealer_position = new_dealer;

    for (int i = 0; i < write; i++) {
        game->players[i].folded = false;
        game->players[i].current_bet = 0;
        game->players[i].total_bet = 0;
        game->players[i].acted_this_round = false;
    }

    return write;
}
