.PHONY: build run clean release debug

debug:
	cmake -S . -B debug -DCMAKE_BUILD_TYPE=Debug -G Ninja
	cmake --build debug -j$(nproc)
	touch ./debug/.gitignore
	echo "*" >> ./debug/.gitignore
	./debug/minilsm

release:
	cmake -S . -B release -DCMAKE_BUILD_TYPE=Release -G Ninja
	cmake --build release -j$(nproc)
	touch ./release/.gitignore
	echo "*" >> ./release/.gitignore
	./release/minilsm

build:
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -G Ninja
	cmake --build build -j$(nproc)
	touch ./build/.gitignore
	echo "*" >> ./build/.gitignore
	./build/minilsm

test-memtable:
	cmake --build build --target mem_table_test && ctest --test-dir build -L mem_table --output-on-failure