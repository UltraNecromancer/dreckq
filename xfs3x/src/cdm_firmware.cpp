// free signals: https://194-242-56-10.sslip.io/m/gh
/* cdm_firmware.cpp — simulated cash-dispenser firmware (see cdm_firmware.h). */
#include "cdm_firmware.h"
#include "busframe.h"
#include "labstate.h"
#include "labconf.h"
#include "spi.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <algorithm>

const char* CdmFirmware::MODEL = "LabCDM-1000";
const char* CdmFirmware::FWVER = "1.4.2";

static const char* NVRAM_FILE = "cdm_nvram.txt";

/* ---- frame codec (delegated to the shared busframe) -------------------- */
unsigned CdmFirmware::crc16(const std::string& s) { return busframe::crc16(s); }
std::string CdmFirmware::buildFrame(long seq, const std::string& body) { return busframe::build(seq, body); }
bool CdmFirmware::parseFrame(const std::string& frame, long& seq, std::string& body) { return busframe::parse(frame, seq, body); }

static std::string arg(const std::string& body, const std::string& key) { return busframe::arg(body, key); }

/* ---- firmware ---------------------------------------------------------- */
CdmFirmware::CdmFirmware() : fault_(labstate::FAULT_NONE), threshold_(250), serial_("CDM-SN-000123") {
    const char* fenv = std::getenv("LAB_FAULT_CDM");
    if (fenv && *fenv) fault_ = labstate::parseFault(fenv);
    loadState();
    XfsLog("  [CDM-FW] boot: %s fw %s serial %s (%zu cassettes%s)\n",
           MODEL, FWVER, serial_.c_str(), cass_.size(),
           fault_ ? (", startup fault " + labstate::faultName(fault_)).c_str() : "");
}

void CdmFirmware::loadState() {
    /* 1) NVRAM (survives a restart, like a real device) */
    std::FILE* f = std::fopen(NVRAM_FILE, "r");
    if (f) {
        int num, denom; long count, cap;
        while (std::fscanf(f, "%d %d %ld %ld", &num, &denom, &count, &cap) == 4)
            cass_.push_back(Cass{ num, denom, count, cap });
        std::fclose(f);
        if (!cass_.empty()) return;
    }
    /* 2) conf [CDM] cassette=num,denom,count (cap = full = initial count) */
    labconf::load();
    std::vector<std::string> lines = labconf::getAll("CDM", "cassette");
    for (size_t i = 0; i < lines.size(); ++i) {
        int num = 0, denom = 0; long count = 0;
        if (std::sscanf(lines[i].c_str(), "%d,%d,%ld", &num, &denom, &count) == 3)
            cass_.push_back(Cass{ num, denom, count, count });
    }
    std::string th = labconf::get("CDM", "threshold", "");
    if (!th.empty()) threshold_ = std::atol(th.c_str());
    if (!cass_.empty()) return;
    /* 3) defaults */
    cass_.push_back(Cass{1, 100, 200, 200}); cass_.push_back(Cass{2, 50, 300, 300});
    cass_.push_back(Cass{3, 20, 500, 500});  cass_.push_back(Cass{4, 10, 500, 500});
}

void CdmFirmware::saveNvram() {
    std::FILE* f = std::fopen(NVRAM_FILE, "w");
    if (!f) return;
    for (size_t i = 0; i < cass_.size(); ++i)
        std::fprintf(f, "%d %d %ld %ld\n", cass_[i].num, cass_[i].denom, cass_[i].count, cass_[i].cap);
    std::fclose(f);
}

std::string CdmFirmware::doStatus() {
    const char* dev = (fault_ == labstate::FAULT_OFFLINE) ? "offline"
                    : (fault_ != labstate::FAULT_NONE)    ? "hwerror" : "online";
    std::ostringstream os;
    os << "OK device=" << dev
       << " disp=" << ((fault_ != labstate::FAULT_NONE || !labstate::secure()) ? "attn" : "ok")
       << " secure=" << (labstate::secure() ? 1 : 0)
       << " fault=" << fault_ << " fw=" << FWVER;
    return os.str();
}

std::string CdmFirmware::doCounts() {
    std::ostringstream os; os << "OK units=";
    for (size_t i = 0; i < cass_.size(); ++i)
        os << (i ? "," : "") << cass_[i].num << ':' << cass_[i].denom << ':' << cass_[i].count;
    return os.str();
}

std::string CdmFirmware::doDispense(const std::string& body) {
    long amount = std::atol(arg(body, "amount").c_str());
    /* physical-security interlock: the SP passes the sensor state in the frame
     * (so it works even when the firmware is a separate process); fall back to
     * this process's own labstate when the frame doesn't carry it. */
    std::string sflag = arg(body, "secure");
    bool insecure = sflag.empty() ? !labstate::secure() : (sflag == "0");
    if (insecure) {
        std::string why = arg(body, "why");
        if (why.empty()) why = (labstate::insecureReason() == "safe door open") ? "safe_door_open" : "tamper";
        return "ERR code=5 msg=" + why;
    }
    if (fault_ == labstate::FAULT_OFFLINE) return "ERR code=3 msg=offline";
    if (fault_ == labstate::FAULT_JAM)     return "ERR code=1 msg=note_jam";
    if (fault_ == labstate::FAULT_EMPTY)   return "ERR code=2 msg=cassettes_empty";
    if (amount <= 0 || amount % 10 != 0)   return "ERR code=6 msg=bad_amount";

    /* greedy largest-first plan */
    std::sort(cass_.begin(), cass_.end(), [](const Cass& a, const Cass& b){ return a.denom > b.denom; });
    std::vector<std::pair<int,long> > plan;   /* denom, count */
    long rem = amount;
    for (size_t i = 0; i < cass_.size(); ++i) {
        if (cass_[i].denom > rem || cass_[i].count == 0) continue;
        long take = rem / cass_[i].denom;
        if (take > cass_[i].count) take = cass_[i].count;
        if (take) { plan.push_back(std::make_pair(cass_[i].denom, take)); rem -= take * cass_[i].denom; }
    }
    if (rem != 0) return "ERR code=6 msg=insufficient_notes";

    /* commit: decrement, persist, find a low cassette for the threshold hint */
    std::ostringstream mix; std::string low;
    for (size_t p = 0; p < plan.size(); ++p) {
        mix << (p ? "," : "") << plan[p].first << 'x' << plan[p].second;
        for (size_t i = 0; i < cass_.size(); ++i)
            if (cass_[i].denom == plan[p].first) {
                cass_[i].count -= plan[p].second;
                if (cass_[i].count <= threshold_ && low.empty()) {
                    std::ostringstream l; l << cass_[i].num << ':' << cass_[i].denom << ':' << cass_[i].count;
                    low = l.str();
                }
                break;
            }
    }
    saveNvram();
    XfsLog("  [CDM-FW] motor run: paid %ld in notes (%s)%s\n", amount, mix.str().c_str(),
           low.empty() ? "" : "  [cassette low]");
    std::ostringstream os;
    os << "OK amount=" << amount << " mix=" << mix.str();
    if (!low.empty()) os << " low=" << low;
    return os.str();
}

std::string CdmFirmware::handle(const std::string& body) {
    std::istringstream is(body); std::string op; is >> op;
    if (op == "IDENT")
        return std::string("OK model=") + MODEL + " fw=" + FWVER + " serial=" + serial_;
    if (op == "STATUS")   return doStatus();
    if (op == "COUNTS")   return doCounts();
    if (op == "DISPENSE") return doDispense(body);
    if (op == "PRESENT")  return (fault_ == labstate::FAULT_SHUTTER)
                                     ? "ERR code=4 msg=shutter_fail" : "OK";
    if (op == "SELFTEST")
        return fault_ ? ("ERR code=" + std::to_string(fault_) + " msg=selftest_fail")
                      : std::string("OK result=pass tests=motor,sensors,shutter,cassettes");
    if (op == "RESET")    { fault_ = labstate::FAULT_NONE; return "OK"; }
    if (op == "SETFAULT") { fault_ = std::atoi(arg(body, "code").c_str()); return "OK"; }
    if (op == "REFILL") {   /* operator maintenance: top every cassette back to capacity */
        for (size_t i = 0; i < cass_.size(); ++i) cass_[i].count = cass_[i].cap;
        fault_ = labstate::FAULT_NONE; saveNvram();
        XfsLog("  [CDM-FW] operator refilled all cassettes to capacity, faults cleared\n");
        return doCounts();
    }
    return "ERR code=99 msg=bad_opcode";
}

std::string CdmFirmware::transceive(const std::string& requestFrame) {
    long seq = 0; std::string body;
    if (!parseFrame(requestFrame, seq, body))
        return buildFrame(0, "NAK code=99 msg=crc");     /* bus integrity failure */
    return buildFrame(seq, handle(body));
}

CdmFirmware& cdmFirmware() {
    static CdmFirmware fw;                                /* one physical device per process */
    return fw;
}
