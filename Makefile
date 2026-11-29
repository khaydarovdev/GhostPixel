# GhostPixel - Team TriLogy
#
#   make          build the console app          -> bin/ghostpixel
#   make test     build and run the unit tests
#   make web      build the C++ core as WebAssembly -> web/wasm/ghostpixel.wasm
#   make serve    open the website at http://localhost:8000
#   make clean    remove build output

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
CORE     := src/bmp.cpp src/cipher.cpp src/stego.cpp src/detect.cpp
APP      := src/main.cpp src/ui.cpp

.PHONY: all test web serve clean

all: bin/ghostpixel

bin/ghostpixel: $(CORE) $(APP) $(wildcard src/*.h) | bin
	$(CXX) $(CXXFLAGS) $(CORE) $(APP) -o $@

bin/tests: $(CORE) tests/test_ghostpixel.cpp $(wildcard src/*.h) | bin
	$(CXX) $(CXXFLAGS) -Isrc tests/test_ghostpixel.cpp $(CORE) -o $@

test: bin/tests
	./bin/tests

web:
	./wasm/build_wasm.sh

serve:
	python3 -m http.server 8000 --directory web

bin:
	mkdir -p bin

clean:
	rm -rf bin build
