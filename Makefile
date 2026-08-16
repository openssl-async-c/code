# Companion code for the OpenSSL async C series (parts 1–3).
CC ?= gcc
CFLAGS ?= -Wall -O2
CPPFLAGS += -Icommon

OPENSSL_CFLAGS := $(shell pkg-config --cflags openssl 2>/dev/null)
OPENSSL_LIBS := $(shell pkg-config --libs openssl 2>/dev/null)
ifeq ($(OPENSSL_LIBS),)
  OPENSSL_LIBS := -lssl -lcrypto
endif

UV_CFLAGS := $(shell pkg-config --cflags libuv 2>/dev/null)
UV_LIBS := $(shell pkg-config --libs libuv 2>/dev/null)
ifeq ($(UV_LIBS),)
  UV_LIBS := -luv
endif

CERTS := certs/server.crt certs/server.key
TLS_COMMON := common/tls.o

PART1 := \
	part1-simple-tls/tcp_server \
	part1-simple-tls/tcp_client \
	part1-simple-tls/tls_server \
	part1-simple-tls/tls_client

PART2 := \
	part2-async-primitives/epoll_tcp_server \
	part2-async-primitives/epoll_tcp_client \
	part2-async-primitives/epoll_tls_server \
	part2-async-primitives/epoll_tls_client

PART3_TCP := \
	part3-callback-async/libuv_tcp_server \
	part3-callback-async/libuv_tcp_client

PART3_TLS := \
	part3-callback-async/libuv_tls_server \
	part3-callback-async/libuv_tls_client

.PHONY: all part1 part2 part3 certs clean

all: certs part1 part2

part1: $(PART1)
part2: $(PART2)
part3: $(PART3_TCP) $(PART3_TLS)

certs: $(CERTS)
$(CERTS):
	bash certs/generate.sh

common/tls.o: common/tls.c common/tls.h
	$(CC) $(CFLAGS) $(CPPFLAGS) $(OPENSSL_CFLAGS) -c -o $@ $<

part1-simple-tls/tcp_%: part1-simple-tls/tcp_%.c
	$(CC) $(CFLAGS) -o $@ $<

part1-simple-tls/tls_%: part1-simple-tls/tls_%.c
	$(CC) $(CFLAGS) $(OPENSSL_CFLAGS) -o $@ $< $(OPENSSL_LIBS)

part2-async-primitives/epoll_tcp_%: part2-async-primitives/epoll_tcp_%.c
	$(CC) $(CFLAGS) -o $@ $<

part2-async-primitives/epoll_tls_%: part2-async-primitives/epoll_tls_%.c
	$(CC) $(CFLAGS) $(OPENSSL_CFLAGS) -o $@ $< $(OPENSSL_LIBS)

part3-callback-async/libuv_tcp_%: part3-callback-async/libuv_tcp_%.c
	$(CC) $(CFLAGS) $(UV_CFLAGS) -o $@ $< $(UV_LIBS)

part3-callback-async/libuv_tls_%: part3-callback-async/libuv_tls_%.c $(TLS_COMMON)
	$(CC) $(CFLAGS) $(CPPFLAGS) $(OPENSSL_CFLAGS) $(UV_CFLAGS) -o $@ $< $(TLS_COMMON) $(OPENSSL_LIBS) $(UV_LIBS)

clean:
	rm -f $(PART1) $(PART2) $(PART3_TCP) $(PART3_TLS) $(TLS_COMMON)
	rm -f certs/server.crt certs/server.key
