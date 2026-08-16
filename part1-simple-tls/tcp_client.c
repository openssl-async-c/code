#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <stdlib.h>

int main() {
    while (1) {
        int sock = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in serv_addr = {0};

        serv_addr.sin_family = AF_INET;
        serv_addr.sin_port = htons(8080);
        inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr);

        connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr));

        const char* req = "GET / HTTP/1.0\r\nHost: localhost\r\n\r\n";
        write(sock, req, strlen(req));

        char buf[2048] = {0};
        read(sock, buf, sizeof(buf)-1);
        shutdown(sock, SHUT_WR);
        printf("Client received:\n%s\n", buf);
        close(sock);

        sleep(2);
    }
    return 0;
}
