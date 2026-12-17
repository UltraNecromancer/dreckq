// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/*
 * securechan.h — a TLS-like secure channel for the switch<->issuer links.
 * ---------------------------------------------------------------------------
 * Models what TLS gives you on the transport: a handshake that establishes a
 * fresh session key, then a record layer that encrypts + authenticates every
 * message. An eavesdropper sees only ciphertext; tampering breaks the MAC.
 *
 * This is a LAB MODEL of the TLS record protection built on our own AES — it is
 * NOT TLS and must never be used for anything real (production uses TLS 1.2/1.3
 * via a vetted library, with certificates and forward secrecy). It exists to
 * show *where* transport security sits and what it does.
 */
#ifndef SECURECHAN_H
#define SECURECHAN_H
#include <string>
#include <cstdint>

namespace securechan {
    /* Handshake over an established socket -> a shared 16-byte session key. */
    bool handshakeClient(int fd, uint8_t sk[16]);
    bool handshakeServer(int fd, uint8_t sk[16]);

    /* Encrypted + authenticated record send/recv (fails closed on tamper). */
    bool sendSecure(int fd, const uint8_t sk[16], const std::string& plaintext);
    bool recvSecure(int fd, const uint8_t sk[16], std::string& plaintext);
}

#endif /* SECURECHAN_H */
