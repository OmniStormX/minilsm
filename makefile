.PHONY: build run clean release debug

debug:
	cmake -S . -B debug -DCMAKE_BUILD_TYPE=Debug
	cmake --build debug -j$(nproc)
	touch ./debug/.gitignore
	echo "*" >> ./debug/.gitignore
	./debug/minilsm

release:
	cmake -S . -B release -DCMAKE_BUILD_TYPE=Release
	cmake --build release -j$(nproc)
	touch ./release/.gitignore
	echo "*" >> ./release/.gitignore
	./release/minilsm

build:
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
	cmake --build build -j$(nproc)
	touch ./build/.gitignore
	echo "*" >> ./build/.gitignore
	./build/minilsm



