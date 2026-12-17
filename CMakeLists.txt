# CMakeLists.txt — build the WHOLE XFS ATM lab into DLLs + EXEs, one command.
#
#   cmake -S . -B build
#   cmake --build build --config Release
#
# Produces (in build/ or build/Release on MSVC):
#   xfs3x         shared library  (libxfs3x.so / xfs3x.dll)   — the XFS device stack
#   paycore       static library  (crypto/ISO-8583/net)       — the payments core
#   atm_demo, async_demo                                       — XFS device demos
#   issuer, acquirer_switch, atm_host_client                   — the switch ecosystem
#   atm                                                        — the native C++ ATM app
#   audit_monitor                                              — the detection monitor
#
# Cross-platform: Linux (g++/clang) and Windows (MSVC or MinGW). No Python.
cmake_minimum_required(VERSION 3.15)
project(xfs_atm_lab CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/EHsc /D_CRT_SECURE_NO_WARNINGS)
endif()
find_package(Threads REQUIRED)

# installed EXEs find libxfs3x.so beside them ($ORIGIN). Must be set before targets.
if(UNIX AND NOT APPLE)
  set(CMAKE_INSTALL_RPATH "$ORIGIN")
elseif(APPLE)
  set(CMAKE_INSTALL_RPATH "@loader_path")
endif()

# ---------- XFS 3.x device stack -> shared library (the DLL) ----------
add_library(xfs3x SHARED
  xfs3x/src/xfsmanager.cpp xfs3x/src/labconf.cpp xfs3x/src/sp_factory.cpp
  xfs3x/src/sp_cdm.cpp xfs3x/src/sp_idc.cpp xfs3x/src/sp_pin.cpp xfs3x/src/sp_siu.cpp
  xfs3x/src/sp_extras.cpp xfs3x/src/labstate.cpp
  xfs3x/src/busframe.cpp xfs3x/src/busnet.cpp xfs3x/src/devicebus.cpp
  xfs3x/src/cdm_firmware.cpp xfs3x/src/idc_firmware.cpp
  xfs3x/src/pin_firmware.cpp xfs3x/src/ptr_firmware.cpp xfs3x/src/extras_firmware.cpp)
target_include_directories(xfs3x PUBLIC xfs3x/include)
target_link_libraries(xfs3x PRIVATE Threads::Threads ${CMAKE_DL_LIBS})   # dlopen for SP DLLs

# Every Service Provider packaged as a real loadable DLL (<class>_sp.so/.dll).
# The Manager dlopen/LoadLibrary's the one named by the registry at WFSOpen and
# calls its CreateProvider() — real XFS's one-DLL-per-SP model.
function(add_sp_dll name factory)
  add_library(${name} SHARED xfs3x/src/sp_dll_generic.cpp)
  target_link_libraries(${name} PRIVATE xfs3x)
  target_compile_definitions(${name} PRIVATE SP_FACTORY=${factory})
  set_target_properties(${name} PROPERTIES PREFIX "")   # -> <name>.so, matches the loader
endfunction()
add_sp_dll(cdm_sp CreateCdmSP)
add_sp_dll(pin_sp CreatePinSP)
add_sp_dll(idc_sp CreateIdcSP)
add_sp_dll(siu_sp CreateSiuSP)
add_sp_dll(cim_sp CreateCimSP)
add_sp_dll(ptr_sp CreatePtrSP)
add_sp_dll(dep_sp CreateDepSP)
add_sp_dll(cam_sp CreateCamSP)
if(WIN32)
  set_target_properties(xfs3x PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)  # export WFS*/WFM* for the app
endif()

add_executable(atm_demo       xfs3x/apps/atm_demo.cpp)
add_executable(async_demo     xfs3x/apps/async_demo.cpp)
add_executable(devices_demo   xfs3x/apps/devices_demo.cpp)
add_executable(device_console xfs3x/apps/device_console.cpp)
add_executable(device_firmware xfs3x/apps/device_firmware.cpp)
target_link_libraries(atm_demo        PRIVATE xfs3x Threads::Threads)
target_link_libraries(async_demo      PRIVATE xfs3x Threads::Threads)
target_link_libraries(devices_demo    PRIVATE xfs3x Threads::Threads)
target_link_libraries(device_console  PRIVATE xfs3x Threads::Threads)
target_link_libraries(device_firmware PRIVATE xfs3x Threads::Threads)

# ---------- payments core (crypto + ISO 8583 + net) -> static lib ----------
add_library(paycore STATIC
  switch_sim/src/iso8583.cpp switch_sim/src/net.cpp
  switch_sim/src/aes.cpp switch_sim/src/des.cpp switch_sim/src/hsm.cpp switch_sim/src/emv.cpp
  switch_sim/src/tr31.cpp switch_sim/src/securechan.cpp switch_sim/src/hostlog.cpp)
target_include_directories(paycore PUBLIC switch_sim/include)
target_link_libraries(paycore PRIVATE Threads::Threads)
if(WIN32)
  target_link_libraries(paycore PUBLIC ws2_32)   # Winsock
endif()

add_executable(issuer          switch_sim/src/issuer.cpp)
add_executable(acquirer_switch switch_sim/src/acquirer_switch.cpp)
add_executable(atm_host_client switch_sim/src/atm_host_client.cpp)
target_link_libraries(issuer          PRIVATE paycore Threads::Threads)
target_link_libraries(acquirer_switch PRIVATE paycore Threads::Threads)
target_link_libraries(atm_host_client PRIVATE paycore)

# ---------- crypto C API (for the C# GUI to make PIN blocks) ----------
add_library(labcrypto SHARED
  switch_sim/src/aes.cpp switch_sim/src/des.cpp switch_sim/src/hsm.cpp switch_sim/src/emv.cpp switch_sim/src/crypto_capi.cpp)
target_include_directories(labcrypto PUBLIC switch_sim/include)

# ---------- the unified native ATM app: device DLL + host ----------
add_executable(atm atm_native/atm.cpp)
target_include_directories(atm PRIVATE xfs3x/include switch_sim/include)
target_link_libraries(atm PRIVATE xfs3x paycore Threads::Threads)

# ---------- EMV chip flow demo ----------
add_executable(emv_demo switch_sim/src/emv_demo.cpp)
target_link_libraries(emv_demo PRIVATE paycore)

# ---------- key ceremony (TR-31 + RKL) + secure channel demo ----------
add_executable(keyceremony_demo switch_sim/src/keyceremony_demo.cpp)
target_link_libraries(keyceremony_demo PRIVATE paycore Threads::Threads)

# ---------- XFS4IoT (native C++ port of Lab B) ----------
add_library(ws4iot STATIC xfs4iot_cpp/src/ws.cpp xfs4iot_cpp/src/xfs4iot.cpp)
target_include_directories(ws4iot PUBLIC xfs4iot_cpp/include switch_sim/include)
add_executable(xfs4iot_server xfs4iot_cpp/src/server.cpp)
add_executable(xfs4iot_client xfs4iot_cpp/src/client.cpp)
target_link_libraries(xfs4iot_server PRIVATE ws4iot paycore)
target_link_libraries(xfs4iot_client PRIVATE ws4iot paycore)

# ---------- detection monitor ----------
add_executable(audit_monitor monitoring/audit_monitor.cpp)

# ================= install + packaging (cmake --install / cpack) =================
install(TARGETS
    xfs3x labcrypto cdm_sp pin_sp idc_sp siu_sp cim_sp ptr_sp dep_sp cam_sp
    atm atm_demo async_demo devices_demo device_console device_firmware
    issuer acquirer_switch atm_host_client audit_monitor
    emv_demo keyceremony_demo xfs4iot_server xfs4iot_client
    RUNTIME DESTINATION bin        # .exe / .dll
    LIBRARY DESTINATION bin        # .so beside the EXEs
    ARCHIVE DESTINATION lib)       # .lib import library (Windows)
install(FILES ${CMAKE_SOURCE_DIR}/xfs3x/xfs_registry.ini
              ${CMAKE_SOURCE_DIR}/switch_sim/switch.conf
              ${CMAKE_SOURCE_DIR}/switch_sim/emv.conf           DESTINATION bin)
install(FILES ${CMAKE_SOURCE_DIR}/xfs3x/conf/xfs_devices.conf   DESTINATION bin/conf)
install(FILES ${CMAKE_SOURCE_DIR}/xfs3x/setup/xfs_registry.reg  DESTINATION setup)
install(FILES ${CMAKE_SOURCE_DIR}/README.md ${CMAKE_SOURCE_DIR}/WINDOWS.md
              ${CMAKE_SOURCE_DIR}/GAP_ANALYSIS.md               DESTINATION doc)

set(CPACK_PACKAGE_NAME "XFS_ATM_Lab")
set(CPACK_PACKAGE_VENDOR "XFS Training Lab")
set(CPACK_PACKAGE_VERSION "1.0.0")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Closed-loop XFS 3.x / XFS4IoT / ISO 8583 ATM training lab")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "XFS_ATM_Lab")

# Start-menu shortcuts (installed EXEs live in bin/)
set(CPACK_PACKAGE_EXECUTABLES
    atm_demo "XFS ATM Demo"
    async_demo "XFS Async/Event Demo"
    devices_demo "XFS Devices Demo")

if(WIN32)
  set(CPACK_GENERATOR "ZIP;NSIS")               # portable ZIP + a .exe installer (needs NSIS)
  set(CPACK_NSIS_PACKAGE_NAME "XFS ATM Training Lab")
  set(CPACK_NSIS_DISPLAY_NAME "XFS ATM Training Lab")
  set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
  set(CPACK_NSIS_MODIFY_PATH OFF)
  # on install: register the XFS Service Providers in the real Windows registry
  set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS
      "ExecWait 'reg import \"$INSTDIR\\setup\\xfs_registry.reg\"'")
  # on uninstall: remove them again (clean uninstall)
  set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS
      "ExecWait 'reg delete HKLM\\SOFTWARE\\XFS /f'")
else()
  set(CPACK_GENERATOR "TGZ;ZIP")
endif()
include(CPack)

# copy the runtime config/registry next to the binaries
add_custom_command(TARGET atm POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:atm>/conf
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_SOURCE_DIR}/xfs3x/conf/xfs_devices.conf $<TARGET_FILE_DIR:atm>/conf/xfs_devices.conf
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_SOURCE_DIR}/xfs3x/xfs_registry.ini      $<TARGET_FILE_DIR:atm>/xfs_registry.ini
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_SOURCE_DIR}/switch_sim/switch.conf      $<TARGET_FILE_DIR:atm>/switch.conf)
