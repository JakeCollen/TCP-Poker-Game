
// client.c

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>

#define PORT 8080
#define BUFFER_SIZE 1024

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

int main(int argc, char *argv[]) {

    int sock;
    struct sockaddr_in server_addr;

    char buffer[BUFFER_SIZE];

    // Server IP is supplied as an argument
    const char *server_ip =
        (argc >= 2) ? argv[1] : "127.0.0.1";

    // STEP 1: Create TCP socket
    sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock < 0) {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    // STEP 2: Configure server address
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);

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

    printf("Type messages to send to other clients.\n");
    printf("Type /quit to disconnect.\n\n");

    // STEP 4: Monitor keyboard and server socket
    while (1) {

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

        // STEP 5: Check for messages from server
        if (FD_ISSET(sock, &read_fds)) {

            int bytes = recv(sock, buffer,
                             sizeof(buffer) - 1, 0);

            if (bytes <= 0) {
                printf("\nServer disconnected.\n");
                break;
            }

            buffer[bytes] = '\0';
            printf("%s", buffer);
            fflush(stdout);
        }

        // STEP 6: Check for keyboard input
        if (FD_ISSET(STDIN_FILENO, &read_fds)) {

            if (fgets(buffer, sizeof(buffer), stdin) == NULL)
                break;

            if (strcmp(buffer, "/quit\n") == 0)
                break;

            if (send_all(sock, buffer, strlen(buffer)) < 0) {
                printf("Failed to send message.\n");
                break;
            }
        }
    }

    close(sock);

    printf("Disconnected from server.\n");

    return 0;
}
