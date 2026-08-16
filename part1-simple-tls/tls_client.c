#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <openssl/ssl.h>
#include <openssl/err.h>

SSL_CTX *tls_client_init() {
    OPENSSL_init_ssl(0, NULL);
    return SSL_CTX_new(TLS_client_method());
}

int main() {
    SSL_CTX *ctx = tls_client_init();

    while (1) {
        int sock = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in serv_addr = {0};
        serv_addr.sin_family = AF_INET;
        serv_addr.sin_port = htons(8443);
        inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr);
        connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr));

        SSL *ssl = SSL_new(ctx);
        SSL_set_fd(ssl, sock);
        SSL_connect(ssl);

        const char* req = "GET / HTTP/1.0\r\nHost: localhost\r\n\r\n";
        SSL_write(ssl, req, strlen(req));

        char buf[2048] = {0};
        SSL_read(ssl, buf, sizeof(buf)-1);
        printf("TLS Client received:\n%s\n", buf);

        SSL_shutdown(ssl);
        SSL_free(ssl);         shutdown(sock, SHUT_WR);
        close(sock);
        sleep(2);
    }

    SSL_CTX_free(ctx);
    return 0;
}
