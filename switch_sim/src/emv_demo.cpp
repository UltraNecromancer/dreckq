/*
 * emv_demo.cpp — walk a full EMV online chip transaction (card <-> terminal <-> issuer).
 *
 *   1. Application selection (candidate AIDs -> pick highest priority)
 *   2. Terminal builds CDOL1 transaction data
 *   3. Card: 1st GENERATE AC -> ATC + ARQC (proves the card is genuine)
 *   4. Online: issuer validates the ARQC, returns ARPC (proves the issuer is genuine)
 *   5. Card verifies ARPC (issuer authentication) -> TC = APPROVED
 *   6. Tamper test: change the amount after the ARQC -> issuer validation FAILS
 *
 * Real AES cryptograms; lab keys. Usage: emv_demo [amount] [pan]
 */
#include "emv.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

/* CDOL1 now lives in emv.cpp (emv::buildCdol1) so the terminal and the issuer
 * MAC exactly the same bytes; this thin wrapper keeps the demo readable. */
static std::vector<uint8_t> buildCdol1(long amountCents, int unpredictable) {
    return emv::buildCdol1(amountCents, (uint32_t)unpredictable);
}

int main(int argc, char** argv) {
    long amount = (argc > 1) ? std::atol(argv[1]) : 80;
    std::string pan = (argc > 2) ? argv[2] : "4000000000000000";
    long cents = amount * 100;

    std::printf("==============  EMV chip transaction  ==============\n");
    std::printf("  card ...%s   amount $%ld\n", pan.substr(pan.size() - 4).c_str(), amount);
    if (argc > 3 && std::string(argv[3]) == "3des") {
        emv::useTripleDes(true);              /* explicit arg overrides config */
        std::printf("  cipher: 3DES-EDE (real EMV, forced via arg)   DES known-answer test: %s\n",
                    emv::selfTest3des() ? "PASS" : "FAIL");
    } else {
        emv::loadConfig();                    /* honor emv.conf / LAB_EMV_3DES */
        std::printf("  cipher: from config (emv.conf 'cipher=aes|3des' or LAB_EMV_3DES=1)\n");
    }

    EmvCard card(pan);

    /* 1) application selection */
    std::printf("\n[1] SELECT: candidate AIDs:");
    std::vector<std::string> aids = card.aids();
    for (size_t i = 0; i < aids.size(); ++i) std::printf(" %s", aids[i].c_str());
    std::string aid = card.selectApplication();
    std::printf("\n    -> selected %s (%s)\n", aid.c_str(),
                aid == "A0000000031010" ? "Visa" : "other");

    /* 2) terminal CDOL1 */
    int un = 0x1A2B3C4D;                                 /* fixed UN for a reproducible demo */
    std::vector<uint8_t> cdol1 = buildCdol1(cents, un);
    std::printf("[2] CDOL1 built (%zu bytes: amount, currency, TVR, date, UN, AIP)\n", cdol1.size());

    /* 3) card generates the ARQC */
    uint16_t atc; std::string arqc;
    card.generateAC(cdol1, atc, arqc);
    std::printf("[3] GENERATE AC -> ATC=%u  ARQC=%s\n", (unsigned)atc, arqc.c_str());

    /* 4) online: the issuer validates the ARQC and returns the ARPC */
    std::string arpc;
    bool ok = emv::issuerValidate(pan, atc, arqc, cdol1, "3030" /*ARC=approve*/, arpc);
    std::printf("[4] ISSUER: ARQC %s", ok ? "VALID" : "INVALID");
    if (ok) std::printf(" -> ARPC=%s (ARC=3030 approve)", arpc.c_str());
    std::printf("\n");
    if (!ok) { std::printf("    transaction DECLINED (card not authenticated)\n"); return 1; }

    /* 5) card verifies the ARPC = issuer authentication -> TC */
    bool issuerAuth = card.verifyARPC(arpc, "3030");
    std::printf("[5] CARD: ARPC %s -> %s\n", issuerAuth ? "verified (issuer authenticated)" : "REJECTED",
                issuerAuth ? "TC generated = APPROVED" : "AAC = DECLINED");

    /* 6) tamper test: attacker changes the amount AFTER the card signed it */
    std::printf("\n[6] TAMPER TEST: attacker rewrites the amount $%ld -> $%ld after the ARQC\n",
                amount, amount * 10);
    std::vector<uint8_t> tampered = buildCdol1(cents * 10, un);
    std::string arpc2;
    bool ok2 = emv::issuerValidate(pan, atc, arqc, tampered, "3030", arpc2);
    std::printf("    ISSUER re-validates against the tampered amount: ARQC %s\n",
                ok2 ? "VALID (!!)" : "INVALID -> transaction rejected");
    std::printf("    (the ARQC is a MAC over the amount, so any change breaks it)\n");

    std::printf("\n==============  done  ==============\n");
    return 0;
}
