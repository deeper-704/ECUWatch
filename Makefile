CXX ?= c++
FLAGS = -std=c++17 -O2 -Wall -Wextra -Wpedantic -pthread
OUT = build/host
QNX_VARIANT ?= gcc_ntox86_64
HEADERS = $(wildcard core/*.hpp)
.PHONY: all qnx dashboard demo test
all: $(OUT)/ecu_monitor $(OUT)/virtual_ecu

$(OUT)/ecu_monitor: core/monitor.cpp $(HEADERS)
	@mkdir -p $(OUT)
	$(CXX) $(FLAGS) $< -o $@ $(LIBS)

$(OUT)/virtual_ecu: core/virtual_ecu.cpp $(HEADERS)
	@mkdir -p $(OUT)
	$(CXX) $(FLAGS) $< -o $@ $(LIBS)

qnx:
	$(MAKE) all OUT=build/qnx CXX="q++ -V$(QNX_VARIANT)" FLAGS="-std=c++17 -D_QNX_SOURCE -O2 -Wall -Wextra" LIBS=-lsocket

dashboard:
	cd frontend && npm ci && npm run build

demo: all
	python3 scripts/demo.py

test: all $(OUT)/health_test
	$(OUT)/health_test
	python3 tests/scenarios.py
	python3 tests/malformed.py

$(OUT)/health_test: tests/health_test.cpp $(HEADERS)
	@mkdir -p $(OUT)
	$(CXX) $(FLAGS) $< -o $@
