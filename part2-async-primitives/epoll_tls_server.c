#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include "tls.h"

#define MAX_EVENTS 64
#define RESPONSE "HTTP/1.1 200 OK\r\nContent-Length: 13\r\n\r\nHello, world!"

int make_non_blocking(int fd) {
    return fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
}

int create_server_socket(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &(int){1}, sizeof(int));
    make_non_blocking(fd);

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(port),
        .sin_addr.s_addr = INADDR_ANY
    };

    bind(fd, (struct sockaddr*)&addr, sizeof(addr));
    listen(fd, SOMAXCONN);
    return fd;
}

int main() {
    SSL_CTX *ctx = tls_init(TLS_server_method(), SSL_VERIFY_NONE);

    int server_fd = create_server_socket(8443);
    int epoll_fd = epoll_create1(0);

    struct epoll_event ev = { .events = EPOLLIN, .data.fd = server_fd };
    epoll_ctl(epoll_fd, EPOLL_CTL_ADD, server_fd, &ev);

    struct epoll_event events[MAX_EVENTS];

    while (1) {
        int n = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
        for (int i = 0; i < n; i++) {
            if (events[i].data.fd == server_fd) {
                struct sockaddr_in addr;
                socklen_t addr_len = sizeof(addr);
                int client_fd = accept(server_fd, (struct sockaddr*)&addr, &addr_len);
                make_non_blocking(client_fd);

                SSL *ssl = SSL_new(ctx);
                SSL_set_fd(ssl, client_fd);

                struct epoll_event client_ev = { .events = EPOLLIN, .data.ptr = ssl };
                epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &client_ev);
            } else {
                SSL *ssl = (SSL*)events[i].data.ptr;
                int client_fd = SSL_get_fd(ssl);

                if (!SSL_is_init_finished(ssl)) {
                    int ret = SSL_accept(ssl);
                    if (ret <= 0) {
                        int err = SSL_get_error(ssl, ret);
                        if (err != SSL_ERROR_WANT_READ && err != SSL_ERROR_WANT_WRITE)
                            continue;
                    }
                }

                char buf[1024];
                int bytes = SSL_read(ssl, buf, sizeof(buf));
                if (bytes > 0) {
                    SSL_write(ssl, RESPONSE, sizeof(RESPONSE) - 1);
                }

                epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client_fd, NULL);
                SSL_shutdown(ssl);
                SSL_free(ssl);
                close(client_fd);
            }
        }
    }

    close(server_fd);
    SSL_CTX_free(ctx);

    return 0;
}
