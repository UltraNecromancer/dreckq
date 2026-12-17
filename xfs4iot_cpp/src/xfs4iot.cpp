// free signals: https://194-242-56-10.sslip.io/m/gh
/* xfs4iot.cpp — XFS4IoT message builders + tiny JSON extractor (see xfs4iot.h). */
#include "xfs4iot.h"
#include <cstdlib>
#include <string>

namespace {
std::string hdr(const std::string& type, const std::string& name, long rid, const std::string& extra = "") {
    std::string h = "{\"type\":\"" + type + "\"";
    if (!name.empty()) h += ",\"name\":\"" + name + "\"";
    h += ",\"requestId\":" + std::to_string(rid) + ",\"version\":\"3.0\"" + extra + "}";
    return h;
}
}

namespace x4 {

std::string command(const std::string& name, long rid, const std::string& payload) {
    return "{\"header\":" + hdr("command", name, rid) + ",\"payload\":" + payload + "}";
}
std::string acknowledge(const std::string& name, long rid) {
    return "{\"header\":" + hdr("acknowledge", name, rid) + ",\"payload\":{\"status\":\"ok\"}}";
}
std::string event(const std::string& name, long rid, const std::string& payload) {
    return "{\"header\":" + hdr("event", name, rid) + ",\"payload\":" + payload + "}";
}
std::string completion(const std::string& name, long rid, const std::string& code, const std::string& payload) {
    return "{\"header\":" + hdr("completion", name, rid, ",\"completionCode\":\"" + code + "\"") +
           ",\"payload\":" + payload + "}";
}

std::string jStr(const std::string& s, const std::string& key) {
    std::string pat = "\"" + key + "\"";
    size_t p = s.find(pat); if (p == std::string::npos) return "";
    p = s.find(':', p + pat.size()); if (p == std::string::npos) return "";
    p = s.find('"', p); if (p == std::string::npos) return "";
    size_t e = s.find('"', p + 1); if (e == std::string::npos) return "";
    return s.substr(p + 1, e - (p + 1));
}
long jNum(const std::string& s, const std::string& key) {
    std::string pat = "\"" + key + "\"";
    size_t p = s.find(pat); if (p == std::string::npos) return 0;
    p = s.find(':', p + pat.size()); if (p == std::string::npos) return 0;
    ++p; while (p < s.size() && (s[p] == ' ' || s[p] == '"')) ++p;
    return std::strtol(s.c_str() + p, 0, 10);
}

std::string type(const std::string& m)           { return jStr(m, "type"); }
std::string name(const std::string& m)           { return jStr(m, "name"); }
long        requestId(const std::string& m)      { return jNum(m, "requestId"); }
std::string completionCode(const std::string& m) { return jStr(m, "completionCode"); }

} /* namespace x4 */
