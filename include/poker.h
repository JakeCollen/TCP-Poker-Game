/* Establish shared enums & structs for game */

#ifndef POKER_H
#define POKER_H

#include <stdbool.h>

#define DECK_SIZE 52
#define MAX_PLAYERS 10
#define HOLE_CARDS 2
#define MAX_COMMUNITY_CARDS 5

typedef enum {
    HEARTS,
    DIAMONDS,
    CLUBS,
    SPADES
} Suit;

typedef enum {
    TWO = 2,
    THREE,
    FOUR,
    FIVE,
    SIX,
    SEVEN,
    EIGHT,
    NINE,
    TEN,
    JACK,
    QUEEN,
    KING,
    ACE
} Rank;

typedef enum {
    PREFLOP,
    FLOP,
    TURN,
    RIVER,
    SHOWDOWN
} GameStage;

typedef struct {
    Suit suit;
    Rank rank;
} Card;

typedef struct {
    Card cards[DECK_SIZE];
    int next_card;
} Deck;

typedef struct {
    char name[32];
    int chips;
    Card hole_cards[HOLE_CARDS];
    bool folded;
    bool active;
    int current_bet;
    int total_bet;
    bool acted_this_round;
} Player;

typedef enum {
    HIGH_CARD,
    ONE_PAIR,
    TWO_PAIR,
    THREE_OF_A_KIND,
    STRAIGHT,
    FLUSH,
    FULL_HOUSE,
    FOUR_OF_A_KIND,
    STRAIGHT_FLUSH,
    ROYAL_FLUSH
} HandRank;

typedef struct {
    HandRank rank;
    int tiebreakers[5];
} HandResult;

typedef struct {
    int player_indices[MAX_PLAYERS];
    int count;
} HandGroup;

typedef struct {
    HandGroup groups[MAX_PLAYERS];
    int group_count;
} ShowdownResult;

typedef struct {
    int amount;
    int eligible_players[MAX_PLAYERS];
    int eligible_count;
} Pot;

typedef struct {
    Deck deck;
    Player players[MAX_PLAYERS];

    int player_count;
    Card community_cards[MAX_COMMUNITY_CARDS];
    int community_card_count;
    GameStage stage;
    bool hand_complete;

    int pot;
    int current_player;
    int dealer_position;
    int starting_chips;
    int small_blind;
    int big_blind;

    int current_bet;
    int min_raise;
} Game;

typedef enum {
    ACTION_FOLD,
    ACTION_CHECK,
    ACTION_CALL,
    ACTION_RAISE
} ActionType;

void initialize_deck(Deck *deck);
void shuffle_deck(Deck *deck);
bool deal_card(Deck *deck, Card *card);
void initialize_game(Game *game, int starting_chips, int small_blind, int big_blind);
bool add_player(Game *game, const char *name);
bool deal_hole_cards(Game *game);
bool deal_community_cards(Game *game, int count);
bool player_action(Game *game, int player_index, ActionType action, int raise_amount);
void start_betting_round(Game *game);
bool post_blinds(Game *game);
void set_first_to_act(Game *game, bool preflop);
bool advance_turn(Game *game);
bool betting_round_complete(Game *game);
bool advance_stage(Game *game);
HandResult evaluate_hand(Player *player, Card* community_cards);
int compare_hands(HandResult hand1, HandResult hand2);
ShowdownResult evaluate_showdown(Game *game);
int calculate_pots(Game *game, Pot pots[MAX_PLAYERS]);
void return_uncalled_bets(Game *game);
bool award_pots(Game *game, Pot pots[MAX_PLAYERS], int pot_count, ShowdownResult result);
bool resolve_uncontested_hand(Game *game);
bool resolve_showdown(Game *game);

/* ---- Hand flow helpers (betting.c) ---- */

typedef enum {
    STEP_ACTION_NEEDED,   /* game->current_player must act */
    STEP_NEW_STREET,      /* betting finished, next street dealt; step again */
    STEP_SHOWDOWN,        /* betting finished on the river; call resolve_showdown */
    STEP_HAND_COMPLETE,   /* everyone else folded; pot already awarded */
    STEP_ERROR
} StepResult;

int  count_can_act(const Game *game);
bool player_needs_to_act(const Game *game, int player_index);
bool betting_over(Game *game);
bool advance_to_next_actor(Game *game);
StepResult step_hand(Game *game);
void get_blind_positions(const Game *game, int *small_blind, int *big_blind);
bool start_hand(Game *game);
bool force_fold(Game *game, int player_index);
int  prepare_next_hand(Game *game, int owner[MAX_PLAYERS]);

#endif
