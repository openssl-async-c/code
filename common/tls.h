#ifndef OPENSSL_ASYNC_C_TLS_H
#define OPENSSL_ASYNC_C_TLS_H

#include <openssl/ssl.h>

SSL_CTX *tls_init(const SSL_METHOD *method, int verify);

#endif
