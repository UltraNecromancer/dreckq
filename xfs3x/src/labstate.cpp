// free signals: https://194-242-56-10.sslip.io/m/gh
/* labstate.cpp — thread-safe shared physical/fault state (see labstate.h). */
#include "labstate.h"
#include <map>
#include <mutex>
#include <cctype>

namespace {
std::mutex g_m;
bool g_cabinet = false, g_safe = false, g_tamper = false;
std::map<std::string, int> g_faults;
}

namespace labstate {

void setCabinet(bool o) { std::lock_guard<std::mutex> lk(g_m); g_cabinet = o; }
void setSafe(bool o)    { std::lock_guard<std::mutex> lk(g_m); g_safe = o; }
void setTamper(bool o)  { std::lock_guard<std::mutex> lk(g_m); g_tamper = o; }

bool secure() { std::lock_guard<std::mutex> lk(g_m); return !g_cabinet && !g_safe && !g_tamper; }

std::string insecureReason() {
    std::lock_guard<std::mutex> lk(g_m);
    if (g_tamper)  return "tamper active";
    if (g_safe)    return "safe door open";
    if (g_cabinet) return "cabinet open";
    return "";
}

void setFault(const std::string& dev, int f) { std::lock_guard<std::mutex> lk(g_m); g_faults[dev] = f; }
int  fault(const std::string& dev) {
    std::lock_guard<std::mutex> lk(g_m);
    std::map<std::string, int>::iterator it = g_faults.find(dev);
    return it == g_faults.end() ? FAULT_NONE : it->second;
}
void clearFaults() { std::lock_guard<std::mutex> lk(g_m); g_faults.clear(); }

std::string faultName(int f) {
    switch (f) {
        case FAULT_JAM:       return "JAM";
        case FAULT_EMPTY:     return "EMPTY";
        case FAULT_OFFLINE:   return "OFFLINE";
        case FAULT_SHUTTER:   return "SHUTTER";
        case FAULT_PAPER_OUT: return "PAPER_OUT";
        default:              return "NONE";
    }
}

int parseFault(const std::string& name) {
    std::string s;
    for (size_t i = 0; i < name.size(); ++i) s += (char)std::tolower((unsigned char)name[i]);
    if (s == "jam")                    return FAULT_JAM;
    if (s == "empty")                  return FAULT_EMPTY;
    if (s == "offline")                return FAULT_OFFLINE;
    if (s == "shutter")                return FAULT_SHUTTER;
    if (s == "paper" || s == "paperout" || s == "paper_out") return FAULT_PAPER_OUT;
    return FAULT_NONE;
}

}  /* namespace labstate */
