// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/*
 * hostlog.h — write host-side activity to stdout AND a log file, so the switch
 * and issuer keep a persistent record even if their console window closes.
 */
#ifndef HOSTLOG_H
#define HOSTLOG_H

void HostLogOpen(const char* filename);   /* call once at startup */
void HostLog(const char* fmt, ...);       /* printf-style; goes to stdout + the file */

#endif /* HOSTLOG_H */
