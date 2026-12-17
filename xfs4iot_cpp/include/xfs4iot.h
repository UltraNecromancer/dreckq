// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
/*
 * xfs4iot.h — the XFS4IoT JSON message layer (Command/Acknowledge/Event/Completion)
 * plus a tiny JSON extractor. C++ port of the Python protocol.py.
 */
#ifndef XFS4IOT_H
#define XFS4IOT_H
#include <string>

namespace x4 {
    /* message builders (return a JSON string) */
    std::string command(const std::string& name, long requestId, const std::string& payload = "{}");
    std::string acknowledge(const std::string& name, long requestId);
    std::string event(const std::string& name, long requestId, const std::string& payload);
    std::string completion(const std::string& name, long requestId,
                           const std::string& completionCode, const std::string& payload = "{}");

    /* header/field extraction (naive, sufficient for our controlled messages) */
    std::string type(const std::string& msg);            /* header.type           */
    std::string name(const std::string& msg);            /* header.name           */
    long        requestId(const std::string& msg);       /* header.requestId      */
    std::string completionCode(const std::string& msg);  /* header.completionCode */
    std::string jStr(const std::string& msg, const std::string& key);
    long        jNum(const std::string& msg, const std::string& key);
}

#endif /* XFS4IOT_H */
