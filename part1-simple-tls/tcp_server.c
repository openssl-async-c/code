#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <netinet/in.h>

int main() {
    int server_fd, client_fd;
    struct sockaddr_in addr = {0};
    char buffer[2048];

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = INADDR_ANY;
    bind(server_fd, (struct sockaddr*)&addr, sizeof(addr));
    listen(server_fd, 128);

    while (1) {
        client_fd = accept(server_fd, NULL, NULL);
        memset(buffer, 0, sizeof(buffer));
        read(client_fd, buffer, sizeof(buffer)-1);
        printf("Received:\n%s\n", buffer);

        char *response =
            "HTTP/1.0 200 OK\r\n"
            "Content-Type: text/plain\r\n"
            "Content-Length: 18\r\n"
            "\r\n"
            "I am a TCP server\n";
        write(client_fd, response, strlen(response));
        shutdown(client_fd, SHUT_WR);
        close(client_fd);
    }
    close(server_fd);
    return 0;
}
