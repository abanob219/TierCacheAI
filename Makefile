CXX ?= c++
CXXFLAGS ?= -std=c++17 -O3 -Wall -Wextra -Wpedantic
.PHONY: all test demo clean
all: build/tiercache
build:
	mkdir -p build
build/tiercache: src/main.cpp include/tiercache.hpp | build
	$(CXX) $(CXXFLAGS) -Iinclude $< -o $@
build/tests: tests/test_tiercache.cpp include/tiercache.hpp | build
	$(CXX) $(CXXFLAGS) -Iinclude $< -o $@
test: build/tests build/tiercache
	./build/tests
	python3 tests/check_cli.py
demo: build/tiercache
	./build/tiercache generate build/demo.blocks 2048 4096 42
	./build/tiercache benchmark build/demo.blocks 6000 73 > examples/benchmark.json
	python3 tools/render_report.py examples/benchmark.json examples/benchmark_report.html
clean:
	rm -rf build
