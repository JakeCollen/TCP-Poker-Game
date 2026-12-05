
// server.c

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#define PORT 8080
#define MAX_CLIENTS 10
#define BUFFER_SIZE 1024

typedef struct {
    int socket_fd;
    int player_id;
    char buffer[BUFFER_SIZE];
    int buffer_len;
} Client;

Client clients[MAX_CLIENTS];

// Send all bytes, including when send() sends only part
int send_all(int fd, const char *data, int length) {
    int total = 0;

    while (total < length) {
        int n = send(fd, data + total,
                     length - total, MSG_NOSIGNAL);

        if (n <= 0)
            return -1;

        total += n;
    }

    return 0;
}

// Send a message to one client
void send_message(int fd, const char *message) {
    send_all(fd, message, strlen(message));
}

// Send a message to every connected client
void broadcast(const char *message) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].socket_fd != -1) {
            send_message(clients[i].socket_fd, message);
        }
    }
}

// Remove a disconnected client
void remove_client(int index) {
    printf("Player %d disconnected.\n",
           clients[index].player_id);

    close(clients[index].socket_fd);

    clients[index].socket_fd = -1;
    clients[index].player_id = -1;
    clients[index].buffer_len = 0;
}

int main(void) {

    int server_fd;
    int next_player_id = 1;

    struct sockaddr_in server_addr;

    // Initialize client list
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].socket_fd = -1;
        clients[i].player_id = -1;
        clients[i].buffer_len = 0;
    }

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
    server_addr.sin_port = htons(PORT);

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

    printf("Poker server listening on port %d...\n", PORT);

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

        // Wait for activity
        int activity = select(max_fd + 1, &read_fds,
                              NULL, NULL, NULL);

        if (activity < 0) {
            perror("select");
            continue;
        }

        // STEP 6: Check for new connections
        if (FD_ISSET(server_fd, &read_fds)) {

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
                                 "Server is full.\n");
                    close(new_fd);
                }
                else {
                    clients[slot].socket_fd = new_fd;
                    clients[slot].player_id = next_player_id++;
                    clients[slot].buffer_len = 0;

                    char message[128];

                    snprintf(message, sizeof(message),
                             "WELCOME %d\n",
                             clients[slot].player_id);

                    send_message(new_fd, message);

                    printf("Player %d connected!\n",
                           clients[slot].player_id);

                    snprintf(message, sizeof(message),
                             "Player %d joined the server.\n",
                             clients[slot].player_id);

                    broadcast(message);
                }
            }
        }

        // STEP 7: Check messages from existing clients
        for (int i = 0; i < MAX_CLIENTS; i++) {

            int fd = clients[i].socket_fd;

            if (fd == -1 || !FD_ISSET(fd, &read_fds))
                continue;

            char incoming[512];

            int bytes = recv(fd, incoming,
                             sizeof(incoming), 0);

            // Client disconnected or error
            if (bytes <= 0) {
                int player_id = clients[i].player_id;
                remove_client(i);

                char message[128];

                snprintf(message, sizeof(message),
                         "Player %d left the server.\n",
                         player_id);

                broadcast(message);
                continue;
            }

            // Process received bytes
            for (int j = 0; j < bytes; j++) {

                char c = incoming[j];

                if (c == '\n') {

                    clients[i].buffer[
                        clients[i].buffer_len] = '\0';

                    char message[BUFFER_SIZE + 128];

                    snprintf(message, sizeof(message),
                             "Player %d: %s\n",
                             clients[i].player_id,
                             clients[i].buffer);

                    printf("%s", message);
                    broadcast(message);

                    clients[i].buffer_len = 0;
                }
                else if (c != '\r') {

                    if (clients[i].buffer_len <
                        BUFFER_SIZE - 1) {

                        clients[i].buffer[
                            clients[i].buffer_len++] = c;
                    }
                    else {
                        // Message too long
                        remove_client(i);
                        break;
                    }
                }
            }
        }
    }

    close(server_fd);
    return 0;
}
