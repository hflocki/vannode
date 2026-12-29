// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// Portions from lollokara/ESP32-Ecoflow-BLE (GPL-3.0) - ECDH on secp160r1 with mbedTLS.
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Crypto of the EcoFlow handshake (ESP32 only, mbedTLS):
//   1. ECDH on secp160r1: shared secret (20 bytes) -> AES key = first 16 bytes,
//      IV = MD5(shared secret)
//   2. session key = MD5(key material) (ecoflow_proto.h: efSessionKeyMaterial), same IV
//   AES-128-CBC with PKCS#7 padding, the IV is the same for every frame.
#ifndef ECOFLOW_CRYPTO_H
#define ECOFLOW_CRYPTO_H

#include <stdint.h>
#include <stddef.h>
#include "mbedtls/ecp.h"
#include "mbedtls/bignum.h"

class EfCrypto {
public:
    EfCrypto();
    ~EfCrypto();

    // New key pair; pub receives the raw public key (X | Y, 40 bytes)
    bool generate(uint8_t pub[40]);
    // Shared secret from the device's raw public key (X | Y); sets key and IV
    bool shared(const uint8_t* peer, size_t n);
    // Session key from the 32 bytes of key material (keeps the IV)
    void session(const uint8_t material[32]);
    // Encryption type 1: key = MD5(serial), IV = MD5(serial reversed)
    void fromSerial(const char* sn);

    // AES-128-CBC with PKCS#7: returns the output length, 0 on error
    size_t encrypt(const uint8_t* in, size_t n, uint8_t* out, size_t max);
    // Decrypts whole blocks (trailing bytes are ignored) and removes the padding
    size_t decrypt(const uint8_t* in, size_t n, uint8_t* out, size_t max);

    static void md5(const uint8_t* d, size_t n, uint8_t out[16]);

private:
    bool ready = false;
    mbedtls_ecp_group grp;
    mbedtls_mpi d;
    mbedtls_ecp_point q;
    uint8_t key[16] = {0};
    uint8_t iv[16] = {0};
};

#endif // ECOFLOW_CRYPTO_H
