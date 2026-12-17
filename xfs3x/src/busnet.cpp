/* busnet.cpp — tiny newline-delimited TCP (see busnet.h). */
#include "busnet.h"
#include <cstring>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #pragma comment(lib, "ws2_32.lib")
  typedef int socklen_t;
  static void netInit() { static bool done = false; if (!done) { WSADATA w; WSAStartup(MAKEWORD(2,2), &w); done = true; } }
  #define CLOSESOCK closesocket
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <netinet/tcp.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  static void netInit() {}
  #define CLOSESOCK ::close
#endif

namespace busnet {

int listenOn(int port) {
    netInit();
    int fd = (int)::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int yes = 1; ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
    sockaddr_in a; std::memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons((unsigned short)port);
    if (::bind(fd, (sockaddr*)&a, sizeof(a)) < 0) { CLOSESOCK(fd); return -1; }
    if (::listen(fd, 8) < 0) { CLOSESOCK(fd); return -1; }
    return fd;
}

int acceptOne(int lfd) { return (int)::accept(lfd, 0, 0); }

int connectTo(const char* host, int port) {
    netInit();
    int fd = (int)::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    sockaddr_in a; std::memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port);
    if (::inet_pton(AF_INET, host, &a.sin_addr) <= 0) { CLOSESOCK(fd); return -1; }
    if (::connect(fd, (sockaddr*)&a, sizeof(a)) < 0) { CLOSESOCK(fd); return -1; }
    int one = 1; ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one));
    return fd;
}

bool sendLine(int fd, const std::string& line) {
    std::string s = line; s += '\n';
    size_t off = 0;
    while (off < s.size()) {
        int n = (int)::send(fd, s.data() + off, (int)(s.size() - off), 0);
        if (n <= 0) return false;
        off += (size_t)n;
    }
    return true;
}

bool recvLine(int fd, std::string& line) {
    line.clear();
    char c;
    while (true) {
        int n = (int)::recv(fd, &c, 1, 0);
        if (n <= 0) return false;
        if (c == '\n') return true;
        if (c != '\r') line += c;
    }
}

void closeFd(int fd) { if (fd >= 0) CLOSESOCK(fd); }

}  /* namespace busnet */
