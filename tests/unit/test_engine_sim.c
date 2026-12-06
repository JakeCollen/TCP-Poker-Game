/*
 * test_engine_sim.c
 *
 * Plays thousands of random games through the game engine (no networking),
 * driving it the same way server.c does: start_hand(), then step_hand() in
 * a loop, applying random legal actions (fold, call/check, raises of random
 * sizes, all-ins) whenever a player must act.
 *
 * After every action and every hand it checks invariants that must always
 * hold:
 *   - chips are never created or destroyed (stacks + pot stay constant)
 *   - no stack goes negative
 *   - the pot is empty once a hand is over
 *   - the engine never reports STEP_ERROR or gets stuck
 *   - a legal action offered to a player is never refused
 *
 * Usage: test_engine_sim [games] [seed]     (defaults: 3000 games, seed 1)
 */

#include <stdio.h>
#include <stdlib.h>
#include "poker.h"

static long errors = 0;

#define FAIL(...) do { printf("  FAIL  " __VA_ARGS__); printf("\n"); errors++; } while (0)

static int table_total(const Game *g) {
    int total = g->pot;
    for (int i = 0; i < g->player_count; i++) {
        total += g->players[i].chips;
    }
    return total;
}

/* Pick a random action for the player to act, like a (very bad) human. */
static bool random_action(Game *g) {
    int seat = g->current_player;
    Player *p = &g->players[seat];
    int to_call = g->current_bet - p->current_bet;
    int all_in_to = p->current_bet + p->chips;
    ActionType passive = to_call > 0 ? ACTION_CALL : ACTION_CHECK;
    int roll = rand() % 100;

    if (roll < 12) {
        return player_action(g, seat, ACTION_FOLD, 0);
    }

    if (roll < 25) {                    /* all-in (raise if possible) */
        if (player_action(g, seat, ACTION_RAISE, all_in_to)) return true;
        return player_action(g, seat, passive, 0);
    }

    if (roll < 45) {                    /* raise a random legal amount */
        int amount = g->current_bet + g->min_raise + rand() % (1 + 4 * g->big_blind);
        if (amount > all_in_to) amount = all_in_to;
        if (player_action(g, seat, ACTION_RAISE, amount)) return true;
        return player_action(g, seat, passive, 0);
    }

    return player_action(g, seat, passive, 0);
}

int main(int argc, char **argv) {
    int games = argc > 1 ? atoi(argv[1]) : 3000;
    srand((unsigned)(argc > 2 ? atoi(argv[2]) : 1));

    long hands = 0, showdowns = 0, multi_pot = 0;

    printf("test_engine_sim\n");

    for (int game_no = 0; game_no < games && errors < 20; game_no++) {
        Game g;
        int owner[MAX_PLAYERS];
        int players = 2 + rand() % (MAX_PLAYERS - 1);    /* 2..10 */

        initialize_game(&g, 1000, 5, 10);
        for (int i = 0; i < players; i++) {
            char name[8];
            snprintf(name, sizeof(name), "P%d", i);
            add_player(&g, name);
            owner[i] = i;
        }

        const int total = table_total(&g);

        for (int hand = 0; hand < 500 && g.player_count >= 2; hand++) {
            if (!start_hand(&g)) {
                FAIL("game %d hand %d: start_hand failed", game_no, hand);
                break;
            }
            hands++;

            for (int steps = 0;; steps++) {
                if (steps > 10000) {
                    FAIL("game %d hand %d: hand never finished", game_no, hand);
                    break;
                }

                StepResult r = step_hand(&g);

                if (r == STEP_ERROR) {
                    FAIL("game %d hand %d: STEP_ERROR", game_no, hand);
                    break;
                }
                if (r == STEP_NEW_STREET) continue;
                if (r == STEP_HAND_COMPLETE) break;

                if (r == STEP_SHOWDOWN) {
                    /* Count how often side pots occur, on a copy. */
                    Game copy = g;
                    Pot pots[MAX_PLAYERS];
                    return_uncalled_bets(&copy);
                    if (calculate_pots(&copy, pots) > 1) multi_pot++;

                    if (!resolve_showdown(&g)) {
                        FAIL("game %d hand %d: resolve_showdown failed", game_no, hand);
                    }
                    showdowns++;
                    break;
                }

                /* STEP_ACTION_NEEDED */
                if (!random_action(&g)) {
                    FAIL("game %d hand %d: a legal action was refused", game_no, hand);
                    break;
                }

                for (int i = 0; i < g.player_count; i++) {
                    if (g.players[i].chips < 0) {
                        FAIL("game %d hand %d: negative stack", game_no, hand);
                    }
                }
                if (table_total(&g) != total) {
                    FAIL("game %d hand %d: chips changed mid-hand", game_no, hand);
                }
            }

            if (g.pot != 0) {
                FAIL("game %d hand %d: pot not empty after hand (%d)", game_no, hand, g.pot);
            }
            if (table_total(&g) != total) {
                FAIL("game %d hand %d: chip leak (%d vs %d)", game_no, hand,
                     table_total(&g), total);
                break;
            }

            prepare_next_hand(&g, owner);
        }
    }

    printf("  %s  %d games, %ld hands, %ld showdowns (%ld with side pots), %ld errors\n",
           errors == 0 ? "PASS" : "FAIL", games, hands, showdowns, multi_pot, errors);
    return errors == 0 ? 0 : 1;
}
