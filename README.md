# OpenSSL asynchronous client and server in C

Working code for the article series **OpenSSL asynchronous client and server in C**. Clone this repository and build the samples while you read.

Repository: [https://github.com/openssl-async-c/code](https://github.com/openssl-async-c/code)

| Article | Directory |
|---------|-----------|
| Part 1 — Simple TLS connection | [`part1-simple-tls/`](part1-simple-tls/) |
| Part 2 — Async OpenSSL primitives | [`part2-async-primitives/`](part2-async-primitives/) |
| Part 3 — Adapting to callback async case | [`part3-callback-async/`](part3-callback-async/) |

Shared TLS setup used by the libuv samples is in [`common/`](common/) (`tls_init()`).

## Requirements

- GCC or Clang
- OpenSSL 3.x development libraries (`pkg-config openssl`)
- **Part 2:** Linux (uses `epoll`)
- **Part 3:** [libuv](https://libuv.org/) (`pkg-config libuv`)

## Quick start

```bash
git clone https://github.com/openssl-async-c/code.git
cd code
make certs
cp certs/server.crt certs/server.key .
```

The TLS programs load `server.crt` and `server.key` from the **current working directory**.

### Part 1 — blocking TCP / TLS

```bash
make part1
./part1-simple-tls/tls_server          # listen on 8443
# another terminal:
./part1-simple-tls/tls_client
# or:
openssl s_client -connect 127.0.0.1:8443
```

Plain TCP samples use port **8080** (`tcp_server` / `tcp_client`).

### Part 2 — epoll (Linux)

```bash
make part2
./part2-async-primitives/epoll_tls_server
openssl s_client -connect 127.0.0.1:8443
```

### Part 3 — libuv + memory BIOs

```bash
make part3
./part3-callback-async/libuv_tls_server
# another terminal:
./part3-callback-async/libuv_tls_client
```

The TLS demos use `SSL_VERIFY_NONE` with the generated self-signed certificate so local tests work without mTLS. For production, enable peer verification as described in the articles.

## Layout

```text
certs/                 generate.sh — self-signed server.crt / server.key
common/                shared tls.h / tls.c
part1-simple-tls/      TCP and blocking TLS client/server
part2-async-primitives/  epoll TCP and TLS client/server
part3-callback-async/  libuv TCP/TLS samples and session-ticket callback
```

```bash
make          # certs + part1 + part2
make part1
make part2
make part3
make clean
```
