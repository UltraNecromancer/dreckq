// free signals: https://194-242-56-10.sslip.io/m/gh
/* busframe.cpp — device-bus frame codec (see busframe.h). */
#include "busframe.h"
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace busframe {

unsigned crc16(const std::string& s) {
    unsigned crc = 0xFFFF;
    for (size_t i = 0; i < s.size(); ++i) {
        crc ^= (unsigned)(unsigned char)s[i] << 8;
        for (int b = 0; b < 8; ++b) crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) : (crc << 1);
    }
    return crc & 0xFFFF;
}

std::string build(long seq, const std::string& body) {
    std::ostringstream os; os << seq << ' ' << body;
    std::string pre = os.str();
    char c[8]; std::snprintf(c, sizeof(c), " *%04X", crc16(pre));
    return pre + c;
}

bool parse(const std::string& frame, long& seq, std::string& body) {
    size_t star = frame.rfind(" *");
    if (star == std::string::npos) return false;
    std::string pre = frame.substr(0, star);
    unsigned got = (unsigned)std::strtoul(frame.substr(star + 2).c_str(), 0, 16);
    if (got != crc16(pre)) return false;
    std::istringstream is(pre);
    is >> seq;
    std::getline(is, body);
    if (!body.empty() && body[0] == ' ') body.erase(0, 1);
    return true;
}

std::string arg(const std::string& body, const std::string& key) {
    std::istringstream is(body); std::string tok;
    while (is >> tok)
        if (tok.compare(0, key.size() + 1, key + "=") == 0) return tok.substr(key.size() + 1);
    return "";
}

std::string op(const std::string& body) { std::istringstream is(body); std::string t; is >> t; return t; }

}  /* namespace busframe */
