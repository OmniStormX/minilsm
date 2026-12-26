"""Build a fixed-128 control in a temporary directory and alternate seven runs."""
from pathlib import Path
import subprocess
import tempfile

tests = Path(__file__).resolve().parent
include = tests.parent / "include"
source = (include / "epoch_manager.h").read_text()
with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    # Keep the same TLS, registration and reclamation code in both variants.
    start = source.index("    constexpr uint32_t calculate_interval(")
    end = source.index("\n    }", start) + len("\n    }")
    baseline = "    constexpr uint32_t calculate_interval(uint32_t) noexcept { return 128; }"
    (tmp / "epoch_manager.h").write_text(source[:start] + baseline + source[end:])
    for name, directory in [("dynamic", include), ("fixed128", tmp)]:
        subprocess.run(["g++", "-std=c++23", "-O3", "-DNDEBUG", "-pthread",
                        "-I", directory, tests / "ebr_interval_bench.cpp", "-o", tmp / name],
                       check=True)
    print("policy,trial,threads,retire_stride,pairs_per_thread,seconds,Mpairs_per_s,"
          "advances_incl_warmup,pending,drain_us")
    for trial in range(1, 8):
        order = ["dynamic", "fixed128"]
        if trial % 2 == 0:
            order.reverse()
        for name in order:
            for line in subprocess.check_output([tmp / name], text=True).splitlines():
                print(name, trial, line, sep=",", flush=True)
