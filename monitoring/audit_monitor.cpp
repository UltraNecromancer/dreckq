/*
 * audit_monitor.cpp — native C++ detection monitor over the switch audit log.
 * (Replaces detect.py.) Reads audit.log, prints a dashboard + anomaly alerts.
 *
 * audit line: epoch,terminal,pan4,amount_cents,result,code,stan,rrn,stip
 * Usage: audit_monitor [path-to-audit.log]   (default ./audit.log)
 */
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <algorithm>

struct Row { long t; std::string term, pan4; long amt; std::string result, code, stan, rrn; bool stip; };

static const char* rcText(const std::string& c) {
    if (c == "00") return "approved";       if (c == "14") return "invalid card";
    if (c == "51") return "insufficient";   if (c == "55") return "incorrect PIN";
    if (c == "12") return "invalid txn";    if (c == "A1") return "MAC FAILURE";
    if (c == "N7") return "stand-in limit"; if (c == "91") return "issuer down";
    return "declined";
}

int main(int argc, char** argv) {
    std::string path = (argc > 1) ? argv[1] : "audit.log";
    std::ifstream in(path.c_str());
    if (!in.is_open()) { std::printf("[monitor] no audit log at %s\n", path.c_str()); return 1; }

    std::vector<Row> rows;
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> f; std::stringstream ss(line); std::string tok;
        while (std::getline(ss, tok, ',')) f.push_back(tok);
        if (f.size() != 9) continue;
        Row r; r.t = std::atol(f[0].c_str()); r.term = f[1]; r.pan4 = f[2]; r.amt = std::atol(f[3].c_str());
        r.result = f[4]; r.code = f[5]; r.stan = f[6]; r.rrn = f[7]; r.stip = (f[8] == "1");
        rows.push_back(r);
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b){ return a.t < b.t; });

    /* split auth attempts from completion/reversal advices */
    std::vector<Row> auth, advices;
    for (size_t i = 0; i < rows.size(); ++i)
        ((rows[i].result == "APPROVED" || rows[i].result == "DECLINED") ? auth : advices).push_back(rows[i]);

    long approved = 0, dispensed = 0, stip = 0;
    std::map<std::string, int> codeCount, termCount;
    for (size_t i = 0; i < auth.size(); ++i) {
        if (auth[i].result == "APPROVED") { approved++; dispensed += auth[i].amt; if (auth[i].stip) stip++; }
        codeCount[auth[i].code]++; termCount[auth[i].term]++;
    }

    std::printf("================================================================\n");
    std::printf("  AUDIT DASHBOARD — %zu lines (%zu auth, %zu advices)\n", rows.size(), auth.size(), advices.size());
    std::printf("================================================================\n");
    std::printf("  approved       : %ld   dispensed $%ld.%02ld\n", approved, dispensed / 100, dispensed % 100);
    std::printf("  declined       : %zu\n", auth.size() - (size_t)approved);
    std::printf("  stand-in (STIP): %ld\n", stip);
    std::printf("  advices        : %zu\n", advices.size());
    std::printf("  by response code (auth):\n");
    for (std::map<std::string,int>::iterator it = codeCount.begin(); it != codeCount.end(); ++it)
        std::printf("      %-3s %-16s %d\n", it->first.c_str(), rcText(it->first), it->second);

    std::printf("\n================================================================\n");
    std::printf("  ALERTS\n================================================================\n");
    std::vector<std::string> alerts;

    /* 1) PIN guessing: >=3 consecutive wrong-PIN (55) per card (reset on success) */
    std::map<std::string, int> fails;
    for (size_t i = 0; i < auth.size(); ++i) {
        std::string key = auth[i].term + "/" + auth[i].pan4;
        if (auth[i].code == "55") { if (++fails[key] >= 3)
            alerts.push_back("[!!] HIGH  possible PIN guessing: " + std::to_string(fails[key]) +
                             " wrong-PIN on ..." + auth[i].pan4 + " at " + auth[i].term); }
        else if (auth[i].code == "00") fails[key] = 0;
    }
    /* 2) MAC failures */
    for (size_t i = 0; i < auth.size(); ++i)
        if (auth[i].code == "A1")
            alerts.push_back("[!!] HIGH  MAC FAILURE (tamper/key) stan=" + auth[i].stan + " at " + auth[i].term);
    /* 3) stand-in exposure */
    if (stip) alerts.push_back("[! ] MED   " + std::to_string(stip) + " stand-in approval(s) — unreconciled issuer exposure");
    /* 4) large approved withdrawals (>= $200) */
    for (size_t i = 0; i < auth.size(); ++i)
        if (auth[i].result == "APPROVED" && auth[i].amt >= 20000)
            alerts.push_back("[ ~] LOW   large withdrawal $" + std::to_string(auth[i].amt / 100) +
                             " on ..." + auth[i].pan4 + " at " + auth[i].term);

    if (alerts.empty()) std::printf("  (none)\n");
    else { std::sort(alerts.begin(), alerts.end()); for (size_t i = 0; i < alerts.size(); ++i) std::printf("  %s\n", alerts[i].c_str()); }
    return 0;
}
