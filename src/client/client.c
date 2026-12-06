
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
// Usage: ./build/client [server_ip] [name] [port]

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <signal.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#include "poker.h"
#include "protocol.h"
#include "render.h"

/* ---- Messages from the server ----------------------------------------- */

// The text drawn for every server message comes from the shared renderer
// (src/common/render.c), the same one the server uses for `nc` players.
static void handle_server_line(Renderer *renderer, char *line) {
    char text[4096];

    renderer_feed(renderer, line, text, sizeof(text));

    if (text[0] != '\0') {
        fputs(text, stdout);
        fflush(stdout);
    }
}

/* ---- Keyboard input --------------------------------------------------- */

// Turn one line typed by the user into a protocol message.
// Returns false when the user asked to quit.
static bool handle_user_line(int sock, char *line) {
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
            fputs(render_help_text(), stdout);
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

    signal(SIGPIPE, SIG_IGN);   // a dropped connection must not kill the program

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

    printf("Connected to poker server! (client build %s %s)\n", __DATE__, __TIME__);
    printf("Type /help for commands, /quit to disconnect.\n\n");

    Renderer renderer;
    renderer_init(&renderer, true, isatty(STDOUT_FILENO));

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
                handle_server_line(&renderer, line);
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

                if (!handle_user_line(sock, line)) {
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
