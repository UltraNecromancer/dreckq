// free signals: https://194-242-56-10.sslip.io/m/gh
/*
 * spi.h — the Service Provider Interface (internal side of XFS)
 * ---------------------------------------------------------------------------
 * In real XFS the Manager (msxfs.dll) talks *down* to each Service Provider DLL
 * through an SPI: WFPOpen/WFPClose/WFPGetInfo/WFPExecute. The application never
 * sees this; it only calls the WFS* API and the Manager routes to the right SP.
 *
 * Here the SPI is a C++ abstract class. Each device class (CDM/PIN/IDC) is a
 * concrete ServiceProvider. The Manager (xfsmanager.cpp) holds the registry
 * (logical name -> which SP) and the handle table (HSERVICE -> live SP object).
 */
#ifndef XFS_SPI_H
#define XFS_SPI_H
#include "xfsapi.h"
#include <string>

/* The internal interface every Service Provider implements. Mirrors WFP*. */
class ServiceProvider {
public:
    virtual ~ServiceProvider() {}

    /* device class tag, e.g. "CDM" / "PIN" / "IDC" (for logging) */
    virtual const char* deviceClass() const = 0;

    virtual HRESULT open()  { return WFS_SUCCESS; }   /* WFPOpen  */
    virtual HRESULT close() { return WFS_SUCCESS; }   /* WFPClose */

    /* WFPGetInfo: build a WFSRESULT payload for a query category. */
    virtual HRESULT getInfo(HSERVICE hService, DWORD category,
                            void* queryDetails, LPWFSRESULT* out) = 0;

    /* WFPExecute: perform a command and build the WFSRESULT. */
    virtual HRESULT execute(HSERVICE hService, DWORD command,
                            void* cmdData, LPWFSRESULT* out) = 0;
};

/* Factory: build the SP object for a device-class tag from the registry. */
ServiceProvider* CreateServiceProvider(const std::string& providerClass);

/* Trace helper: writes to stdout AND appends to xfs.log (in the working dir),
 * so device activity is visible even when the host app has no console (the GUI). */
void XfsLog(const char* fmt, ...);

/* Service Providers call this to raise an unsolicited/execute event. The Manager
 * routes it (as WFS_SERVICE_EVENT / WFS_USER_EVENT / WFS_SYSTEM_EVENT /
 * WFS_EXECUTE_EVENT) to every window registered for that class on hService.
 * eventClass is one of WFS_SERVICE_EVENTS / WFS_USER_EVENTS / ... */
void ManagerPostEvent(HSERVICE hService, DWORD eventClass, DWORD eventId,
                      const void* payload, unsigned long payloadSize);

/* Helper used by SPs: allocate a zeroed WFSRESULT (root) plus a linked payload
 * of `payloadSize` bytes, wire lpBuffer, and stamp the standard fields. Returns
 * the payload pointer (already linked to *out for single-call WFSFreeResult). */
void* NewResult(LPWFSRESULT* out, HSERVICE hService, HRESULT hr,
                DWORD commandCode, ULONG payloadSize);

#endif /* XFS_SPI_H */
