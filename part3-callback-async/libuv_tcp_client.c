#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uv.h>

typedef struct context {
    uv_loop_t *loop;
    uv_tcp_t client;
    uv_connect_t connect;
    uv_shutdown_t shutdown;
} context;

void do_connect(uv_loop_t *loop);

void alloc_buffer(uv_handle_t *handle, size_t suggested_size, uv_buf_t *buf) {
    buf->base = malloc(suggested_size);
    buf->len = suggested_size;
}

void on_disconnect(uv_handle_t *handle) {
    context *client = handle->data;
    printf("[+] TCP disconnected\n");
    uv_sleep(1000);
    do_connect(client->loop);
}

void on_shutdown(uv_shutdown_t *req, int status) {
    context *client = req->data;
    uv_close((uv_handle_t*)&client->client, on_disconnect);
}

void after_write(uv_write_t* req, int status) {
    if (status == 0)
        printf("[+] WRITE completed\n");
    else if (status < 0)
        printf("[-] WRITE completed: %s\n", uv_strerror(status));
    free(req);
}

void on_read(uv_stream_t *stream, ssize_t nread, const uv_buf_t *buf) {
    context *client = stream->data;
    if (nread > 0) {
        printf("[+] READ completed\n");
        printf("Response:\n%.*s\n", (int)nread, buf->base);
        uv_shutdown(&client->shutdown, stream, on_shutdown);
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
        do_connect(client->loop);
        return;
    }
    printf("[+] TCP handshake completed\n");

    char *request = "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n";

    uv_buf_t wrbuf = uv_buf_init((char*)request, strlen(request));
    uv_write_t *write_req = malloc(sizeof(uv_write_t));
    uv_write(write_req, req->handle, &wrbuf, 1, after_write);

    uv_read_start(req->handle, alloc_buffer, on_read);
}

void do_connect(uv_loop_t *loop) {
    context *client = malloc(sizeof(*client));
    client->loop = loop;

    uv_tcp_init(client->loop, &client->client);
    struct sockaddr_in dest;
    uv_ip4_addr("127.0.0.1", 8080, &dest);

    client->connect.data = client;
    client->client.data = client;
    client->shutdown.data = client;
    printf("[*] Connecting...\n");
    uv_tcp_connect(&client->connect, &client->client, (const struct sockaddr*)&dest, on_connect);

}

int main() {
    uv_loop_t *loop = uv_default_loop();
    do_connect(loop);
    return uv_run(loop, UV_RUN_DEFAULT);
}
