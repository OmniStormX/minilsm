#!/usr/bin/env bash
set -euo pipefail
cpp=$1
out=$2
mkdir -p "$out"
cargo build --release --locked --manifest-path tests/crossbeam/Cargo.toml \
    --bin contention --target-dir "$out/../crossbeam-target"
rust="$out/../crossbeam-target/release/contention"
for trial in {0..8}; do
    echo "Trial $trial"
    engines=(MiniLSM Crossbeam)
    if (( trial % 2 )); then engines=(Crossbeam MiniLSM); fi
    for engine in "${engines[@]}"; do
        binary=$cpp
        if [[ $engine == Crossbeam ]]; then binary=$rust; fi
        timeout 180 "$binary" "$trial" > "$out/$engine-$trial.csv"
    done
    diff <(awk -F, '$2==1 {print $1,$3,$6,$7,$8}' "$out/MiniLSM-$trial.csv") \
         <(awk -F, '$2==1 {print $1,$3,$6,$7,$8}' "$out/Crossbeam-$trial.csv")
done
