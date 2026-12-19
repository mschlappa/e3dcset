CXX ?= c++
CXXFLAGS ?= -O2 -Wall -Wextra -std=c++11
BUILD ?= .build
COMMON = ReadQuery.cpp TagFile.cpp e3dcset.cpp JsonOutput.cpp Input.cpp RscpProtocol.cpp AES.cpp
HEADERS = ReadQuery.h TagFile.h JsonOutput.h Input.h RscpProtocol.h RscpTypes.h RscpTags.h AES.h SocketConnection.h
SANITIZE = -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: all setup clean test sanitize test-energylink
all: e3dcset

e3dcset: $(COMMON) SocketConnection.cpp $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) SocketConnection.cpp $(LDFLAGS) $(LDLIBS) -o $@

# First installation only. mkdir refuses an existing installation.
SETUP_DIR = $(HOME)/.local/share/e3dcset
setup: e3dcset e3dcset.tags e3dcset.config.example
	./e3dcset --check-tags
	mkdir -p "$(HOME)/.local/share"
	mkdir -m 700 "$(SETUP_DIR)"
	cp e3dcset e3dcset.tags "$(SETUP_DIR)/"
	install -m 600 e3dcset.config.example "$(SETUP_DIR)/e3dcset.config"

$(BUILD):
	mkdir -p $@

$(BUILD)/offline: $(COMMON) tests/offline_socket.cpp $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -I. $(COMMON) tests/offline_socket.cpp $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD)/check_protocol: tests/check_protocol.cpp RscpProtocol.cpp $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -I. tests/check_protocol.cpp RscpProtocol.cpp $(LDFLAGS) -lz $(LDLIBS) -o $@

$(BUILD)/check_socket: tests/check_socket.cpp SocketConnection.cpp SocketConnection.h | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -I. tests/check_socket.cpp SocketConnection.cpp $(LDFLAGS) $(LDLIBS) -o $@

test: $(BUILD)/offline $(BUILD)/check_protocol $(BUILD)/check_socket
	$(BUILD)/check_socket
	$(BUILD)/check_protocol
	python3 tests/check_cli.py $(BUILD)/offline

ENERGYLINK_DIR ?= ../EnergyLink
test-energylink: $(BUILD)/offline
	node tests/check_energylink.cjs "$(ENERGYLINK_DIR)" "$<"

sanitize:
	$(MAKE) BUILD=.build/sanitize CXXFLAGS="$(CXXFLAGS) $(SANITIZE)" test

clean:
	rm -f e3dcset
	rm -rf .build
