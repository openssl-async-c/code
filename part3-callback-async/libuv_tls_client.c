#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>
#include "tls.h"
#include <openssl/ssl.h>
#include <openssl/err.h>
#define EVENT_BUFFER 65535
#define REQUEST "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n"


typedef struct context {
    uv_loop_t *loop;
    uv_tcp_t client;
    uv_connect_t connect;
    uv_shutdown_t shutdown;
    uv_write_t write_req;
    SSL_CTX *ssl_ctx;
    SSL *ssl;
    BIO *rbio;
    BIO *wbio;
} context;

int do_tls_shutdown(SSL *ssl) {
    int ret = SSL_shutdown(ssl);
    if (ret == 1) {
        printf("[+] TLS session ended: %d\n", ret);
        return 1;
    } else if (ret == 0) {
        ret = SSL_shutdown(ssl);
        printf("[+] TLS session ended: %d\n", ret);
        return (ret == 1) ? 1 : -1;
    } else {
        ERR_print_errors_fp(stdout);
        return -1;
    }
}

typedef struct flush_tls_callback_type {
    void *data;
    void (*callback)(context *client, int status);
    char *buffer;
} flush_tls_callback_type;

void flush_tls_callback(uv_write_t* req, int status) {
    flush_tls_callback_type *ftct = req->data;
    free(req);
    free(ftct->buffer);
    if (ftct->callback) {
        ftct->callback(ftct->data, status);
    }
    free(ftct);
}

void flush_tls_write(context *client, void *cb) {
    char buffer[EVENT_BUFFER];
    int bytes;
    while ((bytes = BIO_read(client->wbio, buffer, sizeof(buffer))) > 0) {
        char *out = malloc(bytes);
        memcpy(out, buffer, bytes);
        uv_buf_t write_buffer = uv_buf_init(out, bytes);
        uv_write_t *write_req = malloc(sizeof(*write_req));
        flush_tls_callback_type *ftct = malloc(sizeof(*ftct));
        write_req->data = ftct;
        ftct->data = client;
        ftct->callback = cb;
        ftct->buffer = out;
        uv_write(write_req, (uv_stream_t*)&client->client, &write_buffer, 1, flush_tls_callback);
    }
}


void do_connect(context *client);
void alloc_buffer(uv_handle_t *handle, size_t suggested_size, uv_buf_t *buf) {
    buf->base = malloc(suggested_size);
    buf->len = suggested_size;
}

void on_disconnect(uv_handle_t *handle) {
    context *client = handle->data;
    printf("[+] TCP disconnected\n");
    uv_sleep(1000);
    SSL_free(client->ssl);
    do_connect(client);
}

void on_shutdown(uv_shutdown_t *req, int status) {
    context *client = req->data;
    uv_close((uv_handle_t*)&client->client, on_disconnect);
}

void after_write(context *client, int status) {
    if (status == 0)
        printf("[+] WRITE completed\n");
    else if (status < 0)
        printf("[-] WRITE completed: %s\n", uv_strerror(status));
}

int do_tls_handshake_client(context *client) {
    if (!SSL_is_init_finished(client->ssl)) {
        int r = SSL_connect(client->ssl);

        if (r == 1) {
            printf("[+] SSL handshake completed\n");
            flush_tls_write(client, NULL);
            return 1;
        }
        else if (r < 1) {
            int err = SSL_get_error(client->ssl, r);
            if (err == SSL_ERROR_WANT_READ) {
                flush_tls_write(client, NULL);
            } else if (err == SSL_ERROR_WANT_WRITE) {
                flush_tls_write(client, NULL);
            } else {
                ERR_print_errors_fp(stdout);
                return 0;
            }
        }
    }

    return 0;
}

void on_read(uv_stream_t* stream, ssize_t nread, const uv_buf_t* buf)
{
    context *client = stream->data;
    if (nread > 0) {
        BIO_write(client->rbio, buf->base, nread);
        int handshaked = do_tls_handshake_client(client);
        if (handshaked > 0) {
            SSL_write(client->ssl, REQUEST, strlen(REQUEST));
            flush_tls_write(client, after_write);
        } else if (!handshaked) {
            char buffer[EVENT_BUFFER];
            *buffer = 0;
            size_t buffer_size = 0;
            int read_size = 0;
            while ( 1 ) {
                char read_buffer[EVENT_BUFFER] = { 0 };
                read_size = SSL_read(client->ssl, read_buffer, EVENT_BUFFER - 1);
                if (read_size <= 0) {
                    break;
                }
                strncat(buffer, read_buffer, read_size);
                buffer_size += read_size;
            }
            if (buffer_size > 0) {
                printf("[+] TLS session started\n");
                printf("[+] READ completed\n");
                printf("<<< %s\n", buffer);
                do_tls_shutdown(client->ssl);
                uv_shutdown(&client->shutdown, (uv_stream_t*)&client->client, on_shutdown);
            }
            else {
                int err = SSL_get_error(client->ssl, read_size);
                if ((err == SSL_ERROR_WANT_READ) || (err == SSL_ERROR_WANT_WRITE )) { }
                else if (err == SSL_ERROR_ZERO_RETURN) {
                    printf("[+] TLS session ended: %d\n", nread);
                    do_tls_shutdown(client->ssl);
                    uv_shutdown(&client->shutdown, (uv_stream_t*)&client->client, on_shutdown);
                    uv_close((uv_handle_t*) stream, on_disconnect);
                } else {
                    printf("[-] TLS session error: %d/%d\n", nread, err);
                    uv_shutdown_t* req = (uv_shutdown_t*)malloc(sizeof(uv_shutdown_t));
                    uv_shutdown(&client->shutdown, (uv_stream_t*)&client->client, on_shutdown);
                    uv_close((uv_handle_t*) stream, on_disconnect);
                }
            }
        }
        else {
            uv_shutdown_t* req = (uv_shutdown_t*)malloc(sizeof(uv_shutdown_t));
            req->data = client;
            uv_shutdown(req, (uv_stream_t*)&client->client, on_shutdown);
            uv_close((uv_handle_t*) stream, on_disconnect);
        }

    } else if (nread == UV_EOF) {
        printf("[-] EOF\n");
        uv_shutdown(&client->shutdown, stream, on_shutdown);
    } else {
        printf("[-] READ completed\n");
        uv_close((uv_handle_t*) stream, on_disconnect);
    }
    free(buf->base);

}

void on_connect(uv_connect_t* req, int status) {
    context *client = req->data;
    if (status < 0) {
        printf("[-] TCP handshake error: %s\n", uv_strerror(status));
        uv_sleep(1000);
        do_connect(client);
        return;
    }
    printf("[+] TCP handshake completed\n");

    uv_read_start(req->handle, alloc_buffer, on_read);
    do_tls_handshake_client(client);
}

void create_tls_client(context *client) {
    client->ssl = SSL_new(client->ssl_ctx);
    client->rbio = BIO_new(BIO_s_mem());
    client->wbio = BIO_new(BIO_s_mem());
    SSL_set_bio(client->ssl, client->rbio, client->wbio);
    SSL_set_connect_state(client->ssl);
}

void do_connect(context *client) {
    create_tls_client(client);
    uv_tcp_init(client->loop, &client->client);
    struct sockaddr_in dest;
    uv_ip4_addr("127.0.0.1", 8443, &dest);

    client->connect.data = client;
    client->client.data = client;
    client->shutdown.data = client;
    printf("[*] Connecting...\n");
    uv_tcp_connect(&client->connect, &client->client, (const struct sockaddr*)&dest, on_connect);

}

int main() {
    context *client = calloc(1, sizeof(*client));
    client->loop = uv_default_loop();
    client->ssl_ctx = tls_init(TLS_client_method(), SSL_VERIFY_NONE);
    do_connect(client);
    return uv_run(client->loop, UV_RUN_DEFAULT);
}
