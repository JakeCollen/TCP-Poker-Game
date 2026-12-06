#include <stdio.h>
#include <stdlib.h>
#include "poker.h"

/*
 * Tests for the hand-flow helpers in betting.c, including a randomized
 * "bots play thousands of hands" check that chips are never created or lost.
 */

static int tests_run = 0;
static int tests_passed = 0;

static int check(const char *name, int condition) {
    tests_run++;

    if (condition) {
        tests_passed++;
        printf("PASSED: %s\n", name);
    } else {
        printf("FAILED: %s\n", name);
    }

    return condition;
}

static int total_chips(const Game *game) {
    int total = game->pot;

    for (int i = 0; i < game->player_count; i++) {
        total += game->players[i].chips;
    }

    return total;
}

static void make_game(Game *game, int players, int chips) {
    initialize_game(game, chips, 5, 10);

    for (int i = 0; i < players; i++) {
        char name[16];
        snprintf(name, sizeof(name), "P%d", i);
        add_player(game, name);
    }
}

static void test_blinds_three_players(void) {
    Game game;
    make_game(&game, 3, 1000);

    int ok = start_hand(&game);

    check("3 players: start_hand posts blinds and picks first actor",
          ok &&
          game.pot == 15 &&
          game.current_bet == 10 &&
          game.players[1].current_bet == 5 &&
          game.players[2].current_bet == 10 &&
          game.current_player == 0 &&
          game.stage == PREFLOP);
}

static void test_blinds_heads_up(void) {
    Game game;
    make_game(&game, 2, 1000);

    int ok = start_hand(&game);

    check("heads-up: dealer posts small blind and acts first",
          ok &&
          game.players[0].current_bet == 5 &&
          game.players[1].current_bet == 10 &&
          game.current_player == 0);
}

static void test_short_big_blind(void) {
    Game game;
    make_game(&game, 3, 1000);
    game.players[2].chips = 3;

    int ok = start_hand(&game);

    check("short big blind does not lower the bet to match",
          ok &&
          game.players[2].current_bet == 3 &&
          game.players[2].chips == 0 &&
          game.current_bet == 5);
}

static void test_big_blind_option(void) {
    Game game;
    make_game(&game, 3, 1000);
    start_hand(&game);

    /* UTG calls, SB calls, BB must still get the option to check. */
    int ok = player_action(&game, 0, ACTION_CALL, 0);
    advance_to_next_actor(&game);
    ok = ok && game.current_player == 1;
    ok = ok && player_action(&game, 1, ACTION_CALL, 0);
    ok = ok && step_hand(&game) == STEP_ACTION_NEEDED;
    ok = ok && game.current_player == 2;
    ok = ok && player_action(&game, 2, ACTION_CHECK, 0);
    ok = ok && step_hand(&game) == STEP_NEW_STREET;

    check("big blind gets an option, then the flop is dealt",
          ok && game.stage == FLOP && game.community_card_count == 3);
}

static void test_run_out_when_all_in(void) {
    Game game;
    make_game(&game, 3, 1000);
    game.players[0].chips = 100;
    game.players[1].chips = 100;
    int before = total_chips(&game);

    start_hand(&game);

    /* P0 shoves, P1 calls all-in, P2 calls with plenty behind. */
    int ok = player_action(&game, 0, ACTION_RAISE, 100);
    ok = ok && step_hand(&game) == STEP_ACTION_NEEDED;
    ok = ok && player_action(&game, game.current_player, ACTION_CALL, 0);
    ok = ok && step_hand(&game) == STEP_ACTION_NEEDED;
    ok = ok && player_action(&game, game.current_player, ACTION_CALL, 0);

    StepResult result = STEP_NEW_STREET;
    int guard = 0;
    int streets = 0;

    while (result == STEP_NEW_STREET && guard++ < 10) {
        result = step_hand(&game);
        if (result == STEP_NEW_STREET) streets++;
    }

    ok = ok && result == STEP_SHOWDOWN && game.community_card_count == 5;
    ok = ok && resolve_showdown(&game);

    check("everyone all-in: board runs out with no further action",
          ok && streets == 3 && total_chips(&game) == before);
}

static void test_all_in_vs_covering_caller(void) {
    Game game;
    make_game(&game, 2, 1000);
    game.players[1].chips = 200;
    int before = total_chips(&game);

    start_hand(&game);

    /* Dealer (SB) raises to 500; short-stacked BB calls all-in for 200. */
    int ok = player_action(&game, 0, ACTION_RAISE, 500);
    ok = ok && step_hand(&game) == STEP_ACTION_NEEDED && game.current_player == 1;
    ok = ok && player_action(&game, 1, ACTION_CALL, 0);

    StepResult result;
    int guard = 0;
    do {
        result = step_hand(&game);
    } while (result == STEP_NEW_STREET && guard++ < 10);

    ok = ok && result == STEP_SHOWDOWN && resolve_showdown(&game);

    /* Whatever the outcome, the uncalled 300 must have come back. */
    int p0 = game.players[0].chips;
    int p1 = game.players[1].chips;

    check("uncalled bet is returned and chips are conserved",
          ok && total_chips(&game) == before &&
          ((p0 == 1200 && p1 == 0) || (p0 == 800 && p1 == 400) ||
           (p0 == 1000 && p1 == 200)));
}

static void test_force_fold(void) {
    Game game;
    make_game(&game, 3, 1000);
    start_hand(&game);
    int before = total_chips(&game);

    int ok = force_fold(&game, 1);
    ok = ok && !game.hand_complete;
    ok = ok && !force_fold(&game, 1);            /* already folded */
    ok = ok && force_fold(&game, 0);
    ok = ok && game.hand_complete;

    check("force_fold ends the hand when one player remains",
          ok && step_hand(&game) == STEP_HAND_COMPLETE &&
          game.players[2].chips == 1000 + 5 &&
          total_chips(&game) == before);
}

static void test_prepare_next_hand(void) {
    Game game;
    make_game(&game, 4, 1000);
    game.players[0].chips = 0;
    game.players[1].chips = 100;
    game.players[2].chips = 200;
    game.players[3].chips = 300;
    game.dealer_position = 0;

    int owner[MAX_PLAYERS];
    for (int i = 0; i < MAX_PLAYERS; i++) owner[i] = (i < 4) ? 10 + i : -1;

    int left = prepare_next_hand(&game, owner);

    int ok = left == 3 && game.player_count == 3 &&
             game.players[0].chips == 100 &&
             game.players[1].chips == 200 &&
             game.players[2].chips == 300 &&
             owner[0] == 11 && owner[1] == 12 && owner[2] == 13 &&
             owner[3] == -1 &&
             game.dealer_position == 0;      /* button moves to old seat 1 */

    check("busted player removed, seats compacted, button moves on", ok);

    /* Dealer on the last seat wraps to the first survivor. */
    game.dealer_position = 2;
    left = prepare_next_hand(&game, owner);
    check("button wraps around the table",
          left == 3 && game.dealer_position == 0);

    /* A disconnected seat (owner < 0) is dropped even with chips. */
    owner[1] = -1;
    game.dealer_position = 0;
    left = prepare_next_hand(&game, owner);
    check("disconnected player is removed and button skips them",
          left == 2 && game.players[0].chips == 100 &&
          game.players[1].chips == 300 && game.dealer_position == 1);
}

/* ---- Randomized play ---------------------------------------------- */

static void random_action(Game *game) {
    int seat = game->current_player;
    Player *player = &game->players[seat];
    int to_call = game->current_bet - player->current_bet;
    int roll = rand() % 100;
    int all_in_total = player->current_bet + player->chips;
    bool done = false;

    if (roll < 8 && to_call > 0) {
        done = player_action(game, seat, ACTION_FOLD, 0);
    } else if (roll >= 55 && roll < 85) {
        int target = game->current_bet + game->min_raise + rand() % 40;
        if (target > all_in_total) target = all_in_total;
        done = player_action(game, seat, ACTION_RAISE, target);
    } else if (roll >= 85) {
        if (all_in_total > game->current_bet) {
            done = player_action(game, seat, ACTION_RAISE, all_in_total);
        } else {
            done = player_action(game, seat, ACTION_CALL, 0);
        }
    }

    if (!done) {
        done = to_call == 0
             ? player_action(game, seat, ACTION_CHECK, 0)
             : player_action(game, seat, ACTION_CALL, 0);
    }

    if (!done) {
        printf("  random_action: no legal check/call for seat %d\n", seat);
        exit(2);
    }
}

static int play_random_hands(int hands, unsigned seed) {
    srand(seed);

    Game game;
    int owner[MAX_PLAYERS];
    int completed = 0;
    int showdowns = 0;

    for (int hand = 0; hand < hands; hand++) {
        /* New table whenever fewer than two players are left. */
        if (hand == 0 || game.player_count < 2) {
            int players = 2 + rand() % (MAX_PLAYERS - 1);
            initialize_game(&game, 1000, 5, 10);
            for (int i = 0; i < players; i++) {
                char name[16];
                snprintf(name, sizeof(name), "B%d", i);
                add_player(&game, name);
                game.players[i].chips = 15 + rand() % 1500;  /* uneven stacks */
                owner[i] = i;
            }
            for (int i = players; i < MAX_PLAYERS; i++) owner[i] = -1;
        }

        if (!start_hand(&game)) {
            printf("  hand %d: start_hand failed\n", hand);
            return 0;
        }

        int expected = total_chips(&game);
        bool finished = false;

        for (int guard = 0; guard < 1000 && !finished; guard++) {
            StepResult result = step_hand(&game);

            if (total_chips(&game) != expected) {
                printf("  hand %d: chips not conserved mid-hand\n", hand);
                return 0;
            }

            switch (result) {
                case STEP_NEW_STREET:
                    break;
                case STEP_ACTION_NEEDED:
                    random_action(&game);
                    break;
                case STEP_SHOWDOWN:
                    if (!resolve_showdown(&game)) {
                        printf("  hand %d: resolve_showdown failed\n", hand);
                        return 0;
                    }
                    showdowns++;
                    finished = true;
                    break;
                case STEP_HAND_COMPLETE:
                    finished = true;
                    break;
                default:
                    printf("  hand %d: STEP_ERROR\n", hand);
                    return 0;
            }
        }

        if (!finished || game.pot != 0 || total_chips(&game) != expected) {
            printf("  hand %d: bad end state (finished=%d pot=%d total=%d expected=%d)\n",
                   hand, finished, game.pot, total_chips(&game), expected);
            return 0;
        }

        completed++;
        prepare_next_hand(&game, owner);
    }

    printf("  (%d hands, %d reached showdown)\n", completed, showdowns);
    return 1;
}

int main(void) {
    printf("\n========== BETTING / HAND FLOW TESTS ==========\n\n");

    test_blinds_three_players();
    test_blinds_heads_up();
    test_short_big_blind();
    test_big_blind_option();
    test_run_out_when_all_in();
    test_all_in_vs_covering_caller();
    test_force_fold();
    test_prepare_next_hand();

    check("random play, seed 1: chips conserved, no stuck hands",
          play_random_hands(3000, 1));
    check("random play, seed 2: chips conserved, no stuck hands",
          play_random_hands(3000, 2));

    printf("\n===============================================\n");
    printf("Results: %d/%d tests passed\n", tests_passed, tests_run);
    printf("===============================================\n");

    return tests_passed == tests_run ? 0 : 1;
}
