// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
/*
 * sp_factory.cpp — maps a provider-class tag to a concrete Service Provider.
 * ---------------------------------------------------------------------------
 * In real XFS the registry names a DLL to LoadLibrary for each service; the
 * Manager loads it and calls its WFP* entry points. Here the "class tag" from
 * the registry (CDM/PIN/IDC) selects the C++ SP object instead. Same idea,
 * without the DLL loading machinery.
 */
#include "spi.h"
#include <string>

ServiceProvider* CreateCdmSP();
ServiceProvider* CreatePinSP();
ServiceProvider* CreateIdcSP();
ServiceProvider* CreateSiuSP();
ServiceProvider* CreateCimSP();
ServiceProvider* CreatePtrSP();
ServiceProvider* CreateDepSP();
ServiceProvider* CreateCamSP();

ServiceProvider* CreateServiceProvider(const std::string& providerClass) {
    if (providerClass == "CDM") return CreateCdmSP();
    if (providerClass == "PIN") return CreatePinSP();
    if (providerClass == "IDC") return CreateIdcSP();
    if (providerClass == "SIU") return CreateSiuSP();
    if (providerClass == "CIM") return CreateCimSP();
    if (providerClass == "PTR") return CreatePtrSP();
    if (providerClass == "DEP") return CreateDepSP();
    if (providerClass == "CAM") return CreateCamSP();
    return 0;   /* unknown class -> WFSOpen returns SERVICE_NOT_FOUND */
}
