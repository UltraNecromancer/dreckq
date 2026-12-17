# Makefile — switch_sim (ISO 8583 acquirer switch + issuer host, C++)
#
#   make                 build issuer, switch, and atm_host_client
#   make run-issuer      run the issuer host   (terminal 1)
#   make run-switch      run the acquirer switch (terminal 2)
#   ./atm_host_client 8000 4000000000000000    (terminal 3)
#
# Linux/POSIX sockets. On Windows, link -lws2_32 and init Winsock (see README).

CXX      ?= g++
CXXFLAGS ?= -std=c++11 -Wall -Wextra -Iinclude -g -pthread
COMMON    = src/iso8583.cpp src/net.cpp src/aes.cpp src/hsm.cpp

all: issuer acquirer_switch atm_host_client emv_demo

issuer: $(COMMON) src/issuer.cpp
	$(CXX) $(CXXFLAGS) $(COMMON) src/issuer.cpp -o issuer

emv_demo: src/emv.cpp src/aes.cpp src/emv_demo.cpp
	$(CXX) $(CXXFLAGS) src/emv.cpp src/aes.cpp src/emv_demo.cpp -o emv_demo

acquirer_switch: $(COMMON) src/acquirer_switch.cpp
	$(CXX) $(CXXFLAGS) $(COMMON) src/acquirer_switch.cpp -o acquirer_switch

atm_host_client: src/net.cpp src/aes.cpp src/hsm.cpp src/atm_host_client.cpp
	$(CXX) $(CXXFLAGS) src/net.cpp src/aes.cpp src/hsm.cpp src/atm_host_client.cpp -o atm_host_client

run-issuer: issuer
	./issuer

run-switch: acquirer_switch
	./acquirer_switch

clean:
	rm -f issuer acquirer_switch atm_host_client

.PHONY: all run-issuer run-switch clean
