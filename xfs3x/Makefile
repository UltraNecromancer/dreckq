# 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
# Makefile — XFS 3.x lab (portable: Linux g++/clang++, Windows MinGW)
#
#   make          build ./atm_demo
#   make run      build + run the withdrawal demo
#   make clean
#
# On MSVC use instead:
#   cl /EHsc /I include apps\atm_demo.cpp src\*.cpp /Fe:atm_demo.exe

CXX      ?= g++
CXXFLAGS ?= -std=c++11 -Wall -Wextra -Iinclude -g -pthread
SRC       = src/xfsmanager.cpp src/labconf.cpp src/sp_factory.cpp \
            src/sp_cdm.cpp src/sp_idc.cpp src/sp_pin.cpp src/sp_siu.cpp src/sp_extras.cpp
APP       = apps/atm_demo.cpp
BIN       = atm_demo

all: $(BIN) async_demo

$(BIN): $(SRC) $(APP)
	$(CXX) $(CXXFLAGS) $(SRC) $(APP) -o $(BIN)

# the async + event model demo
async_demo: $(SRC) apps/async_demo.cpp
	$(CXX) $(CXXFLAGS) $(SRC) apps/async_demo.cpp -o async_demo

# Shared library exposing the WFS* / WFM* C ABI, for the ctypes-based ATM app.
# Linux: libxfs3x.so   (Windows/MinGW: xfs3x.dll)
LIB = libxfs3x.so
$(LIB): $(SRC)
	$(CXX) $(CXXFLAGS) -fPIC -shared $(SRC) -o $(LIB)

lib: $(LIB)

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(BIN) $(LIB) async_demo

.PHONY: all run clean lib
