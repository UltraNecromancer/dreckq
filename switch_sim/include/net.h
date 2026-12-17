// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/*
 * net.h — minimal TCP helpers with 2-byte length framing.
 * ---------------------------------------------------------------------------
 * Real ISO 8583 links run over TCP with a length header so the receiver knows
 * where each message ends. We use a 2-byte big-endian length prefix (the common
 * convention). POSIX sockets; on Windows this needs Winsock (see README).
 *
 * Closed-loop only: these connect to 127.0.0.1 between the simulators in this
 * repo. Nothing here reaches or is reachable from a real terminal or network.
 */
#ifndef NET_H
#define NET_H
#include <string>

int  tcp_listen(int port);                 /* returns listening fd, or -1 */
int  tcp_accept(int listen_fd);            /* blocks; returns conn fd, or -1 */
int  tcp_connect(const char* host, int port); /* returns conn fd, or -1 */
void tcp_close(int fd);

/* Send/recv one length-framed message. Return true on success. */
bool send_framed(int fd, const std::string& payload);
bool recv_framed(int fd, std::string& out);

/* Raw byte I/O (used by the WebSocket layer, which has its own framing). */
bool net_read_exact(int fd, char* buf, unsigned long n);
bool net_write_all(int fd, const char* buf, unsigned long n);

#endif /* NET_H */
