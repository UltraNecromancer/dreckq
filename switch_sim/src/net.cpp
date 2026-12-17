// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/* net.cpp — TCP helpers with 2-byte length framing. Cross-platform: POSIX
 * sockets on Linux/macOS, Winsock2 on Windows. Loopback-only by default;
 * WFS_BIND=0.0.0.0 opens it to the (isolated) network for docker. */
#include "net.h"

#include <cstring>
#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #pragma comment(lib, "ws2_32.lib")
  typedef SOCKET sock_t;
  #define CLOSESOCK closesocket
  static void netInit() { static bool done = false; if (!done) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); done = true; } }
#else
  #include <unistd.h>
  #include <arpa/inet.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <netinet/tcp.h>
  typedef int sock_t;
  #define CLOSESOCK close
  #ifndef INVALID_SOCKET
    #define INVALID_SOCKET (-1)
  #endif
  static void netInit() {}
#endif

int tcp_listen(int port) {
    netInit();
    sock_t fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET) return -1;
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
    sockaddr_in addr; std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    /* Loopback by default (closed-loop). WFS_BIND=0.0.0.0 only inside docker. */
    const char* bindAddr = std::getenv("WFS_BIND");
    if (bindAddr && *bindAddr) inet_pton(AF_INET, bindAddr, &addr.sin_addr);
    else                       addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((unsigned short)port);
    if (bind(fd, (sockaddr*)&addr, sizeof(addr)) != 0) { CLOSESOCK(fd); return -1; }
    if (listen(fd, 16) != 0) { CLOSESOCK(fd); return -1; }
    return (int)fd;
}

int tcp_accept(int listen_fd) {
    return (int)accept((sock_t)listen_fd, 0, 0);
}

int tcp_connect(const char* host, int port) {
    netInit();
    sock_t fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET) return -1;
    sockaddr_in addr; std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    if (inet_pton(AF_INET, host, &addr.sin_addr) <= 0) { CLOSESOCK(fd); return -1; }
    if (connect(fd, (sockaddr*)&addr, sizeof(addr)) != 0) { CLOSESOCK(fd); return -1; }
    int yes = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&yes, sizeof(yes));
    return (int)fd;
}

void tcp_close(int fd) { if (fd >= 0) CLOSESOCK((sock_t)fd); }

static bool read_n(int fd, char* buf, size_t n) {
    size_t got = 0;
    while (got < n) {
        int r = (int)recv((sock_t)fd, buf + got, (int)(n - got), 0);
        if (r <= 0) return false;
        got += (size_t)r;
    }
    return true;
}
static bool write_all(int fd, const char* buf, size_t n) {
    size_t sent = 0;
    while (sent < n) {
        int w = (int)send((sock_t)fd, buf + sent, (int)(n - sent), 0);
        if (w <= 0) return false;
        sent += (size_t)w;
    }
    return true;
}

bool send_framed(int fd, const std::string& payload) {
    if (payload.size() > 0xFFFF) return false;
    unsigned char hdr[2];
    hdr[0] = (unsigned char)((payload.size() >> 8) & 0xFF);
    hdr[1] = (unsigned char)(payload.size() & 0xFF);
    if (!write_all(fd, (const char*)hdr, 2)) return false;
    return write_all(fd, payload.data(), payload.size());
}

bool recv_framed(int fd, std::string& out) {
    unsigned char hdr[2];
    if (!read_n(fd, (char*)hdr, 2)) return false;
    size_t len = ((size_t)hdr[0] << 8) | hdr[1];
    out.resize(len);
    if (len == 0) return true;
    return read_n(fd, &out[0], len);
}

bool net_read_exact(int fd, char* buf, unsigned long n) { return read_n(fd, buf, (size_t)n); }
bool net_write_all(int fd, const char* buf, unsigned long n) { return write_all(fd, buf, (size_t)n); }
