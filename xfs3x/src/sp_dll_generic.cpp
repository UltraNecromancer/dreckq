/*
 * sp_dll_generic.cpp — packages ONE Service Provider class as a loadable DLL.
 * ---------------------------------------------------------------------------
 * Compiled once per class with -DSP_FACTORY=CreateXxxSP, producing cdm_sp.so,
 * pin_sp.so, idc_sp.so, siu_sp.so, cim_sp.so, ptr_sp.so, dep_sp.so, cam_sp.so.
 * Each exports CreateProvider(), which the Manager resolves with dlsym /
 * GetProcAddress after LoadLibrary'ing the registry-named DLL — real XFS's
 * one-DLL-per-Service-Provider model. Links libxfs3x for the SPI + firmware.
 */
#include "spi.h"

#ifndef SP_FACTORY
#error "define SP_FACTORY=Create<Class>SP when building an SP DLL"
#endif

ServiceProvider* SP_FACTORY();   /* the class factory, implemented in the SP source */

#ifdef _WIN32
  #define SPEXPORT extern "C" __declspec(dllexport)
#else
  #define SPEXPORT extern "C"
#endif

SPEXPORT ServiceProvider* CreateProvider() { return SP_FACTORY(); }
