// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/*
 * issuer.cpp — a card issuer / authorization host (the "back end" of the switch)
 * ---------------------------------------------------------------------------
 * Listens for ISO 8583 0200 authorization requests, decides approve/decline
 * against a tiny in-memory card database, and replies with an 0210. This is the
 * component a real acquirer switch routes to over the card network.
 *
 * Decline logic (ISO 8583 field 39 response codes):
 *   00  approved            14  invalid card         51  insufficient funds
 *   55  incorrect PIN       91  issuer inoperative
 *
 * PIN verification is intentionally STUBBED: on a real issuer the encrypted PIN
 * block is verified inside an HSM (PVV/offset), never in application code and
 * never against a stored clear PIN. Here we only check the block is present and
 * not the reserved "bad" sentinel — enough to show the decision point.
 *
 * Test cards (fake PANs, published test ranges):
 *   4000000000000000  balance $500.00
 *   4000000000000101  balance $30.00   (to demo insufficient funds)
 *
 * Closed-loop only. Not a real host; not connected to any network.
 */
#include "iso8583.h"
#include "net.h"
#include "hsm.h"
#include "emv.h"
#include "hostlog.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>
#include <cstdint>
#include <map>
#include <string>
#include <fstream>

struct Account { long balanceCents; const char* label; std::string pvv; };
static std::map<std::string, Account> g_cards;

static std::string g_bank = "BANK-A";
static void seed(const std::string& profile) {
    if (profile == "B") {
        g_bank = "BANK-B";
        g_cards["5100000000000000"] = Account{ 100000, "BANK-B checking", "" };
        g_cards["5100000000000042"] = Account{   5000, "BANK-B low",      "" };
    } else {
        g_bank = "BANK-A";
        g_cards["4000000000000000"] = Account{  50000, "BANK-A checking", "" };
        g_cards["4000000000000101"] = Account{   3000, "BANK-A low",      "" };
    }
    /* card personalization: store the PIN Verification Value for PIN 1234. */
    for (std::map<std::string, Account>::iterator it = g_cards.begin(); it != g_cards.end(); ++it)
        it->second.pvv = hsm::computePvv(it->first, "1234");
}

/* True iff s is exactly 32 hex chars (a well-formed AES PIN block). */
static bool isHex32(const std::string& s) {
    if (s.size() != 32) return false;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        bool hex = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
        if (!hex) return false;
    }
    return true;
}

/* MAC helpers (issuer shares ZAK with the switch). */
static void macSign(IsoMessage& m) { m.unset(64); m.set(64, hsm::macGenerate(m.pack())); }
static bool macCheck(IsoMessage& m) {
    if (!m.has(64)) return false;
    std::string mac = m.get(64); m.unset(64);
    return hsm::macVerify(m.pack(), mac);
}

/* ---- persistence: balances + an in-doubt transaction journal --------------
 * The issuer debits on authorization and marks the transaction IN-DOUBT until a
 * completion advice (0220) confirms the ATM dispensed, or a reversal (0400)
 * credits it back. On restart, any transaction still IN-DOUBT (the ATM crashed
 * between auth and confirmation) is AUTO-REVERSED — money must not be lost if the
 * cash was never confirmed dispensed. This is the reliability heart of a host. */
struct JrnlEntry { std::string pan; long amount; std::string state; };  /* INDOUBT/COMPLETED/REVERSED */
static std::map<std::string, JrnlEntry> g_journal;   /* key = RRN */
static std::string g_dbFile, g_jrnlFile;

static void saveDb() {
    std::ofstream o(g_dbFile.c_str());
    for (std::map<std::string, Account>::iterator it = g_cards.begin(); it != g_cards.end(); ++it)
        o << it->first << " " << it->second.balanceCents << " " << it->second.pvv << "\n";
}
static void loadDb() {
    std::ifstream in(g_dbFile.c_str());
    std::string pan, pvv; long bal;
    while (in >> pan >> bal >> pvv) {              /* balance + PVV (PIN change persists) */
        std::map<std::string, Account>::iterator it = g_cards.find(pan);
        if (it != g_cards.end()) { it->second.balanceCents = bal; it->second.pvv = pvv; }
    }
}
static void saveJournal() {
    std::ofstream o(g_jrnlFile.c_str());
    for (std::map<std::string, JrnlEntry>::iterator it = g_journal.begin(); it != g_journal.end(); ++it)
        o << it->first << " " << it->second.pan << " " << it->second.amount << " " << it->second.state << "\n";
}
static void loadJournal() {
    std::ifstream in(g_jrnlFile.c_str());
    std::string rrn, pan, state; long amt;
    while (in >> rrn >> pan >> amt >> state) { JrnlEntry e; e.pan = pan; e.amount = amt; e.state = state; g_journal[rrn] = e; }
}
static void reconcileOnStartup() {
    int reversed = 0;
    for (std::map<std::string, JrnlEntry>::iterator it = g_journal.begin(); it != g_journal.end(); ++it) {
        if (it->second.state == "INDOUBT") {
            std::map<std::string, Account>::iterator c = g_cards.find(it->second.pan);
            if (c != g_cards.end()) c->second.balanceCents += it->second.amount;   /* credit back */
            it->second.state = "REVERSED";
            reversed++;
            HostLog("[ISSUER] startup reconcile: AUTO-REVERSED unresolved RRN=%s ($%ld.%02ld)\n",
                        it->first.c_str(), it->second.amount / 100, it->second.amount % 100);
        }
    }
    if (reversed) { saveDb(); saveJournal(); }
    HostLog("[ISSUER] startup reconcile: %d unresolved transaction(s) reversed\n", reversed);
}

static std::string panFromTrack2(const std::string& t2) {
    std::string s = t2;
    if (!s.empty() && s[0] == ';') s = s.substr(1);
    size_t eq = s.find('=');
    return (eq == std::string::npos) ? s : s.substr(0, eq);
}

static std::string authId() {   /* 6-char authorization id */
    char b[16];
    std::snprintf(b, sizeof(b), "%06d", (int)(std::rand() % 1000000));
    return b;
}

/* Build a simplified ISO 8583 F54 "additional amounts" carrying the balance:
 * account(2) amountType(2) currency(3) sign(1='C') amount(12). */
static std::string balanceF54(long cents) {
    char b[64];
    std::snprintf(b, sizeof(b), "0201840C%012ld", cents);
    return b;
}

/* echo the elements a response mirrors back to the terminal */
static void echoInto(IsoMessage& resp, const IsoMessage& req) {
    const int f[] = {2, 3, 4, 11, 37, 41, 49};
    for (int i = 0; i < 7; ++i) if (req.has(f[i])) resp.set(f[i], req.get(f[i]));
}
/* card lookup + PIN verification. Returns "" if OK, else a decline code. */
static std::string checkCardAndPin(const IsoMessage& req, const std::string& pan,
                                   std::map<std::string, Account>::iterator& it) {
    it = g_cards.find(pan);
    if (it == g_cards.end()) return "14";                 /* unknown card       */
    if (!req.has(52)) return "55";                        /* no PIN presented   */
    if (isHex32(req.get(52)) && !hsm::verifyPin(req.get(52), pan, it->second.pvv))
        return "55";                                      /* PIN failed in HSM  */
    return "";
}

/* EMV online: if F55 (ICC data) is present, validate the card's ARQC and
 * return the ARPC (issuer authentication) in the response. The ARQC is a MAC
 * over the amount + UN, so a tampered amount makes this fail. Returns "" when
 * ok or when there is no chip data; "05" (do not honor) when the ARQC is bad. */
static std::string emvCheck(const IsoMessage& req, const std::string& pan, long amount, IsoMessage& resp) {
    if (!req.has(55)) return "";
    std::map<std::string, std::string> e;
    std::string s = req.get(55), key, val; bool inKey = true;
    for (size_t i = 0; i <= s.size(); ++i) {
        char c = (i < s.size()) ? s[i] : ';';
        if (c == '=') inKey = false;
        else if (c == ';') { if (!key.empty()) e[key] = val; key.clear(); val.clear(); inKey = true; }
        else (inKey ? key : val) += c;
    }
    if (!e.count("ARQC")) return "";
    uint16_t atc = (uint16_t)std::strtoul(e.count("ATC") ? e["ATC"].c_str() : "0", 0, 10);
    uint32_t un  = (uint32_t)std::strtoul(e.count("UN")  ? e["UN"].c_str()  : "0", 0, 10);
    std::vector<uint8_t> cdol1 = emv::buildCdol1(amount, un);
    std::string arpc;
    if (!emv::issuerValidate(pan, atc, e["ARQC"], cdol1, "3030", arpc)) {
        HostLog("[ISSUER] EMV: ARQC INVALID (card not authenticated / amount tampered) -> decline 05\n");
        return "05";
    }
    /* Issuer script (72): tell the card to reset its PIN-try counter — a real
     * post-authorization script the issuer piggybacks on the online response. */
    HostLog("[ISSUER] EMV: ARQC valid (ATC=%u) -> ARPC=%s + script 72 (reset PIN-try counter)\n",
            (unsigned)atc, arpc.c_str());
    resp.set(55, "ARPC=" + arpc + ";ARC=3030;script=72:reset_ptc");
    return "";
}

/* --- withdrawal (processing code 01) --- */
static IsoMessage withdrawal(const IsoMessage& req) {
    IsoMessage resp("0210"); echoInto(resp, req);
    std::string pan = req.has(2) ? req.get(2) : panFromTrack2(req.get(35));
    long amount = req.getNum(4);
    std::map<std::string, Account>::iterator it;
    std::string rc = checkCardAndPin(req, pan, it);
    if (rc.empty()) rc = emvCheck(req, pan, amount, resp);      /* EMV ARQC (chip) */
    if (rc.empty()) {
        if (amount <= 0) rc = "12";
        else if (it->second.balanceCents < amount) rc = "51";
        else {
            it->second.balanceCents -= amount; rc = "00";
            resp.set(38, authId()); resp.set(54, balanceF54(it->second.balanceCents));
            std::string rrn = req.get(37);
            if (!rrn.empty()) { JrnlEntry e; e.pan = pan; e.amount = amount; e.state = "INDOUBT"; g_journal[rrn] = e; }
            saveDb(); saveJournal();
        }
    }
    resp.set(39, rc); return resp;
}

/* --- balance inquiry (31): no money moves --- */
static IsoMessage balanceInquiry(const IsoMessage& req) {
    IsoMessage resp("0210"); echoInto(resp, req);
    std::string pan = req.has(2) ? req.get(2) : panFromTrack2(req.get(35));
    std::map<std::string, Account>::iterator it;
    std::string rc = checkCardAndPin(req, pan, it);
    if (rc.empty()) { rc = "00"; resp.set(54, balanceF54(it->second.balanceCents)); }
    resp.set(39, rc); return resp;
}

/* --- deposit (21): credit the account --- */
static IsoMessage deposit(const IsoMessage& req) {
    IsoMessage resp("0210"); echoInto(resp, req);
    std::string pan = req.has(2) ? req.get(2) : panFromTrack2(req.get(35));
    long amount = req.getNum(4);
    std::map<std::string, Account>::iterator it;
    std::string rc = checkCardAndPin(req, pan, it);
    if (rc.empty()) {
        if (amount <= 0) rc = "12";
        else { it->second.balanceCents += amount; rc = "00"; resp.set(54, balanceF54(it->second.balanceCents)); saveDb(); }
    }
    resp.set(39, rc); return resp;
}

/* --- transfer (40): debit F2 account, credit F103 account --- */
static IsoMessage transfer(const IsoMessage& req) {
    IsoMessage resp("0210"); echoInto(resp, req);
    std::string fromPan = req.get(2), toPan = req.get(103);
    long amount = req.getNum(4);
    std::map<std::string, Account>::iterator it;
    std::string rc = checkCardAndPin(req, fromPan, it);
    if (rc.empty()) {
        std::map<std::string, Account>::iterator to = g_cards.find(toPan);
        if (to == g_cards.end()) rc = "14";                /* invalid target account */
        else if (amount <= 0) rc = "12";
        else if (it->second.balanceCents < amount) rc = "51";
        else {
            it->second.balanceCents -= amount; to->second.balanceCents += amount;
            rc = "00"; resp.set(54, balanceF54(it->second.balanceCents)); saveDb();
        }
    }
    resp.set(39, rc); return resp;
}

/* --- PIN change (92): verify old PIN (F52), set new PVV from new block (F53) --- */
static IsoMessage pinChange(const IsoMessage& req) {
    IsoMessage resp("0210"); echoInto(resp, req);
    std::string pan = req.has(2) ? req.get(2) : panFromTrack2(req.get(35));
    std::map<std::string, Account>::iterator it;
    std::string rc = checkCardAndPin(req, pan, it);        /* verifies the OLD PIN */
    if (rc.empty()) {
        std::string newBlock = req.get(53);
        std::string newPvv = isHex32(newBlock) ? hsm::computePvvFromBlock(newBlock, pan) : "";
        if (newPvv.empty()) rc = "12";
        else { it->second.pvv = newPvv; rc = "00"; saveDb(); }   /* PIN change persists */
    }
    resp.set(39, rc); return resp;
}

/* --- issue card (99): create/personalize an account (admin/GUI) --- */
static IsoMessage issueCard(const IsoMessage& req) {
    IsoMessage resp("0210"); echoInto(resp, req);
    std::string pan = req.get(2);
    long balance = req.getNum(4);                          /* initial balance (cents) */
    std::string rc;
    std::string pvv = isHex32(req.get(52)) ? hsm::computePvvFromBlock(req.get(52), pan) : "";
    if (pan.empty() || pvv.empty()) {
        rc = "12";
    } else {
        Account a; a.balanceCents = balance; a.label = "issued"; a.pvv = pvv;
        g_cards[pan] = a;                                  /* create/replace the card */
        rc = "00";
        resp.set(54, balanceF54(balance));
        saveDb();
        HostLog("[ISSUER] card issued: %s  balance $%ld  (PVV set in HSM)\n",
                    pan.c_str(), balance / 100);
    }
    resp.set(39, rc); return resp;
}

/* --- cardless (QR/OTP): pre-staged withdrawals keyed by a one-time code ---- */
struct Staged { std::string pan; long amount; };
static std::map<std::string, Staged> g_staged;
static long g_otpSeq = 0;

/* STAGE (17): validate card + PIN, mint an OTP the customer redeems later (no card). */
static IsoMessage stageCardless(const IsoMessage& req) {
    IsoMessage resp("0210"); echoInto(resp, req);
    std::string pan = req.has(2) ? req.get(2) : "";
    long amount = req.getNum(4);
    std::map<std::string, Account>::iterator it;
    std::string rc = checkCardAndPin(req, pan, it);
    if (rc.empty()) {
        if (amount <= 0) rc = "12";
        else {
            char code[8]; std::snprintf(code, sizeof(code), "%06ld", 100000 + (g_otpSeq++ % 900000));
            g_staged[code] = Staged{ pan, amount };
            resp.set(48, code); rc = "00";
            HostLog("[ISSUER] cardless STAGE: %s pre-staged $%ld -> OTP %s\n", pan.c_str(), amount / 100, code);
        }
    }
    resp.set(39, rc); return resp;
}

/* CARDLESS (12): OTP in F48, no card present -> debit + approve, echo amount/PAN. */
static IsoMessage redeemCardless(const IsoMessage& req) {
    IsoMessage resp("0210"); echoInto(resp, req);
    std::string code = req.get(48);
    std::map<std::string, Staged>::iterator s = g_staged.find(code);
    std::string rc;
    if (s == g_staged.end()) rc = "12";                    /* unknown / already-used code */
    else {
        std::map<std::string, Account>::iterator it = g_cards.find(s->second.pan);
        if (it == g_cards.end()) rc = "14";
        else if (it->second.balanceCents < s->second.amount) rc = "51";
        else {
            it->second.balanceCents -= s->second.amount; rc = "00";
            resp.set(2, s->second.pan); resp.setNum(4, s->second.amount);
            resp.set(38, authId()); resp.set(54, balanceF54(it->second.balanceCents));
            HostLog("[ISSUER] cardless REDEEM: OTP %s -> %s $%ld approved\n", code.c_str(), s->second.pan.c_str(), s->second.amount / 100);
            g_staged.erase(s); saveDb();
        }
    }
    resp.set(39, rc); return resp;
}

/* dispatch by processing code (F3, first two digits) */
static IsoMessage authorize(const IsoMessage& req) {
    std::string pc = req.get(3).substr(0, 2);
    if (pc == "31") return balanceInquiry(req);
    if (pc == "21") return deposit(req);
    if (pc == "40") return transfer(req);
    if (pc == "92") return pinChange(req);
    if (pc == "99") return issueCard(req);
    if (pc == "17") return stageCardless(req);
    if (pc == "12") return redeemCardless(req);
    return withdrawal(req);                                /* "01" (default) */
}

/* Handle a 0400 reversal: the ATM approved+debited but could NOT dispense, so we
 * credit the amount back. This is the correctness heart of ATM switching — money
 * must never leave the account if the cash never left the machine. */
static IsoMessage reverse(const IsoMessage& req) {
    IsoMessage resp("0410");
    if (req.has(2))  resp.set(2, req.get(2));
    if (req.has(3))  resp.set(3, req.get(3));
    if (req.has(4))  resp.set(4, req.get(4));
    if (req.has(11)) resp.set(11, req.get(11));
    if (req.has(37)) resp.set(37, req.get(37));   /* original retrieval ref */

    std::string pan = req.has(2) ? req.get(2) : panFromTrack2(req.get(35));
    long amount = req.getNum(4);
    std::map<std::string, Account>::iterator it = g_cards.find(pan);
    if (it != g_cards.end() && amount > 0) {
        it->second.balanceCents += amount;        /* credit the reversal back */
        resp.set(39, "00");
        resp.set(54, balanceF54(it->second.balanceCents));
        std::map<std::string, JrnlEntry>::iterator j = g_journal.find(req.get(37));
        if (j != g_journal.end()) j->second.state = "REVERSED";
        saveDb(); saveJournal();
    } else {
        resp.set(39, "12");                       /* nothing to reverse */
    }
    return resp;
}

/* Network management (0800 -> 0810): sign-on / echo / key-change acknowledgements. */
static IsoMessage networkMgmt(const IsoMessage& req) {
    IsoMessage resp("0810");
    if (req.has(11)) resp.set(11, req.get(11));
    if (req.has(7))  resp.set(7,  req.get(7));
    if (req.has(70)) resp.set(70, req.get(70));      /* echo the info code */
    resp.set(39, "00");
    return resp;
}

/* 0220 -> 0230: completion advice. The ATM confirms the cash was dispensed, so
 * the in-doubt journal entry is resolved and a restart won't auto-reverse it. */
static IsoMessage completion(const IsoMessage& req) {
    IsoMessage resp("0230");
    if (req.has(11)) resp.set(11, req.get(11));
    if (req.has(37)) resp.set(37, req.get(37));
    std::map<std::string, JrnlEntry>::iterator j = g_journal.find(req.get(37));
    if (j != g_journal.end()) { j->second.state = "COMPLETED"; saveJournal(); resp.set(39, "00"); }
    else resp.set(39, "12");
    return resp;
}

static IsoMessage handleMessage(const IsoMessage& req) {
    if (req.mti() == "0800") return networkMgmt(req); /* network management */
    if (req.mti() == "0400") return reverse(req);     /* reversal advice    */
    if (req.mti() == "0220") return completion(req);  /* completion advice  */
    return authorize(req);                            /* 0200 auth request  */
}

int main(int argc, char** argv) {
    int port = (argc > 1) ? std::atoi(argv[1]) : 9100;
    std::string profile = (argc > 2) ? argv[2] : "A";
    std::srand((unsigned)std::time(0));
    seed(profile);
    HostLogOpen(("issuer_" + g_bank + ".log").c_str());   /* stdout + file */

    /* persistence: survive restarts; auto-reverse anything left in-doubt */
    g_dbFile   = (argc > 3) ? argv[3] : ("issuer_" + g_bank + ".db");
    g_jrnlFile = g_dbFile + ".jrnl";
    loadDb();
    loadJournal();
    reconcileOnStartup();

    int lfd = tcp_listen(port);
    if (lfd < 0) { std::fprintf(stderr, "[ISSUER] cannot listen on %d\n", port); return 1; }
    HostLog("[ISSUER] %s authorization host up on 127.0.0.1:%d\n", g_bank.c_str(), port);
    std::fflush(stdout);

    while (true) {
        int c = tcp_accept(lfd);
        if (c < 0) continue;
        std::string raw;
        while (recv_framed(c, raw)) {
            IsoMessage req = IsoMessage::parse(raw);
            bool macOk = macCheck(req);             /* verify + strip the request MAC */
            HostLog("[ISSUER] <- %s (MAC %s)\n%s",
                        req.mti() == "0400" ? "0400 reversal" : "0200 auth",
                        macOk ? "ok" : "BAD", req.dump().c_str());
            IsoMessage resp;
            if (!macOk) {                            /* tampered / unauthenticated -> reject */
                resp.setMti(req.mti() == "0400" ? "0410" : "0210");
                if (req.has(11)) resp.set(11, req.get(11));
                resp.set(39, "A1");
            } else {
                resp = handleMessage(req);
            }
            macSign(resp);                           /* MAC the response */
            HostLog("[ISSUER] -> %s F39=%s\n", resp.mti().c_str(), resp.get(39).c_str());
            std::fflush(stdout);
            if (!send_framed(c, resp.pack())) break;
        }
        tcp_close(c);
    }
    return 0;
}
