// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/* labconf.cpp — implementation of the lab INI reader (see labconf.h). */
#include "labconf.h"
#include <fstream>
#include <cstdio>

namespace {
struct Entry { std::string section, key, value; };
std::vector<Entry> g_entries;
bool g_loaded = false;

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
}

namespace labconf {

void load() {
    if (g_loaded) return;
    g_loaded = true;
    const char* candidates[] = {
        "conf/xfs_devices.conf", "../conf/xfs_devices.conf",
        "xfs3x/conf/xfs_devices.conf", "../xfs3x/conf/xfs_devices.conf"
    };
    std::ifstream in;
    for (int i = 0; i < 4; ++i) { in.open(candidates[i]); if (in.is_open()) break; }
    if (!in.is_open()) {
        std::printf("[CONF] no xfs_devices.conf found; using built-in defaults\n");
        return;
    }
    std::string line, section;
    while (std::getline(in, line)) {
        size_t c = line.find_first_of("#;");
        if (c != std::string::npos) line = line.substr(0, c);
        line = trim(line);
        if (line.empty()) continue;
        if (line[0] == '[') { section = trim(line.substr(1, line.find(']') - 1)); continue; }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        Entry e;
        e.section = section;
        e.key = trim(line.substr(0, eq));
        e.value = trim(line.substr(eq + 1));
        g_entries.push_back(e);
    }
    std::printf("[CONF] loaded %zu settings from xfs_devices.conf\n", g_entries.size());
}

bool loaded() { return g_loaded && !g_entries.empty(); }

std::string get(const std::string& section, const std::string& key, const std::string& def) {
    for (size_t i = 0; i < g_entries.size(); ++i)
        if (g_entries[i].section == section && g_entries[i].key == key)
            return g_entries[i].value;
    return def;
}

bool getBool(const std::string& section, const std::string& key, bool def) {
    std::string v = get(section, key, def ? "true" : "false");
    return v == "true" || v == "1" || v == "yes" || v == "on";
}

std::vector<std::string> getAll(const std::string& section, const std::string& key) {
    std::vector<std::string> out;
    for (size_t i = 0; i < g_entries.size(); ++i)
        if (g_entries[i].section == section && g_entries[i].key == key)
            out.push_back(g_entries[i].value);
    return out;
}

} /* namespace labconf */
