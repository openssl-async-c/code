#define RENEW_TIME 100

typedef struct keystruct {
    unsigned char name[16];
    unsigned char aes_key[32];
    unsigned char hmac_key[32];
    time_t expire;} keystruct;

typedef struct keystore {
    keystruct **key_store;
    int key_count;
    int max_keys;
    int current_index;
} keystore;

keystore *keys;
keystore *create_keystore(int max_keys) {
    keystore *keys = calloc(1, sizeof(keystore));
    keys->max_keys = max_keys;
    keys->current_index = -1;
    keys->key_store = calloc(max_keys, sizeof(keystruct *));
    return keys;
}

keystruct *createkey(keystore *keys)
{
    if (keys->key_count >= keys->max_keys)
        keys->key_count = 0;

    keystruct *key = keys->key_store[keys->key_count++] = calloc(1, sizeof(keystruct));

    if (RAND_bytes(key->name, 16) <= 0)
        return NULL;

    if (RAND_bytes(key->aes_key, sizeof(key->aes_key)) <= 0)
        return NULL;
    if (RAND_bytes(key->hmac_key, sizeof(key->hmac_key)) <= 0)
        return NULL;

    key->expire = time(NULL) + 24 * 60 * 60;

    keys->current_index = keys->key_count - 1;

    return key;
}

keystruct *currentkey(keystore *keys)
{
    if (keys->current_index >= 0 && keys->current_index < keys->key_count)
        return keys->key_store[keys->current_index];

    return createkey(keys);
}

keystruct *findkey(keystore *keys, const unsigned char key_name[16])
{
    for (int i = 0; i < keys->key_count; i++) {
        if (memcmp(keys->key_store[i]->name, key_name, 16) == 0)
            return keys->key_store[i];
    }
    return NULL;
}

int ssl_tlsext_ticket_key_cb(SSL *s, unsigned char key_name[16], unsigned char *iv, EVP_CIPHER_CTX *ctx, EVP_MAC_CTX *hctx, int enc)
{
    OSSL_PARAM params[3];
    if (!keys)
    	keys = create_keystore(16);

    if (enc) {
        if (RAND_bytes(iv, EVP_MAX_IV_LENGTH) <= 0)
            return -1;

        keystruct *key = currentkey(keys);
        if (key == NULL) {
            key = createkey(keys);
            if (key == NULL)
                return 0;
        }
        memcpy(key_name, key->name, 16);

        if (EVP_EncryptInit_ex(ctx, EVP_aes_256_cbc(), NULL, key->aes_key, iv) == 0)
           return -1;

        params[0] = OSSL_PARAM_construct_octet_string(OSSL_MAC_PARAM_KEY, key->hmac_key, 32);
        params[1] = OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_DIGEST, "sha256", 0);
        params[2] = OSSL_PARAM_construct_end();
        if (EVP_MAC_CTX_set_params(hctx, params) == 0)
           return -1;

        return 1;

    } else {
        time_t t = time(NULL);
        keystruct *key = findkey(keys, key_name);

        if (key == NULL || key->expire < t)
            return 0;

        params[0] = OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_KEY, key->hmac_key, 32);
        params[1] = OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_DIGEST, "sha256", 0);
        params[2] = OSSL_PARAM_construct_end();
        if (EVP_MAC_CTX_set_params(hctx, params) == 0)
           return -1;

        if (EVP_DecryptInit_ex(ctx, EVP_aes_256_cbc(), NULL, key->aes_key, iv) == 0)
           return -1;

        if (key->expire < t - RENEW_TIME) {
            return 2;
        }
        return 1;
    }
}
