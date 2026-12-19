.PHONY: build run clean

debug:
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
	cmake --build build -j$(nproc)
	./build/minilsm

release:
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
	cmake --build build -j$(nproc)
	./build/minilsm

build:
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
	cmake --build build -j$(nproc)
	./build/minilsm
