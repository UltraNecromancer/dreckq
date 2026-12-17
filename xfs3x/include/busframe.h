/*
 * busframe.h — the device-bus frame codec, shared by every firmware and SP.
 * Frame: "<seq> <BODY> *<crc16>"   (CRC-16/CCITT over everything before " *").
 */
#ifndef BUSFRAME_H
#define BUSFRAME_H
#include <string>

namespace busframe {
unsigned crc16(const std::string& s);
std::string build(long seq, const std::string& body);
bool parse(const std::string& frame, long& seq, std::string& body);   /* false on CRC fail */
std::string arg(const std::string& body, const std::string& key);     /* value of key= */
std::string op(const std::string& body);                              /* first token */
}

#endif /* BUSFRAME_H */
