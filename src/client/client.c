
// client.c
//
// Terminal client for the poker server. It shows the table, tells you when
// it is your turn, and turns what you type into protocol commands:
//
//   fold | check | call | raise <total> | bet <total> | allin
//   /start   (host) start the game          /table   redraw the table
//   /help    show commands                  /quit    leave
//   anything else is sent as chat
//
// Usage: poker_client [server_ip] [name] [port]

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#include "poker.h"
#include "protocol.h"

typedef struct {
    char name[MAX_NAME_LEN + 1];
    int chips;
    int bet;
    char status[8];
} SeatView;

typedef struct {
    char stage[16];
    int pot;
    int current_bet;
    int dealer;
    int small_blind;
    int big_blind;
    int turn;
    int count;
    SeatView seats[MAX_PLAYERS];
    int seats_read;
    char board[MAX_COMMUNITY_CARDS][3];
    int board_count;
    bool receiving;         // between TABLE and ENDTABLE
} TableView;

typedef struct {
    char my_name[MAX_NAME_LEN + 1];
    char hole[HOLE_CARDS][3];
    bool have_hole;
    TableView table;
    bool use_color;
    bool force_render;      // /table was typed: draw even if it is not our turn
    char last_stage[16];    // stage of the last table we drew ("" = new hand)
} ClientState;

/* ---- Display ---------------------------------------------------------- */

// Print a card such as "AH" as A♥ (red for hearts and diamonds on a terminal)
static void print_card(const ClientState *state, const char *code) {
    static const char *symbols[] = { "\xE2\x99\xA5", "\xE2\x99\xA6",
                                     "\xE2\x99\xA3", "\xE2\x99\xA0" };
    Card card;

    if (!card_from_string(code, &card)) {
        printf("%s", code);
        return;
    }

    bool red = card.suit == HEARTS || card.suit == DIAMONDS;

    if (state->use_color && red) printf("\033[31m");

    if (code[0] == 'T') printf("10%s", symbols[card.suit]);
    else                printf("%c%s", code[0], symbols[card.suit]);

    if (state->use_color && red) printf("\033[0m");
}

static void print_cards_line(const ClientState *state,
                             char cards[][3], int count) {
    for (int i = 0; i < count; i++) {
        if (i > 0) printf(" ");
        print_card(state, cards[i]);
    }
}

static const char *pretty_stage(const char *stage) {
    if (strcmp(stage, "PREFLOP") == 0) return "Pre-flop";
    if (strcmp(stage, "FLOP") == 0) return "Flop";
    if (strcmp(stage, "TURN") == 0) return "Turn";
    if (strcmp(stage, "RIVER") == 0) return "River";
    if (strcmp(stage, "SHOWDOWN") == 0) return "Showdown";
    return stage;
}

static void render_table(const ClientState *state) {
    const TableView *t = &state->table;

    printf("\n========== %s | Pot: %d | Bet to match: %d ==========\n",
           pretty_stage(t->stage), t->pot, t->current_bet);

    printf("Board: ");
    if (t->board_count == 0) {
        printf("(no cards yet)");
    } else {
        print_cards_line(state, (char (*)[3])t->board, t->board_count);
    }
    printf("\n\n");

    for (int i = 0; i < t->seats_read; i++) {
        const SeatView *seat = &t->seats[i];
        char roles[16] = "";

        if (i == t->dealer) strcat(roles, "D");
        if (i == t->small_blind) strcat(roles, roles[0] ? "/SB" : "SB");
        if (i == t->big_blind) strcat(roles, roles[0] ? "/BB" : "BB");

        bool me = strcmp(seat->name, state->my_name) == 0;

        printf(" %c %-6s %-15s %6d chips", i == t->turn ? '>' : ' ',
               roles, seat->name, seat->chips);

        if (seat->bet > 0) printf("   bet %d", seat->bet);
        if (strcmp(seat->status, "FOLDED") == 0) printf("   (folded)");
        if (strcmp(seat->status, "ALLIN") == 0) printf("   (ALL-IN)");
        if (me) printf("   <- you");

        printf("\n");
    }

    if (state->have_hole) {
        printf("\nYour cards: ");
        print_cards_line(state, (char (*)[3])state->hole, HOLE_CARDS);
        printf("\n");
    }

    fflush(stdout);
}

static void print_help(void) {
    printf("\nCommands:\n");
    printf("  fold | check | call | raise <total> | bet <total> | allin\n");
    printf("      (raise/bet amounts are the TOTAL you want to have bet this round)\n");
    printf("  /start   host only: start the game\n");
    printf("  /table   redraw the table\n");
    printf("  /help    show this help\n");
    printf("  /quit    disconnect\n");
    printf("  anything else is sent as chat to the table\n\n");
}

/* ---- Messages from the server ----------------------------------------- */

static void print_action(char *cursor) {
    char *name = next_token(&cursor);
    char *verb = next_token(&cursor);
    char *amount = next_token(&cursor);
    char *flag = next_token(&cursor);

    if (name == NULL || verb == NULL) return;

    // "CALL ALLIN" style: the amount token may actually be the flag
    if (amount != NULL && strcmp(amount, "ALLIN") == 0) {
        flag = amount;
        amount = NULL;
    }

    const char *suffix = (flag != NULL && strcmp(flag, "ALLIN") == 0)
                             ? " (all-in!)" : "";

    if (strcmp(verb, "FOLD") == 0) printf("%s folds.\n", name);
    else if (strcmp(verb, "CHECK") == 0) printf("%s checks.\n", name);
    else if (strcmp(verb, "CALL") == 0)
        printf("%s calls %s%s.\n", name, amount ? amount : "", suffix);
    else if (strcmp(verb, "BET") == 0)
        printf("%s bets %s%s.\n", name, amount ? amount : "", suffix);
    else if (strcmp(verb, "RAISE") == 0)
        printf("%s raises to %s%s.\n", name, amount ? amount : "", suffix);
}

static void handle_server_line(ClientState *state, char *line) {
    char *cursor = line;
    char *tag = next_token(&cursor);

    if (tag == NULL) return;

    TableView *t = &state->table;

    if (strcmp(tag, "WELCOME") == 0) {
        char *id = next_token(&cursor);
        printf("Connected as player #%s.\n", id ? id : "?");
    }
    else if (strcmp(tag, "NAMEOK") == 0) {
        char *name = next_token(&cursor);
        if (name) snprintf(state->my_name, sizeof(state->my_name), "%s", name);
    }
    else if (strcmp(tag, "MSG") == 0) {
        printf("%s\n", skip_spaces(cursor));
    }
    else if (strcmp(tag, "ERROR") == 0) {
        printf("! %s\n", skip_spaces(cursor));
    }
    else if (strcmp(tag, "CHAT") == 0) {
        char *name = next_token(&cursor);
        printf("[chat] %s: %s\n", name ? name : "?", skip_spaces(cursor));
    }
    else if (strcmp(tag, "HAND") == 0) {
        char *number = next_token(&cursor);
        char *dealer = next_token(&cursor);
        state->have_hole = false;
        state->last_stage[0] = '\0';
        printf("\n######## Hand #%s (dealer: %s) ########\n",
               number ? number : "?", dealer ? dealer : "?");
    }
    else if (strcmp(tag, "HOLE") == 0) {
        char *first = next_token(&cursor);
        char *second = next_token(&cursor);

        if (first && second) {
            snprintf(state->hole[0], sizeof(state->hole[0]), "%s", first);
            snprintf(state->hole[1], sizeof(state->hole[1]), "%s", second);
            state->have_hole = true;
        }
    }
    else if (strcmp(tag, "TABLE") == 0) {
        char *stage = next_token(&cursor);
        char *pot = next_token(&cursor);
        char *bet = next_token(&cursor);
        char *dealer = next_token(&cursor);
        char *sb = next_token(&cursor);
        char *bb = next_token(&cursor);
        char *turn = next_token(&cursor);
        char *count = next_token(&cursor);

        if (!count) return;

        memset(t, 0, sizeof(*t));
        snprintf(t->stage, sizeof(t->stage), "%s", stage);
        t->pot = atoi(pot);
        t->current_bet = atoi(bet);
        t->dealer = atoi(dealer);
        t->small_blind = atoi(sb);
        t->big_blind = atoi(bb);
        t->turn = atoi(turn);
        t->count = atoi(count);
        t->receiving = true;
    }
    else if (strcmp(tag, "SEAT") == 0 && t->receiving) {
        char *index = next_token(&cursor);
        char *name = next_token(&cursor);
        char *chips = next_token(&cursor);
        char *bet = next_token(&cursor);
        char *status = next_token(&cursor);

        if (!status) return;

        int i = atoi(index);

        if (i >= 0 && i < MAX_PLAYERS) {
            SeatView *seat = &t->seats[i];
            snprintf(seat->name, sizeof(seat->name), "%s", name);
            seat->chips = atoi(chips);
            seat->bet = atoi(bet);
            snprintf(seat->status, sizeof(seat->status), "%s", status);

            if (i + 1 > t->seats_read) t->seats_read = i + 1;
        }
    }
    else if (strcmp(tag, "BOARD") == 0 && t->receiving) {
        char *card;

        t->board_count = 0;

        while ((card = next_token(&cursor)) != NULL &&
               t->board_count < MAX_COMMUNITY_CARDS) {
            if (strcmp(card, "-") == 0) continue;
            snprintf(t->board[t->board_count++], 3, "%s", card);
        }
    }
    else if (strcmp(tag, "ENDTABLE") == 0) {
        t->receiving = false;

        // Everyone sees the table as soon as a new street starts (so the new
        // community cards appear for all players at once), and whoever's turn
        // it is sees it again before acting. For other players' later turns a
        // short note is enough.
        int my_seat = -1;

        for (int i = 0; i < t->seats_read; i++) {
            if (strcmp(t->seats[i].name, state->my_name) == 0) my_seat = i;
        }

        bool new_street = strcmp(t->stage, state->last_stage) != 0;

        if (new_street || t->turn < 0 || t->turn == my_seat ||
            state->force_render) {
            render_table(state);
            snprintf(state->last_stage, sizeof(state->last_stage),
                     "%s", t->stage);
        } else if (t->turn < t->seats_read) {
            printf("Waiting for %s...\n", t->seats[t->turn].name);
        }

        state->force_render = false;
    }
    else if (strcmp(tag, "YOURTURN") == 0) {
        char *call_text = next_token(&cursor);
        char *min_text = next_token(&cursor);
        char *max_text = next_token(&cursor);
        char *seconds_text = next_token(&cursor);

        if (!seconds_text) return;

        int to_call = atoi(call_text);
        int min_to = atoi(min_text);
        int max_to = atoi(max_text);
        int seconds = atoi(seconds_text);

        printf("\n>>> YOUR TURN");
        if (seconds > 0) printf(" (%d seconds)", seconds);
        printf("\n    Options: ");

        if (to_call > 0) printf("fold | call %d", to_call);
        else             printf("check");

        if (min_to > 0) {
            const char *verb = t->current_bet == 0 ? "bet" : "raise";

            if (min_to < max_to) {
                printf(" | %s <total> (min %d, max %d)", verb, min_to, max_to);
            }

            printf(" | allin (%d)", max_to);
        }

        printf("\n");
    }
    else if (strcmp(tag, "ACTION") == 0) {
        print_action(cursor);
    }
    else if (strcmp(tag, "REVEAL") == 0) {
        char *name = next_token(&cursor);
        char *first = next_token(&cursor);
        char *second = next_token(&cursor);

        if (name && first && second) {
            printf("%s shows ", name);
            print_card(state, first);
            printf(" ");
            print_card(state, second);
            printf(" - %s\n", skip_spaces(cursor));
        }
    }
    else if (strcmp(tag, "WIN") == 0) {
        char *name = next_token(&cursor);
        char *amount = next_token(&cursor);
        char *how = skip_spaces(cursor);

        state->have_hole = false;

        if (name && amount) {
            if (*how) printf("*** %s wins %s with %s ***\n", name, amount, how);
            else printf("*** %s wins %s (everyone else folded) ***\n",
                        name, amount);
        }
    }
    else if (strcmp(tag, "OUT") == 0) {
        char *name = next_token(&cursor);
        printf("%s is out of chips and has been eliminated.\n",
               name ? name : "?");
    }
    else if (strcmp(tag, "GAMEOVER") == 0) {
        char *name = next_token(&cursor);
        printf("\n######## GAME OVER - %s wins! ########\n",
               name ? name : "?");
        state->have_hole = false;
    }
    else {
        // Unknown message: show it rather than hiding it.
        printf("%s %s\n", tag, cursor);
    }

    fflush(stdout);
}

/* ---- Keyboard input --------------------------------------------------- */

// Turn one line typed by the user into a protocol message.
// Returns false when the user asked to quit.
static bool handle_user_line(int sock, ClientState *state, char *line) {
    size_t length = strlen(line);

    while (length > 0 && (line[length - 1] == '\n' ||
                          line[length - 1] == '\r' ||
                          line[length - 1] == ' ')) {
        line[--length] = '\0';
    }

    char *text = skip_spaces(line);

    if (*text == '\0') {
        return true;
    }

    Command cmd;
    char message[MAX_LINE + 16];

    if (*text == '/') {
        // Slash commands reuse the protocol verbs: /start, /table, /fold ...
        if (str_ieq(text, "/help") || str_ieq(text, "/?")) {
            print_help();
            return true;
        }

        if (!parse_command(text + 1, &cmd) ||
            cmd.type == CMD_CHAT || cmd.type == CMD_NAME) {
            printf("Unknown command. Type /help for the list.\n");
            return true;
        }

        if (cmd.type == CMD_QUIT) {
            return false;
        }

        if (cmd.type == CMD_TABLE) {
            state->force_render = true;
        }

        snprintf(message, sizeof(message), "%s\n", text + 1);
        send_all(sock, message, (int)strlen(message));
        return true;
    }

    // Plain betting words are actions; everything else is chat.
    if (parse_command(text, &cmd) &&
        (cmd.type == CMD_FOLD || cmd.type == CMD_CHECK ||
         cmd.type == CMD_CALL || cmd.type == CMD_RAISE ||
         cmd.type == CMD_ALLIN)) {
        snprintf(message, sizeof(message), "%s\n", text);
    } else if (str_ieq(text, "raise") || str_ieq(text, "bet")) {
        printf("Usage: raise <total amount>   (for example: raise 60)\n");
        return true;
    } else {
        snprintf(message, sizeof(message), "CHAT %s\n", text);
    }

    return send_all(sock, message, (int)strlen(message)) == 0;
}

int main(int argc, char *argv[]) {

    int sock;
    struct sockaddr_in server_addr;

    const char *server_ip =
        (argc >= 2) ? argv[1] : "127.0.0.1";

    int port = (argc >= 4) ? atoi(argv[3]) : DEFAULT_PORT;

    char name[64];

    if (argc >= 3) {
        snprintf(name, sizeof(name), "%s", argv[2]);
    } else {
        printf("Enter your name: ");
        fflush(stdout);

        if (fgets(name, sizeof(name), stdin) == NULL) {
            return EXIT_FAILURE;
        }

        name[strcspn(name, "\r\n")] = '\0';
    }

    if (!valid_player_name(name) || port <= 0 || port > 65535) {
        fprintf(stderr,
                "Usage: %s [server_ip] [name] [port]\n"
                "Names are 1-%d characters: letters, digits, _ or -.\n",
                argv[0], MAX_NAME_LEN);
        return EXIT_FAILURE;
    }

    // STEP 1: Create TCP socket
    sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    // STEP 2: Configure server address
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons((unsigned short)port);

    if (inet_pton(AF_INET, server_ip,
                  &server_addr.sin_addr) <= 0) {
        perror("inet_pton");
        close(sock);
        exit(EXIT_FAILURE);
    }

    // STEP 3: Connect to server
    if (connect(sock, (struct sockaddr *)&server_addr,
                sizeof(server_addr)) < 0) {
        perror("connect");
        close(sock);
        exit(EXIT_FAILURE);
    }

    printf("Connected to poker server!\n");
    printf("Type /help for commands, /quit to disconnect.\n\n");

    ClientState state;
    memset(&state, 0, sizeof(state));
    state.use_color = isatty(STDOUT_FILENO);

    LineBuffer from_server;
    LineBuffer from_keyboard;
    linebuf_init(&from_server);
    linebuf_init(&from_keyboard);

    // Take a seat right away
    char join[96];
    snprintf(join, sizeof(join), "NAME %s\n", name);
    send_all(sock, join, (int)strlen(join));

    bool running = true;

    // STEP 4: Monitor keyboard and server socket
    while (running) {

        fd_set read_fds;

        FD_ZERO(&read_fds);

        FD_SET(sock, &read_fds);
        FD_SET(STDIN_FILENO, &read_fds);

        int max_fd = (sock > STDIN_FILENO)
                     ? sock : STDIN_FILENO;

        int activity = select(max_fd + 1, &read_fds,
                              NULL, NULL, NULL);

        if (activity < 0) {
            perror("select");
            break;
        }

        char chunk[512];
        char line[MAX_LINE];

        // STEP 5: Check for messages from server
        if (FD_ISSET(sock, &read_fds)) {

            int bytes = recv(sock, chunk, sizeof(chunk), 0);

            if (bytes <= 0) {
                printf("\nServer disconnected.\n");
                break;
            }

            if (!linebuf_append(&from_server, chunk, bytes)) {
                printf("\nProtocol error: line too long.\n");
                break;
            }

            int result;

            while ((result = linebuf_pop(&from_server,
                                         line, sizeof(line))) > 0) {
                handle_server_line(&state, line);
            }

            if (result < 0) {
                printf("\nProtocol error: line too long.\n");
                break;
            }
        }

        // STEP 6: Check for keyboard input
        if (FD_ISSET(STDIN_FILENO, &read_fds)) {

            int bytes = (int)read(STDIN_FILENO, chunk, sizeof(chunk));

            if (bytes <= 0) {
                break;      // end of input (Ctrl-D)
            }

            if (!linebuf_append(&from_keyboard, chunk, bytes)) {
                printf("Input line too long.\n");
                linebuf_init(&from_keyboard);
                continue;
            }

            int result;

            while (running &&
                   (result = linebuf_pop(&from_keyboard,
                                         line, sizeof(line))) != 0) {
                if (result < 0) {
                    printf("Input line too long.\n");
                    linebuf_init(&from_keyboard);
                    break;
                }

                if (!handle_user_line(sock, &state, line)) {
                    running = false;
                }
            }
        }
    }

    send_message(sock, "QUIT\n");
    close(sock);

    printf("Disconnected from server.\n");

    return 0;
}
