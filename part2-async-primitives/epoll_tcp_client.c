#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/epoll.h>

#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 8080
#define MAX_EVENTS 10

int make_non_blocking(int fd) {
    return fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
}

int connect_non_blocking(char *ip, int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    make_non_blocking(fd);

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(port)
    };
    inet_pton(AF_INET, ip, &addr.sin_addr);

    int res = connect(fd, (struct sockaddr*)&addr, sizeof(addr));
    if (res < 0 && errno != EINPROGRESS && errno != EALREADY) {
        perror("connect");
        close(fd);
        return -1;
    }
    return fd;
}

int main() {
    int sockfd = connect_non_blocking(SERVER_IP, SERVER_PORT);
    int epfd = epoll_create1(0);
    struct epoll_event ev = { .events = EPOLLOUT, .data.fd = sockfd };
    epoll_ctl(epfd, EPOLL_CTL_ADD, sockfd, &ev);

    struct epoll_event events[MAX_EVENTS];

    int connected = 0;
    int shutdowning = 0;

    while (1) {
        int n = epoll_wait(epfd, events, MAX_EVENTS, 5000);
        if (n <= 0) continue;

        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;

            if (!connected) {
                printf("[+] TCP handshake completed\n");
                int err;
                socklen_t len = sizeof(err);
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
                if (err == 0) {
                    connected = 1;
                    struct epoll_event ev = { .events = EPOLLIN, .data.fd = fd };
                    epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &ev);
                }

                char *request = "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n";
                int sent = write(fd, request, strlen(request));
                if (sent < 0)
                    shutdowning = 1;
                else
                    printf("[+] WRITE completed\n");
            }
            else if (shutdowning) {
                shutdowning = 0;
                connected = 0;
                close(fd);
                printf("[+] TCP disconnected\n");
                sleep(1);

                printf("[*] Connecting...\n");

                sockfd = connect_non_blocking(SERVER_IP, SERVER_PORT);

                struct epoll_event ev;
                ev.events = EPOLLOUT;
                ev.data.fd = sockfd;
                epoll_ctl(epfd, EPOLL_CTL_ADD, sockfd, &ev);
            }
        else if (events[i].events & EPOLLIN) {
                char buffer[4096];
                int bytes = read(fd, buffer, sizeof(buffer) - 1);
                if (bytes > 0) {
                    buffer[bytes] = '\0';
                    printf("[+] READ completed\n");
                    printf("<<< %s\n", buffer);
                    shutdown(fd, SHUT_WR);
                } else {
                    printf("[-] TCP disconnected.\n");
                    shutdowning = 1;
                }
            }
        }

    }

    close(epfd);
    return 0;
}
