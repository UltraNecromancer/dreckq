// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * labconf.h — tiny INI-style config reader for the lab (xfs_devices.conf).
 * Supports [sections], key=value, repeated keys (getAll), and # / ; comments.
 */
#ifndef LABCONF_H
#define LABCONF_H
#include <string>
#include <vector>

namespace labconf {
    void load();   /* idempotent; searches conf/ under CWD, ../, xfs3x/ */
    bool loaded();
    std::string get(const std::string& section, const std::string& key,
                    const std::string& def = "");
    bool getBool(const std::string& section, const std::string& key, bool def);
    std::vector<std::string> getAll(const std::string& section, const std::string& key);
}

#endif /* LABCONF_H */
