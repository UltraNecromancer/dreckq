// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/*
 * ws.h — a minimal WebSocket (RFC 6455) layer for the XFS4IoT port.
 * Handshake (SHA-1 + base64) + text-frame send/recv (with client masking).
 * Built on the lab's raw socket I/O (net.h). Loopback-only, like the rest.
 */
#ifndef WS_H
#define WS_H
#include <string>

namespace ws {
    /* server: read the HTTP upgrade, reply 101; returns the request path ("" on fail). */
    std::string acceptHandshake(int fd);
    /* client: send the GET upgrade for `path`, read the 101; true on success. */
    bool connectHandshake(int fd, const std::string& host, const std::string& path);
    /* one text message. mask=true for client->server frames (per RFC 6455). */
    bool sendText(int fd, const std::string& msg, bool mask);
    bool recvText(int fd, std::string& msg);
}

#endif /* WS_H */
