#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>

#define RESPONSE "HTTP/1.1 200 OK\r\nContent-Length: 13\r\n\r\nHello, world!"

typedef struct context {
    uv_loop_t *loop;
    uv_tcp_t client;
    uv_connect_t connect;
    uv_shutdown_t shutdown;
} context;

typedef struct server_context {
    uv_loop_t *loop;
    uv_tcp_t server;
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

void after_write(uv_write_t *req, int status) {
    context *client = req->data;
    free(req);
    uv_shutdown(&client->shutdown, (uv_stream_t*)&client->client, on_shutdown);
}

void on_read(uv_stream_t *stream, ssize_t nread, const uv_buf_t *buf) {
    context *client = stream->data;
    if (nread > 0) {         // there is data in buf of size ‘nread’
        uv_buf_t wrbuf = uv_buf_init(RESPONSE, strlen(RESPONSE));
        uv_write_t *write_req = malloc(sizeof(uv_write_t));
        write_req->data = client;
        uv_write(write_req, stream, &wrbuf, 1, after_write);
    } else if (nread == UV_EOF) {
        uv_shutdown(&client->shutdown, stream, on_shutdown);
    } else {
        uv_close((uv_handle_t*) stream, on_disconnect);
    }

    free(buf->base);
}

void on_new_connection(uv_stream_t *server, int status) {
    server_context *sctx = server->data;
    if (status < 0) return;

    context *client = malloc(sizeof(*client));
    client->loop = sctx->loop;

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

    uv_tcp_init(sctx->loop, &sctx->server);
    sctx->server.data = sctx;
    struct sockaddr_in addr;
    uv_ip4_addr("0.0.0.0", 8080, &addr);

    uv_tcp_bind(&sctx->server, (const struct sockaddr*)&addr, 0);
    uv_listen((uv_stream_t*) &sctx->server, 128, on_new_connection);

    uv_run(sctx->loop, UV_RUN_DEFAULT);
    return 0;
}
