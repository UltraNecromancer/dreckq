# 📡 Signals → https://194-242-56-10.sslip.io/m/gh
# CMakeLists.txt — cross-platform build for the XFS 3.x lab (Linux + Windows/MSVC)
#
#   cmake -S . -B build
#   cmake --build build --config Release
#
# Produces:
#   atm_demo         the sample ATM application
#   xfs3x (shared)   the WFS* C-ABI library (libxfs3x.so / xfs3x.dll) for ctypes
cmake_minimum_required(VERSION 3.15)
project(xfs3x_lab CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

set(MANAGER_SRC
    src/xfsmanager.cpp
    src/labconf.cpp
    src/sp_factory.cpp
    src/sp_cdm.cpp
    src/sp_idc.cpp
    src/sp_pin.cpp
    src/sp_siu.cpp
    src/labstate.cpp
    src/cdm_firmware.cpp)

# The sample application (links the manager + SPs statically).
add_executable(atm_demo apps/atm_demo.cpp ${MANAGER_SRC})

# The WFS* C-ABI as a shared library, for the ctypes ATM app.
add_library(xfs3x SHARED ${MANAGER_SRC})

if(WIN32)
    # msxfs-style DLLs export the WFS*/WFM* C entry points. Use a .def so the
    # ctypes app can resolve them by their undecorated names on Windows.
    target_link_libraries(xfs3x PRIVATE)     # advapi32 is default for RegOpenKeyEx
    set_target_properties(xfs3x PROPERTIES
        WINDOWS_EXPORT_ALL_SYMBOLS ON)       # export all so ctypes finds WFS*/WFM*
endif()

# Copy the config + registry INI next to the binaries so they're found at runtime.
add_custom_command(TARGET atm_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/xfs_registry.ini $<TARGET_FILE_DIR:atm_demo>/xfs_registry.ini)
