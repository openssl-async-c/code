#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>
#include "tls.h"
#include <openssl/ssl.h>
#include <openssl/err.h>

#define RESPONSE "HTTP/1.1 200 OK\r\nContent-Length: 13\r\n\r\nHello, world!"
#define EVENT_BUFFER 65536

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

typedef struct server_context {
    uv_loop_t *loop;
    uv_tcp_t server;
    SSL_CTX *ssl_ctx;
} server_context;

void alloc_buffer(uv_handle_t *handle, size_t suggested_size, uv_buf_t *buf) {
    buf->base = malloc(suggested_size);
    buf->len = suggested_size;
}

void on_disconnect(uv_handle_t* handle) {
    free(handle->data);
}

void on_shutdown(uv_shutdown_t *req, int status) {
    context *client = req->data;
    uv_close((uv_handle_t*)&client->client, on_disconnect);
} 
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
        int err = SSL_get_error(ssl, ret);
        ERR_print_errors_fp(stdout);
        return -1;
    }
}

void after_write(uv_write_t *req, int status) {
    context *client = req->data;
    free(req);     do_tls_shutdown(client->ssl);
    uv_shutdown(&client->shutdown, (uv_stream_t*)&client->client, on_shutdown);
}
 typedef struct flush_tls_callback_type {     void *data;     void (*callback)(context *client, int status);     char *buffer; } flush_tls_callback_type; void flush_tls_callback(uv_write_t* req, int status) {     flush_tls_callback_type *ftct = req->data;     free(req);     free(ftct->buffer);     if (ftct->callback) {         ftct->callback(ftct->data, status);     }     free(ftct); } 
void flush_tls_write(context *client, void *cb) {     char buffer[EVENT_BUFFER];     int bytes;     while ((bytes = BIO_read(client->wbio, buffer, sizeof(buffer))) > 0) {         char *out = malloc(bytes);         memcpy(out, buffer, bytes);         uv_buf_t write_buffer;         write_buffer = uv_buf_init(out, bytes);         uv_write_t *write_req = malloc(sizeof(*write_req));         flush_tls_callback_type *ftct = malloc(sizeof(*ftct));         write_req->data = ftct;         ftct->data = client;         ftct->callback = cb;         ftct->buffer = out;         uv_write(write_req, (uv_stream_t*)&client->client, &write_buffer, 1, flush_tls_callback);     } } 

int do_tls_handshake_server(context *client) {
    if (!SSL_is_init_finished(client->ssl)) {
        int r = SSL_accept(client->ssl);

        if (r == 1) {             flush_tls_write(client, NULL);             return 1;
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

void on_read(uv_stream_t *stream, ssize_t nread, const uv_buf_t *buf) {
    context *client = stream->data;
    if (nread > 0) {
        BIO_write(client->rbio, buf->base, nread);
        int handshaked = do_tls_handshake_server(client);
        if (handshaked >= 0) {
            char buffer[1024*1024];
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

                SSL_write(client->ssl, RESPONSE, strlen(RESPONSE));
                flush_tls_write(client, NULL);
            }
            if (buffer_size > 0) {
                // there is data in buffer of size “buffer_size”
            } else {
                int err = SSL_get_error(client->ssl, buffer_size);
                if (err != SSL_ERROR_WANT_READ && err != SSL_ERROR_WANT_WRITE) {                     ERR_print_errors_fp(stderr);                     do_tls_shutdown(client->ssl);
                    uv_shutdown(&client->shutdown, stream, on_shutdown);
                }
            }
        }
    } else if (nread == UV_EOF) {
        uv_shutdown(&client->shutdown, stream, on_shutdown);
    } else {
        uv_close((uv_handle_t*) stream, on_disconnect);
    }

    free(buf->base);
}

void create_tls_client(server_context *sctx, context *client) {
    client->ssl_ctx = sctx->ssl_ctx;
    client->ssl = SSL_new(client->ssl_ctx);
    client->rbio = BIO_new(BIO_s_mem());
    client->wbio = BIO_new(BIO_s_mem());
    SSL_set_bio(client->ssl, client->rbio, client->wbio);
    SSL_set_accept_state(client->ssl);
}

void on_new_connection(uv_stream_t *server, int status) {
    server_context *sctx = server->data;
    if (status < 0) return;

    context *client = malloc(sizeof(*client));
    client->loop = sctx->loop;
    create_tls_client(sctx, client);

    uv_tcp_init(client->loop, &client->client);
    client->client.data = client;
    client->connect.data = client;
    client->shutdown.data = client;
    if (uv_accept(server, (uv_stream_t*)&client->client) == 0) {
        uv_read_start((uv_stream_t*)&client->client, alloc_buffer, on_read);
    } else {
        uv_close((uv_handle_t*)&client->client, on_disconnect);
    }
}

int main() {
    server_context *sctx = malloc(sizeof(*sctx));
    sctx->loop = uv_default_loop();
    sctx->ssl_ctx = tls_init(TLS_server_method(), SSL_VERIFY_NONE);

    uv_tcp_init(sctx->loop, &sctx->server);
    sctx->server.data = sctx;
    struct sockaddr_in addr;
    uv_ip4_addr("0.0.0.0", 8443, &addr);

    uv_tcp_bind(&sctx->server, (const struct sockaddr*)&addr, 0);
    uv_listen((uv_stream_t*)&sctx->server, 128, on_new_connection);

    uv_run(sctx->loop, UV_RUN_DEFAULT);
    SSL_CTX_free(sctx->ssl_ctx);

}
