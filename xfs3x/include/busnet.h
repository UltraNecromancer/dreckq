// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/*
 * busnet.h — minimal newline-delimited TCP, for the SP<->firmware device bus.
 * Cross-platform (Winsock / POSIX). Text frames, one per line.
 */
#ifndef BUSNET_H
#define BUSNET_H
#include <string>

namespace busnet {
int  listenOn(int port);                 /* returns listen fd, or -1 */
int  acceptOne(int lfd);                  /* blocking accept -> conn fd, or -1 */
int  connectTo(const char* host, int p);  /* returns conn fd, or -1 */
bool sendLine(int fd, const std::string& line);   /* sends line + '\n' */
bool recvLine(int fd, std::string& line);          /* reads through '\n' (stripped) */
void closeFd(int fd);
}

#endif /* BUSNET_H */
