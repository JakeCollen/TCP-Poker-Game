/*
 * poker.h
 *
 * Shared types for the poker game engine (src/game/). Everything here is pure
 * game state: cards, players, the table, and the results of a showdown.
 * None of it knows about sockets or networking; the server (server.c) owns a
 * single Game and calls these functions when players act.
 */

#ifndef POKER_H     /* include guard: stops this header being included twice */
#define POKER_H

#include <stdbool.h>

#define DECK_SIZE 52            /* 4 suits x 13 ranks */
#define MAX_PLAYERS 10          /* most seats at one table */
#define HOLE_CARDS 2            /* private cards each player is dealt */
#define MAX_COMMUNITY_CARDS 5   /* flop (3) + turn (1) + river (1) */

/* ---- Cards ------------------------------------------------------------ */

typedef enum {
    HEARTS,
    DIAMONDS,
    CLUBS,
    SPADES
} Suit;

/* Ranks start at 2 so the enum value equals the card's face value
 * (TWO == 2 ... TEN == 10, JACK == 11 ... ACE == 14). This makes comparing
 * cards and spotting straights simple integer arithmetic. */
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

/* The streets of a hand, in order. advance_stage() moves through these. */
typedef enum {
    PREFLOP,    /* only hole cards dealt */
    FLOP,       /* first 3 community cards */
    TURN,       /* 4th community card */
    RIVER,      /* 5th community card */
    SHOWDOWN    /* betting is over; compare hands */
} GameStage;

typedef struct {
    Suit suit;
    Rank rank;
} Card;

/* A deck is an array of 52 cards plus an index of the next card to deal.
 * Dealing just reads cards[next_card] and moves the index forward. */
typedef struct {
    Card cards[DECK_SIZE];
    int next_card;
} Deck;

/* ---- Players ---------------------------------------------------------- */

typedef struct {
    char name[32];
    int chips;                      /* chips still in front of the player */
    Card hole_cards[HOLE_CARDS];
    bool folded;                    /* gave up this hand */
    bool active;                    /* dealt into this hand (has chips) */
    int current_bet;                /* chips put in on THIS street only */
    int total_bet;                  /* chips put in over the WHOLE hand;
                                       used to build side pots */
    bool acted_this_round;          /* has made a decision on this street */
} Player;

/* ---- Hand evaluation -------------------------------------------------- */

/* Hand categories from weakest to strongest. Because the enum values are
 * in order, a better hand is simply a bigger number. */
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

/* The value of a player's best 5-card hand. Two hands are compared by
 * `rank` first; if equal, the tiebreakers are compared in order
 * (e.g. for two pair: high pair, low pair, kicker). */
typedef struct {
    HandRank rank;
    int tiebreakers[5];
} HandResult;

/* Players whose hands are exactly equal (they split a pot). */
typedef struct {
    int player_indices[MAX_PLAYERS];
    int count;
} HandGroup;

/* Showdown result: groups of tied players, best group first.
 * groups[0] holds the winner(s), groups[1] the next best, and so on.
 * Side pots need this full ordering, not just the single winner. */
typedef struct {
    HandGroup groups[MAX_PLAYERS];
    int group_count;
} ShowdownResult;

/* One pot (the main pot or a side pot) and who is allowed to win it.
 * A player who went all-in for less can only win the part of the pot
 * that they matched. */
typedef struct {
    int amount;
    int eligible_players[MAX_PLAYERS];
    int eligible_count;
} Pot;

/* ---- The table -------------------------------------------------------- */

/* The entire state of one poker table. The server keeps exactly one. */
typedef struct {
    Deck deck;
    Player players[MAX_PLAYERS];

    int player_count;               /* seats in use */
    Card community_cards[MAX_COMMUNITY_CARDS];
    int community_card_count;
    GameStage stage;
    bool hand_complete;             /* hand finished (pot awarded) */

    int pot;                        /* total chips in the middle */
    int current_player;             /* seat whose turn it is */
    int dealer_position;            /* seat with the dealer button */
    int starting_chips;
    int small_blind;
    int big_blind;

    int current_bet;                /* highest bet on this street; others
                                       must match it to stay in */
    int min_raise;                  /* smallest legal raise increment */
} Game;

/* What a player can do on their turn. ("All-in" is a raise or call for
 * all their chips, so it does not need its own action.) */
typedef enum {
    ACTION_FOLD,
    ACTION_CHECK,
    ACTION_CALL,
    ACTION_RAISE
} ActionType;

/* ---- deck.c ----------------------------------------------------------- */
void initialize_deck(Deck *deck);
void shuffle_deck(Deck *deck);
bool deal_card(Deck *deck, Card *card);

/* ---- game.c: table setup, betting rules, pots ------------------------- */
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

/* ---- hand_eval.c: scoring hands --------------------------------------- */
HandResult evaluate_hand(Player *player, Card* community_cards);
int compare_hands(HandResult hand1, HandResult hand2);
ShowdownResult evaluate_showdown(Game *game);

/* ---- game.c: paying out ----------------------------------------------- */
int calculate_pots(Game *game, Pot pots[MAX_PLAYERS]);
void return_uncalled_bets(Game *game);
bool award_pots(Game *game, Pot pots[MAX_PLAYERS], int pot_count, ShowdownResult result);
bool resolve_uncontested_hand(Game *game);
bool resolve_showdown(Game *game);

/* ---- betting.c: driving a hand forward -------------------------------- */

/* What step_hand() tells the server to do next. */
typedef enum {
    STEP_ACTION_NEEDED,     /* game->current_player must act: prompt them */
    STEP_NEW_STREET,        /* a new card was dealt; call step_hand again */
    STEP_SHOWDOWN,          /* betting is finished: compare hands */
    STEP_HAND_COMPLETE,     /* everyone else folded; pot already awarded */
    STEP_ERROR              /* should never happen */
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
