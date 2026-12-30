#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
cmake -S . -B "$build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build "$build" --target skip_gc_bench --parallel 4
cargo build --release --locked --manifest-path tests/crossbeam/Cargo.toml --target-dir "$build/rust"
cpp="$build/tests/skip_gc_bench"
rust="$build/rust/release/crossbeam-bench"
echo 'engine,operation,threads,trial,operations,seconds,Mops_s' > "$build/data"
for r in {0..8}; do
    echo "Round $r"
    if (( r % 2 )); then
        "$cpp" "$r" >> "$build/data"
        "$rust" "$r" >> "$build/data"
    else
        "$rust" "$r" >> "$build/data"
        "$cpp" "$r" >> "$build/data"
    fi
done
awk -F, 'NR==1 || $4!=0' "$build/data" > docs/bench/results.csv
