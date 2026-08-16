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
#include <openssl/ssl.h>
#include <openssl/err.h>
#include "tls.h"

#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 8443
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
    SSL_CTX *ctx = tls_init(TLS_client_method(), SSL_VERIFY_NONE);

    int sockfd = connect_non_blocking(SERVER_IP, SERVER_PORT);
    int epfd = epoll_create1(0);
    struct epoll_event ev = { .events = EPOLLOUT, .data.fd = sockfd };
    epoll_ctl(epfd, EPOLL_CTL_ADD, sockfd, &ev);

    struct epoll_event events[MAX_EVENTS];
    SSL *ssl = SSL_new(ctx);
    SSL_set_fd(ssl, sockfd);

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
                }
            }

            else if (shutdowning) {
                shutdowning = 0;
                connected = 0;
                close(fd);
                printf("[+] TCP disconnected\n");
                sleep(1);

                printf("[*] Connecting...\n");

                sockfd = connect_non_blocking(SERVER_IP, SERVER_PORT);
                ssl = SSL_new(ctx);
                SSL_set_fd(ssl, sockfd);
                struct epoll_event ev = { .events = EPOLLOUT, .data.fd = sockfd };
                epoll_ctl(epfd, EPOLL_CTL_ADD, sockfd, &ev);
            }

	    else if (!SSL_is_init_finished(ssl)) {
                int ret = SSL_connect(ssl);
                if (ret != 1) {
                    int err = SSL_get_error(ssl, ret);
                    if (err != SSL_ERROR_WANT_READ && err != SSL_ERROR_WANT_WRITE) {
                        ERR_print_errors_fp(stderr);
                    }
                    break;
                }

                printf("[+] SSL handshake completed\n");
                char *request = "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n";
                int sent = SSL_write(ssl, request, strlen(request));
                if (sent < 0)
                    shutdowning = 1;
                else
                    printf("[+] WRITE completed\n");
                ev.events = EPOLLIN;
                epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &ev);
            }

            else if (events[i].events & EPOLLIN) {
                char buffer[4096];
                int bytes = SSL_read(ssl, buffer, sizeof(buffer) - 1);
                if (bytes > 0) {
                    printf("[+] TLS session started\n");
		    printf("[+] READ completed\n");
                    buffer[bytes] = '\0';
                    printf("<<< %s\n", buffer);
                } else if (bytes == 0) {
                    int err = SSL_get_error(ssl, bytes);
                    if (err != SSL_ERROR_WANT_READ && err != SSL_ERROR_WANT_WRITE) {
                        ERR_print_errors_fp(stderr);
                        SSL_shutdown(ssl);
                        SSL_free(ssl);
                        shutdowning = 1;
                        shutdown(fd, SHUT_WR);
                        printf("[+] TLS session ended: %d\n", bytes);
                    }
                }
		else {
                    int err = SSL_get_error(ssl, bytes);
                    if (err != SSL_ERROR_WANT_READ && err != SSL_ERROR_WANT_WRITE) {
                        printf("[-] TLS session error: %d/%d\n", bytes, err);
                        ERR_print_errors_fp(stderr);
                        shutdowning = 1;
                        shutdown(fd, SHUT_WR);
                        SSL_free(ssl);
                    }
		    }
            }
        }
    }
}
