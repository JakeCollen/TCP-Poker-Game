
// server.c
//
// TCP poker server. One process, one table, up to MAX_PLAYERS players.
// A single select() loop handles new connections, client commands and the
// turn / between-hands timers, so there is no threading and no locking.
//
// Poker rules live in src/game/, the wire format in src/common/protocol.c;
// this file connects the two.

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdbool.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <signal.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#include "poker.h"
#include "protocol.h"
#include "render.h"

#define MAX_CLIENTS MAX_PLAYERS
#define OUT_BUFFER 4096

#define STARTING_CHIPS 1000
#define SMALL_BLIND 5
#define BIG_BLIND 10
#define DEFAULT_TURN_TIMEOUT 60     // seconds; 0 disables the turn timer
#define DEFAULT_HAND_DELAY 5        // seconds between hands

// MODE_UNKNOWN: nothing received yet. A client whose first line is "NAME <x>"
// is one of our programs (MODE_PROTOCOL). Anything else is a person typing in
// a plain terminal (nc, telnet): MODE_PLAIN, and the server writes readable
// text for them instead of protocol lines.
enum { MODE_UNKNOWN, MODE_PROTOCOL, MODE_PLAIN };

typedef struct {
    int socket_fd;
    int player_id;
    LineBuffer inbuf;
    char name[MAX_NAME_LEN + 1];
    bool named;         // has sent NAME
    bool seated;        // currently has a seat in the game
    bool eliminated;    // busted out of the current game
    int mode;           // MODE_* : how this client talks to us
    Renderer renderer;  // turns protocol into text for MODE_PLAIN clients
} Client;

typedef enum {
    PHASE_LOBBY,            // waiting for the host to START
    PHASE_IN_HAND,          // a hand is being played
    PHASE_BETWEEN_HANDS     // short pause after a hand
} Phase;

static Client clients[MAX_CLIENTS];

static Game game;
static int owner[MAX_PLAYERS];          // game seat -> client slot (-1: none)
static int chips_before[MAX_PLAYERS];   // for reporting winnings
static Phase phase = PHASE_LOBBY;
static int hand_number = 0;

static time_t deadline = 0;             // 0 = no timer running
static int turn_timeout = DEFAULT_TURN_TIMEOUT;
static int hand_delay = DEFAULT_HAND_DELAY;

static void progress(void);

/* ---- Sending ---------------------------------------------------------- */

static void deliver(int fd, const char *message);

static void sendf(int fd, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
static void broadcastf(const char *fmt, ...)
    __attribute__((format(printf, 1, 2)));

static void sendf(int fd, const char *fmt, ...) {
    char message[OUT_BUFFER];
    va_list args;

    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);

    deliver(fd, message);
}

// Send a message to one client. Plain-terminal players get each protocol line
// turned into readable text (CRLF line ends so telnet shows it properly).
static void deliver(int fd, const char *message) {
    int slot = -1;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd == fd) {
            slot = i;
            break;
        }
    }

    if (slot < 0 || clients[slot].mode != MODE_PLAIN) {
        send_message(fd, message);
        return;
    }

    char copy[OUT_BUFFER];
    char text[OUT_BUFFER];
    char reply[2 * OUT_BUFFER];
    size_t reply_len = 0;

    snprintf(copy, sizeof(copy), "%s", message);
    reply[0] = '\0';

    for (char *line = strtok(copy, "\n"); line != NULL;
         line = strtok(NULL, "\n")) {
        renderer_feed(&clients[slot].renderer, line, text, sizeof(text));

        for (const char *p = text; *p != '\0' &&
                                   reply_len + 2 < sizeof(reply); p++) {
            if (*p == '\n') reply[reply_len++] = '\r';
            reply[reply_len++] = *p;
        }
    }

    reply[reply_len] = '\0';

    if (reply_len > 0) {
        send_message(fd, reply);
    }
}

// Send a message to every connected client
static void broadcast(const char *message) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd != -1) {
            deliver(clients[i].socket_fd, message);
        }
    }
}

static void broadcastf(const char *fmt, ...) {
    char message[OUT_BUFFER];
    va_list args;

    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);

    broadcast(message);
}

/* ---- Small helpers ---------------------------------------------------- */

static void client_label(int slot, char *out, size_t size) {
    if (clients[slot].named) {
        snprintf(out, size, "%s", clients[slot].name);
    } else {
        snprintf(out, size, "Guest%d", clients[slot].player_id);
    }
}

static int seat_of_client(int slot) {
    for (int i = 0; i < game.player_count; i++) {
        if (owner[i] == slot) {
            return i;
        }
    }

    return -1;
}

// The host is the earliest-connected player who has joined the table.
static int host_slot(void) {
    int best = -1;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd != -1 && clients[i].named &&
            (best == -1 || clients[i].player_id < clients[best].player_id)) {
            best = i;
        }
    }

    return best;
}

static int count_named(void) {
    int count = 0;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd != -1 && clients[i].named) {
            count++;
        }
    }

    return count;
}

static void snapshot_chips(void) {
    for (int i = 0; i < game.player_count; i++) {
        chips_before[i] = game.players[i].chips;
    }
}

static void set_timer(int seconds) {
    deadline = seconds > 0 ? time(NULL) + seconds : 0;
}

// Strip control characters so one player cannot mess with another's terminal.
static void sanitize_text(char *text) {
    for (char *p = text; *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;

        if (c < 32 || c == 127) {
            *p = (c == '\t') ? ' ' : '?';
        }
    }
}

/* ---- Table snapshots -------------------------------------------------- */

static void build_table(char *buffer, size_t size, bool show_turn) {
    size_t len = 0;
    int small_blind = -1;
    int big_blind = -1;

    if (game.player_count >= 2) {
        get_blind_positions(&game, &small_blind, &big_blind);
    }

    int turn = (show_turn && phase == PHASE_IN_HAND && !game.hand_complete)
                   ? game.current_player : -1;

    len += (size_t)snprintf(buffer + len, size - len,
                            "TABLE %s %d %d %d %d %d %d %d\n",
                            stage_name(game.stage), game.pot,
                            game.current_bet, game.dealer_position,
                            small_blind, big_blind, turn,
                            game.player_count);

    for (int i = 0; i < game.player_count && len < size; i++) {
        const Player *p = &game.players[i];
        const char *status = "ACTIVE";

        if (p->folded) {
            status = "FOLDED";
        } else if (p->chips == 0) {
            status = "ALLIN";
        }

        len += (size_t)snprintf(buffer + len, size - len,
                                "SEAT %d %s %d %d %s\n",
                                i, p->name, p->chips, p->current_bet, status);
    }

    if (len < size) {
        len += (size_t)snprintf(buffer + len, size - len, "BOARD");

        if (game.community_card_count == 0) {
            len += (size_t)snprintf(buffer + len, size - len, " -");
        }

        for (int i = 0; i < game.community_card_count && len < size; i++) {
            char card[3];
            card_to_string(game.community_cards[i], card);
            len += (size_t)snprintf(buffer + len, size - len, " %s", card);
        }

        len += (size_t)snprintf(buffer + len, size - len, "\nENDTABLE\n");
    }
}

static void broadcast_table(bool show_turn) {
    char buffer[OUT_BUFFER];

    build_table(buffer, sizeof(buffer), show_turn);
    broadcast(buffer);
}

static void send_hole_cards(int seat) {
    int slot = owner[seat];

    if (slot < 0) {
        return;
    }

    char first[3];
    char second[3];

    card_to_string(game.players[seat].hole_cards[0], first);
    card_to_string(game.players[seat].hole_cards[1], second);

    sendf(clients[slot].socket_fd, "HOLE %s %s\n", first, second);
}

/* ---- Game session ----------------------------------------------------- */

static void lobby_reset(void) {
    initialize_game(&game, STARTING_CHIPS, SMALL_BLIND, BIG_BLIND);

    for (int i = 0; i < MAX_PLAYERS; i++) {
        owner[i] = -1;
    }

    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].seated = false;
        clients[i].eliminated = false;
    }

    phase = PHASE_LOBBY;
    hand_number = 0;
    deadline = 0;
}

// Give a seat to every joined player who does not have one yet.
// Only called between hands, so the seat array is never changed mid-hand.
static void seat_waiting_players(void) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        Client *c = &clients[i];

        if (c->socket_fd == -1 || !c->named || c->seated || c->eliminated) {
            continue;
        }

        if (game.player_count >= MAX_PLAYERS) {
            break;
        }

        if (add_player(&game, c->name)) {
            owner[game.player_count - 1] = i;
            c->seated = true;
        }
    }
}

static void end_game(void) {
    if (game.player_count == 1) {
        broadcastf("GAMEOVER %s\n", game.players[0].name);
        printf("Game over. Winner: %s\n", game.players[0].name);
    } else {
        broadcast("MSG Not enough players to continue; the game has ended.\n");
        printf("Game ended: not enough players.\n");
    }

    lobby_reset();
    broadcast("MSG Back in the lobby. The host can type /start to play again.\n");
}

static void start_hand_now(void) {
    hand_number++;

    if (!start_hand(&game)) {
        broadcast("ERROR Could not start the hand.\n");
        end_game();
        return;
    }

    phase = PHASE_IN_HAND;
    deadline = 0;

    printf("Hand %d: %d players, dealer %s.\n", hand_number,
           game.player_count, game.players[game.dealer_position].name);

    broadcastf("HAND %d %s\n", hand_number,
               game.players[game.dealer_position].name);

    for (int seat = 0; seat < game.player_count; seat++) {
        send_hole_cards(seat);
    }

    progress();
}

static void begin_game(void) {
    lobby_reset();
    seat_waiting_players();

    broadcastf("MSG The game begins: %d players, %d chips each, blinds %d/%d.\n",
               game.player_count, STARTING_CHIPS, SMALL_BLIND, BIG_BLIND);
    printf("Game started with %d players.\n", game.player_count);

    start_hand_now();
}

static void begin_next_hand(void) {
    prepare_next_hand(&game, owner);
    seat_waiting_players();

    if (game.player_count < 2) {
        end_game();
        return;
    }

    start_hand_now();
}

// Announce the result of a hand and start the pause before the next one.
static void finish_hand(bool showdown) {
    char description[MAX_PLAYERS][64];

    for (int i = 0; i < MAX_PLAYERS; i++) {
        description[i][0] = '\0';
    }

    if (showdown) {
        int bets_before[MAX_PLAYERS];

        for (int i = 0; i < game.player_count; i++) {
            bets_before[i] = game.players[i].total_bet;
        }

        // resolve_showdown repeats this, harmlessly; doing it here lets us
        // announce the refund and keep it out of the "winnings".
        return_uncalled_bets(&game);

        for (int i = 0; i < game.player_count; i++) {
            int refund = bets_before[i] - game.players[i].total_bet;

            if (refund > 0) {
                broadcastf("MSG Uncalled bet of %d returned to %s.\n",
                           refund, game.players[i].name);
            }
        }

        for (int i = 0; i < game.player_count; i++) {
            Player *p = &game.players[i];

            if (!p->active || p->folded) {
                continue;
            }

            HandResult hand = evaluate_hand(p, game.community_cards);
            char first[3];
            char second[3];

            describe_hand(hand, description[i], sizeof(description[i]));
            card_to_string(p->hole_cards[0], first);
            card_to_string(p->hole_cards[1], second);

            broadcastf("REVEAL %s %s %s %s\n",
                       p->name, first, second, description[i]);
        }

        snapshot_chips();

        if (!resolve_showdown(&game)) {
            broadcast("ERROR Internal error while resolving the showdown.\n");
        }
    }

    for (int i = 0; i < game.player_count; i++) {
        int won = game.players[i].chips - chips_before[i];

        if (won > 0) {
            if (description[i][0] != '\0') {
                broadcastf("WIN %s %d %s\n",
                           game.players[i].name, won, description[i]);
            } else {
                broadcastf("WIN %s %d\n", game.players[i].name, won);
            }

            printf("Hand %d: %s wins %d.\n",
                   hand_number, game.players[i].name, won);
        }
    }

    // Anyone out of chips is eliminated for the rest of this game.
    for (int i = 0; i < game.player_count; i++) {
        if (owner[i] >= 0 && game.players[i].chips <= 0) {
            broadcastf("OUT %s\n", game.players[i].name);

            clients[owner[i]].seated = false;
            clients[owner[i]].eliminated = true;
            owner[i] = -1;
        }
    }

    // No table is printed here: the result lines above are the end of the hand,
    // and the next hand's first table shows the new stacks.
    phase = PHASE_BETWEEN_HANDS;
    set_timer(hand_delay);
}

// Tell the player whose turn it is what they may do, and start their timer.
static void prompt_current(void) {
    int seat = game.current_player;
    int slot = owner[seat];
    Player *p = &game.players[seat];

    if (slot < 0) {
        // Should not happen (disconnects fold immediately); stay safe.
        snapshot_chips();
        force_fold(&game, seat);
        progress();
        return;
    }

    broadcast_table(true);

    int to_call = game.current_bet - p->current_bet;
    int max_to = p->current_bet + p->chips;
    int min_to = 0;

    if (to_call > p->chips) {
        to_call = p->chips;
    }

    // Raising is allowed unless betting was not reopened to this player.
    if (!p->acted_this_round && max_to > game.current_bet) {
        min_to = game.current_bet + game.min_raise;

        if (min_to > max_to) {
            min_to = max_to;    // short all-in
        }
    }

    sendf(clients[slot].socket_fd, "YOURTURN %d %d %d %d\n",
          to_call, min_to, max_to, turn_timeout);

    set_timer(turn_timeout);
}

// Run the hand forward until somebody must act or the hand is over.
static void progress(void) {
    for (;;) {
        switch (step_hand(&game)) {
            case STEP_NEW_STREET:
                // If somebody is about to be prompted, that prompt carries the
                // table. Otherwise (everyone all-in) show the new street here.
                if (betting_over(&game)) {
                    broadcast_table(false);
                }
                break;

            case STEP_ACTION_NEEDED:
                prompt_current();
                return;

            case STEP_SHOWDOWN:
                finish_hand(true);
                return;

            case STEP_HAND_COMPLETE:
                finish_hand(false);
                return;

            default:
                broadcast("ERROR Internal error; ending the game.\n");
                end_game();
                return;
        }
    }
}

/* ---- Player actions --------------------------------------------------- */

// Why player_action() refused something (mirrors its checks, in order).
static void explain_refusal(int seat, ActionType type, int amount,
                            char *out, size_t size) {
    const Player *p = &game.players[seat];
    int to_call = game.current_bet - p->current_bet;

    switch (type) {
        case ACTION_CHECK:
            snprintf(out, size, "You cannot check; call %d, raise or fold.",
                     to_call);
            break;

        case ACTION_CALL:
            snprintf(out, size, "There is nothing to call; check or bet.");
            break;

        case ACTION_RAISE:
            if (amount <= game.current_bet) {
                snprintf(out, size,
                         "Your raise must be more than the current bet (%d).",
                         game.current_bet);
            } else if (p->acted_this_round) {
                snprintf(out, size,
                         "Betting has not been reopened to you; call or fold.");
            } else if (amount - p->current_bet > p->chips) {
                snprintf(out, size,
                         "You only have %d chips (the most you can bet is %d).",
                         p->chips, p->current_bet + p->chips);
            } else {
                snprintf(out, size, "The minimum raise is to %d.",
                         game.current_bet + game.min_raise);
            }
            break;

        default:
            snprintf(out, size, "That action is not allowed right now.");
            break;
    }
}

static void do_action(int seat, ActionType type, int amount) {
    Player *p = &game.players[seat];
    int slot = owner[seat];
    int previous_bet = game.current_bet;
    int chips_start = p->chips;

    snapshot_chips();

    if (!player_action(&game, seat, type, amount)) {
        char reason[160];

        explain_refusal(seat, type, amount, reason, sizeof(reason));

        if (slot >= 0) {
            sendf(clients[slot].socket_fd, "ERROR %s\n", reason);
        }

        return;
    }

    deadline = 0;

    const char *all_in = (p->chips == 0 && type != ACTION_FOLD &&
                          type != ACTION_CHECK) ? " ALLIN" : "";

    switch (type) {
        case ACTION_FOLD:
            broadcastf("ACTION %s FOLD\n", p->name);
            break;
        case ACTION_CHECK:
            broadcastf("ACTION %s CHECK\n", p->name);
            break;
        case ACTION_CALL:
            broadcastf("ACTION %s CALL %d%s\n",
                       p->name, chips_start - p->chips, all_in);
            break;
        case ACTION_RAISE:
            broadcastf("ACTION %s %s %d%s\n", p->name,
                       previous_bet == 0 ? "BET" : "RAISE", amount, all_in);
            break;
    }

    progress();
}

// The turn timer expired: check if free, otherwise fold.
static void auto_act(void) {
    int seat = game.current_player;
    Player *p = &game.players[seat];

    broadcastf("MSG %s ran out of time.\n", p->name);

    if (game.current_bet - p->current_bet == 0) {
        do_action(seat, ACTION_CHECK, 0);
    } else {
        do_action(seat, ACTION_FOLD, 0);
    }
}

static void on_timer(void) {
    deadline = 0;

    if (phase == PHASE_IN_HAND && !game.hand_complete &&
        game.current_player >= 0) {
        auto_act();
    } else if (phase == PHASE_BETWEEN_HANDS) {
        begin_next_hand();
    }
}

/* ---- Clients ---------------------------------------------------------- */

// Remove a disconnected client
static void remove_client(int index) {
    char label[32];
    client_label(index, label, sizeof(label));

    printf("%s (player %d) disconnected.\n", label, clients[index].player_id);

    int seat = seat_of_client(index);

    close(clients[index].socket_fd);

    clients[index].socket_fd = -1;
    clients[index].player_id = -1;
    clients[index].named = false;
    clients[index].seated = false;
    clients[index].eliminated = false;
    clients[index].mode = MODE_UNKNOWN;
    clients[index].name[0] = '\0';
    linebuf_init(&clients[index].inbuf);

    broadcastf("MSG %s left the table.\n", label);

    if (seat >= 0) {
        owner[seat] = -1;

        if (phase == PHASE_IN_HAND) {
            snapshot_chips();

            if (force_fold(&game, seat)) {
                progress();
            }
        }
    }
}

static void handle_name(int slot, const char *name) {
    Client *c = &clients[slot];

    if (c->named) {
        sendf(c->socket_fd, "ERROR You have already joined as %s.\n", c->name);
        return;
    }

    if (!valid_player_name(name)) {
        sendf(c->socket_fd,
              "ERROR Names are 1-%d characters: letters, digits, _ or -.\n",
              MAX_NAME_LEN);
        return;
    }

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd != -1 && clients[i].named &&
            str_ieq(clients[i].name, name)) {
            sendf(c->socket_fd, "ERROR The name %s is already taken.\n", name);
            return;
        }
    }

    snprintf(c->name, sizeof(c->name), "%s", name);
    c->named = true;

    sendf(c->socket_fd, "NAMEOK %s\n", c->name);
    broadcastf("MSG %s joined the table.\n", c->name);
    printf("Player %d is now known as %s.\n", c->player_id, c->name);

    if (phase == PHASE_LOBBY) {
        if (host_slot() == slot) {
            sendf(c->socket_fd,
                  "MSG You are the host. Type /start when everyone has joined.\n");
        } else {
            sendf(c->socket_fd,
                  "MSG Waiting for the host (%s) to start the game.\n",
                  clients[host_slot()].name);
        }
    } else {
        char buffer[OUT_BUFFER];

        sendf(c->socket_fd,
              "MSG A game is in progress; you will be dealt in next hand.\n");

        build_table(buffer, sizeof(buffer), true);
        deliver(c->socket_fd, buffer);
    }
}

static void handle_command(int slot, const char *line) {
    Client *c = &clients[slot];
    Command cmd;

    if (!parse_command(line, &cmd)) {
        sendf(c->socket_fd, "ERROR Unrecognized command.\n");
        return;
    }

    if (cmd.type == CMD_QUIT) {
        remove_client(slot);
        return;
    }

    if (cmd.type == CMD_NAME) {
        handle_name(slot, cmd.text);
        return;
    }

    if (cmd.type == CMD_CHAT) {
        char label[32];
        char text[MAX_CHAT_LEN + 1];

        client_label(slot, label, sizeof(label));
        strncpy(text, cmd.text, sizeof(text) - 1);   // long chat is cut off
        text[sizeof(text) - 1] = '\0';
        sanitize_text(text);

        printf("%s: %s\n", label, text);
        broadcastf("CHAT %s %s\n", label, text);
        return;
    }

    if (!c->named) {
        sendf(c->socket_fd, "ERROR Join the table first with NAME <name>.\n");
        return;
    }

    switch (cmd.type) {
        case CMD_START:
            if (phase != PHASE_LOBBY) {
                sendf(c->socket_fd, "ERROR A game is already in progress.\n");
            } else if (host_slot() != slot) {
                sendf(c->socket_fd,
                      "ERROR Only the host (%s) can start the game.\n",
                      clients[host_slot()].name);
            } else if (count_named() < 2) {
                sendf(c->socket_fd,
                      "ERROR At least 2 players are needed to start.\n");
            } else {
                begin_game();
            }
            return;

        case CMD_TABLE: {
            if (phase == PHASE_LOBBY) {
                sendf(c->socket_fd, "MSG No game is in progress yet.\n");
                return;
            }

            char buffer[OUT_BUFFER];
            build_table(buffer, sizeof(buffer), true);
            deliver(c->socket_fd, buffer);

            int seat = seat_of_client(slot);

            if (seat >= 0 && phase == PHASE_IN_HAND) {
                send_hole_cards(seat);
            }
            return;
        }

        default:
            break;
    }

    // Everything left is a betting action.
    if (phase != PHASE_IN_HAND) {
        sendf(c->socket_fd, "ERROR There is no hand in progress.\n");
        return;
    }

    int seat = seat_of_client(slot);

    if (seat < 0) {
        sendf(c->socket_fd, "ERROR You are not in this hand.\n");
        return;
    }

    if (seat != game.current_player) {
        sendf(c->socket_fd, "ERROR It is not your turn.\n");
        return;
    }

    Player *p = &game.players[seat];

    switch (cmd.type) {
        case CMD_FOLD:
            do_action(seat, ACTION_FOLD, 0);
            break;

        case CMD_CHECK:
            do_action(seat, ACTION_CHECK, 0);
            break;

        case CMD_CALL:
            do_action(seat, ACTION_CALL, 0);
            break;

        case CMD_RAISE:
            do_action(seat, ACTION_RAISE, cmd.amount);
            break;

        case CMD_ALLIN: {
            int total = p->current_bet + p->chips;

            if (total > game.current_bet) {
                do_action(seat, ACTION_RAISE, total);
            } else {
                do_action(seat, ACTION_CALL, 0);
            }
            break;
        }

        default:
            break;
    }
}

/* ---- Plain-terminal players (nc / telnet) ------------------------------ */

static void send_plain_help(int slot) {
    sendf(clients[slot].socket_fd,
          "MSG Commands: fold | check | call | raise <total> | allin | /table | /quit\n"
          "MSG The host types /start to begin. Anything else you type is chat.\n");
}

// Same words the real clients accept, but typed by a person: map them onto
// protocol commands and reuse handle_command() for everything else.
static void handle_plain_line(int slot, char *line) {
    Client *c = &clients[slot];
    char text[MAX_LINE];
    char protocol[MAX_LINE + 8];

    snprintf(text, sizeof(text), "%s", skip_spaces(line));

    size_t length = strlen(text);
    while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == '\t')) {
        text[--length] = '\0';
    }

    if (length == 0) {
        return;
    }

    if (!c->named) {
        // Until they have a name, whatever they type is their name.
        if (strchr(text, ' ') != NULL) {
            sendf(c->socket_fd, "ERROR Type just your name, with no spaces.\n");
            return;
        }

        handle_name(slot, text);

        if (c->named) {
            send_plain_help(slot);
        }

        return;
    }

    bool slash = text[0] == '/';

    // Split into words on a copy: `text` must stay whole for chat.
    char words[MAX_LINE];
    char word[32];

    snprintf(words, sizeof(words), "%s", slash ? text + 1 : text);

    char *rest = words;
    char *first = next_token(&rest);

    if (first == NULL) {
        return;
    }

    snprintf(word, sizeof(word), "%s", first);
    rest = skip_spaces(rest);

    if (str_ieq(word, "help") && slash) {
        send_plain_help(slot);
        return;
    }

    bool plain_verb = str_ieq(word, "fold") || str_ieq(word, "check") ||
                      str_ieq(word, "call") || str_ieq(word, "allin");
    bool slash_verb = slash && (str_ieq(word, "start") || str_ieq(word, "table"));

    if (str_ieq(word, "quit") && (slash || *rest == '\0')) {
        handle_command(slot, "QUIT");
        return;
    }

    if ((plain_verb || slash_verb) && *rest == '\0') {
        snprintf(protocol, sizeof(protocol), "%s", word);
        handle_command(slot, protocol);
        return;
    }

    if (str_ieq(word, "raise") || str_ieq(word, "bet")) {
        Command cmd;

        snprintf(protocol, sizeof(protocol), "RAISE %s", rest);

        if (parse_command(protocol, &cmd)) {
            handle_command(slot, protocol);
        } else {
            sendf(c->socket_fd,
                  "ERROR Usage: raise <total amount>   (for example: raise 60)\n");
        }

        return;
    }

    if (slash) {
        sendf(c->socket_fd, "ERROR Unknown command. Type /help for the list.\n");
        return;
    }

    snprintf(protocol, sizeof(protocol), "CHAT %s", text);
    handle_command(slot, protocol);
}

// First line decides how this connection talks to us.
static void handle_line(int slot, char *line) {
    Client *c = &clients[slot];

    if (c->mode == MODE_UNKNOWN) {
        Command cmd;

        if (parse_command(line, &cmd) && cmd.type == CMD_NAME) {
            c->mode = MODE_PROTOCOL;
            sendf(c->socket_fd, "WELCOME %d\n", c->player_id);
        } else {
            c->mode = MODE_PLAIN;
            renderer_init(&c->renderer, false, false);
        }
    }

    if (c->mode == MODE_PLAIN) {
        handle_plain_line(slot, line);
    } else {
        handle_command(slot, line);
    }
}

/* ---- Startup ---------------------------------------------------------- */

static void seed_random(void) {
    unsigned seed = (unsigned)time(NULL) ^ ((unsigned)getpid() << 16);
    FILE *f = fopen("/dev/urandom", "rb");

    if (f != NULL) {
        unsigned extra;

        if (fread(&extra, sizeof(extra), 1, f) == 1) {
            seed ^= extra;
        }

        fclose(f);
    }

    srand(seed);
}

int main(int argc, char *argv[]) {

    signal(SIGPIPE, SIG_IGN);   // a dropped connection must not kill the program

    int server_fd;
    int next_player_id = 1;
    int port = DEFAULT_PORT;

    struct sockaddr_in server_addr;

    // Optional: ./build/server [port] [turn_timeout_seconds] [hand_delay_seconds]
    if (argc >= 2) port = atoi(argv[1]);
    if (argc >= 3) turn_timeout = atoi(argv[2]);
    if (argc >= 4) hand_delay = atoi(argv[3]);

    if (port <= 0 || port > 65535 || turn_timeout < 0 || hand_delay < 0) {
        fprintf(stderr,
                "Usage: %s [port] [turn_timeout_seconds] [hand_delay_seconds]\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    seed_random();

    // Initialize client list
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].socket_fd = -1;
        clients[i].player_id = -1;
        clients[i].named = false;
        clients[i].seated = false;
        clients[i].eliminated = false;
        clients[i].mode = MODE_UNKNOWN;
        clients[i].name[0] = '\0';
        linebuf_init(&clients[i].inbuf);
    }

    lobby_reset();

    // STEP 1: Create TCP socket
    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
               &opt, sizeof(opt));

    // STEP 2: Configure server address
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons((unsigned short)port);

    // STEP 3: Bind socket
    if (bind(server_fd, (struct sockaddr *)&server_addr,
             sizeof(server_addr)) < 0) {
        perror("bind");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    // STEP 4: Listen
    if (listen(server_fd, MAX_CLIENTS) < 0) {
        perror("listen");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    printf("Poker server listening on port %d... (build %s %s)\n", port, __DATE__, __TIME__);

    // STEP 5: Monitor all sockets
    while (1) {

        fd_set read_fds;
        FD_ZERO(&read_fds);

        FD_SET(server_fd, &read_fds);
        int max_fd = server_fd;

        // Add connected clients to socket set
        for (int i = 0; i < MAX_CLIENTS; i++) {

            int fd = clients[i].socket_fd;

            if (fd != -1) {
                FD_SET(fd, &read_fds);

                if (fd > max_fd)
                    max_fd = fd;
            }
        }

        // Wait for activity, but wake up for the turn / next-hand timer
        struct timeval timeout;
        struct timeval *timeout_ptr = NULL;

        if (deadline != 0) {
            time_t remaining = deadline - time(NULL);

            timeout.tv_sec = remaining > 0 ? remaining : 0;
            timeout.tv_usec = 0;
            timeout_ptr = &timeout;
        }

        int activity = select(max_fd + 1, &read_fds,
                              NULL, NULL, timeout_ptr);

        if (activity < 0) {
            if (errno != EINTR)
                perror("select");
            continue;
        }

        if (deadline != 0 && time(NULL) >= deadline) {
            on_timer();
        }

        // STEP 6: Check for new connections
        if (activity > 0 && FD_ISSET(server_fd, &read_fds)) {

            int new_fd = accept(server_fd, NULL, NULL);

            if (new_fd >= 0) {

                int slot = -1;

                for (int i = 0; i < MAX_CLIENTS; i++) {
                    if (clients[i].socket_fd == -1) {
                        slot = i;
                        break;
                    }
                }

                if (slot == -1 || new_fd >= FD_SETSIZE) {
                    send_message(new_fd,
                                 "ERROR Server is full.\n");
                    close(new_fd);
                }
                else {
                    clients[slot].socket_fd = new_fd;
                    clients[slot].player_id = next_player_id++;
                    clients[slot].named = false;
                    clients[slot].seated = false;
                    clients[slot].eliminated = false;
                    clients[slot].name[0] = '\0';
                    linebuf_init(&clients[slot].inbuf);

                    clients[slot].mode = MODE_UNKNOWN;

                    // WELCOME is sent once we know this is one of our own
                    // clients. People using nc/telnet see this banner.
                    send_message(new_fd,
                                 "# Welcome to the poker server!\r\n"
                                 "# Type your name and press Enter to join.\r\n");

                    printf("Player %d connected!\n",
                           clients[slot].player_id);
                }
            }
        }

        // STEP 7: Check messages from existing clients
        for (int i = 0; i < MAX_CLIENTS; i++) {

            int fd = clients[i].socket_fd;

            // (fd may be -1 if a command in this pass removed the client)
            if (fd == -1 || activity <= 0 || !FD_ISSET(fd, &read_fds))
                continue;

            char incoming[512];

            int bytes = recv(fd, incoming,
                             sizeof(incoming), 0);

            // Client disconnected or error
            if (bytes <= 0) {
                remove_client(i);
                continue;
            }

            // Telnet clients send option negotiation (0xFF + 2 bytes): drop it.
            int kept = 0;

            for (int b = 0; b < bytes; b++) {
                unsigned char byte = (unsigned char)incoming[b];

                if (byte == 0xFF) {
                    b += (b + 1 < bytes && (unsigned char)incoming[b + 1] >= 0xFB)
                             ? 2 : 1;
                    continue;
                }

                incoming[kept++] = (char)byte;
            }

            bytes = kept;

            if (!linebuf_append(&clients[i].inbuf, incoming, bytes)) {
                // Message too long
                remove_client(i);
                continue;
            }

            // Process every complete line we now have
            char line[MAX_LINE];
            int result;

            while (clients[i].socket_fd != -1 &&
                   (result = linebuf_pop(&clients[i].inbuf,
                                         line, sizeof(line))) != 0) {

                if (result < 0) {
                    // Message too long
                    remove_client(i);
                    break;
                }

                handle_line(i, line);
            }
        }
    }

    close(server_fd);
    return 0;
}
