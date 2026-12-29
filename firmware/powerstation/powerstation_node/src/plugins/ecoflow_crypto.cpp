// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// Portions from lollokara/ESP32-Ecoflow-BLE (GPL-3.0) - ECDH on secp160r1 with mbedTLS.
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "../../config.h"

#if PLUGIN_ECOFLOW

#include "ecoflow_crypto.h"
#include "ecoflow_proto.h"
#include <string.h>
#include "esp_random.h"
#include "mbedtls/aes.h"
#include "mbedtls/md5.h"

// secp160r1 is not built into mbedTLS: the curve is loaded as a custom group
#define SECP160R1_P  "FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFF"
#define SECP160R1_A  "FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF7FFFFFFC"
#define SECP160R1_B  "1C97BEFC54BD7A8B65ACF89F81D4D4ADC565FA45"
#define SECP160R1_GX "4A96B5688EF573284664698968C38BB913CBFC82"
#define SECP160R1_GY "23A628553168947D59DCC912042351377AC5FB32"
#define SECP160R1_N  "0100000000000000000001F4C8F927AED3CA752257"

static int rng(void*, unsigned char* out, size_t n) {
    esp_fill_random(out, n);
    return 0;
}

EfCrypto::EfCrypto() {
    mbedtls_ecp_group_init(&grp);
    mbedtls_mpi_init(&d);
    mbedtls_ecp_point_init(&q);
    ready = mbedtls_mpi_read_string(&grp.P, 16, SECP160R1_P) == 0 &&
            mbedtls_mpi_read_string(&grp.A, 16, SECP160R1_A) == 0 &&
            mbedtls_mpi_read_string(&grp.B, 16, SECP160R1_B) == 0 &&
            mbedtls_ecp_point_read_string(&grp.G, 16, SECP160R1_GX, SECP160R1_GY) == 0 &&
            mbedtls_mpi_read_string(&grp.N, 16, SECP160R1_N) == 0;
    grp.pbits = 160;
    grp.nbits = 161;
}

EfCrypto::~EfCrypto() {
    mbedtls_ecp_group_free(&grp);
    mbedtls_mpi_free(&d);
    mbedtls_ecp_point_free(&q);
}

void EfCrypto::md5(const uint8_t* data, size_t n, uint8_t out[16]) {
    mbedtls_md5(data, n, out);
}

bool EfCrypto::generate(uint8_t pub[40]) {
    if (!ready) return false;
    if (mbedtls_ecp_gen_keypair(&grp, &d, &q, rng, nullptr) != 0) return false;
    // Uncompressed point is 04 | X | Y; the device wants X | Y
    uint8_t buf[41];
    size_t len = 0;
    if (mbedtls_ecp_point_write_binary(&grp, &q, MBEDTLS_ECP_PF_UNCOMPRESSED, &len, buf, sizeof(buf)) != 0 ||
        len != 41)
        return false;
    memcpy(pub, buf + 1, 40);
    return true;
}

bool EfCrypto::shared(const uint8_t* peer, size_t n) {
    if (!ready || n != 40) return false;
    mbedtls_ecp_point p, s;
    mbedtls_ecp_point_init(&p);
    mbedtls_ecp_point_init(&s);
    uint8_t buf[41];
    buf[0] = 0x04;
    memcpy(buf + 1, peer, 40);
    bool ok = mbedtls_ecp_point_read_binary(&grp, &p, buf, sizeof(buf)) == 0 &&
              mbedtls_ecp_check_pubkey(&grp, &p) == 0 &&
              mbedtls_ecp_mul(&grp, &s, &d, &p, rng, nullptr) == 0;
    uint8_t secret[20];
    size_t len = 0;
    if (ok) ok = mbedtls_ecp_point_write_binary(&grp, &s, MBEDTLS_ECP_PF_UNCOMPRESSED, &len, buf, sizeof(buf)) == 0 &&
                 len == 41;
    if (ok) memcpy(secret, buf + 1, 20);   // shared secret = X coordinate
    if (ok) {
        memcpy(key, secret, 16);
        md5(secret, 20, iv);
    }
    mbedtls_ecp_point_free(&p);
    mbedtls_ecp_point_free(&s);
    return ok;
}

void EfCrypto::session(const uint8_t material[32]) {
    md5(material, 32, key);
}

void EfCrypto::fromSerial(const char* sn) {
    size_t n = strlen(sn);
    md5((const uint8_t*)sn, n, key);
    char rev[24];
    if (n >= sizeof(rev)) n = sizeof(rev) - 1;
    for (size_t i = 0; i < n; i++) rev[i] = sn[n - 1 - i];
    md5((const uint8_t*)rev, n, iv);
}

size_t EfCrypto::encrypt(const uint8_t* in, size_t n, uint8_t* out, size_t max) {
    if (n + 16 > max) return 0;
    memcpy(out, in, n);
    size_t m = efPad(out, n, max);
    if (!m) return 0;
    uint8_t v[16];
    memcpy(v, iv, 16);
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    bool ok = mbedtls_aes_setkey_enc(&aes, key, 128) == 0 &&
              mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_ENCRYPT, m, v, out, out) == 0;
    mbedtls_aes_free(&aes);
    return ok ? m : 0;
}

size_t EfCrypto::decrypt(const uint8_t* in, size_t n, uint8_t* out, size_t max) {
    size_t m = n - n % 16;
    if (m == 0 || m > max) return 0;
    uint8_t v[16];
    memcpy(v, iv, 16);
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    bool ok = mbedtls_aes_setkey_dec(&aes, key, 128) == 0 &&
              mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_DECRYPT, m, v, in, out) == 0;
    mbedtls_aes_free(&aes);
    return ok ? efUnpad(out, m) : 0;
}

#endif // PLUGIN_ECOFLOW
