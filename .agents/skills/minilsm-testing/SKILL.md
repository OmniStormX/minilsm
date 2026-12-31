---
name: minilsm-testing
description: Use when adding, modifying, or reviewing MiniLSM unit tests, integration tests, stress tests, performance benchmarks, or test reports. Check that CTest registration, GitHub Actions coverage, and relevant documentation agree.
---

# MiniLSM testing guidelines

## Register tests with CTest

Register tests with `add_test()` in `tests/CMakeLists.txt`. Give each independently runnable scenario a stable name that CTest can filter. Declaring a build target or calling a program from a script alone does not make it discoverable by CTest.

Choose `LABELS` based on what the test verifies. Add module labels as needed. Set a reasonable `TIMEOUT` for tests that could hang. Ensure that failed assertions, subprocess failures, and invalid results produce a nonzero exit code.

| Test type | Suggested label | What to verify |
|---|---|---|
| Unit | `unit` | Component behavior, edge cases, and error handling |
| Integration | `integration` | Interactions between components and end-to-end operations |
| Stress | `stress` | Correctness under high concurrency, resource pressure, or sustained load |
| Performance benchmark | `benchmark` | Throughput, latency, and scalability under a defined workload |

Keep concurrency correctness tests separate from performance measurements. CI uses `benchmark` to select Release tests. Adding that label to a concurrency correctness test would exclude it from Debug checks. Reuse existing labels such as `skiplist` and `comparison`. Use `RUN_SERIAL` for tests that require exclusive resources and CTest fixtures for dependencies such as collecting samples before plotting them.

## Verify CI/CD coverage

Check build targets, dependencies, and label filters in `.github/workflows/ci.yml`. Ensure the appropriate pull request and main branch jobs run new tests through CTest. Reuse existing jobs when they already cover the tests. For a new benchmark executable, verify that the Release build includes its target.

After configuring and building the project, run `ctest --test-dir <build-dir> -N` to check registration. Apply the same filters as CI, confirm that they select the new tests, and run the affected groups.

```bash
ctest --test-dir build -LE benchmark --output-on-failure --no-tests=error
ctest --test-dir release -L benchmark --output-on-failure --no-tests=error
```

Verify that test failures fail the workflow and that JUnit reports, job summaries, and relevant artifacts are complete. Publish updated charts and data only after checks pass on the main branch. Report local verification results and actual GitHub Actions status separately.

## Update affected documentation

- When a test changes usage, dependencies, observable behavior, or reproduction steps, update the relevant documentation and run the documented commands. Internal regression coverage alone does not require a README change.
- When benchmark workloads, sampling methods, or metrics change, review the reproduction instructions, plotting scripts, raw data, and charts under `docs/bench/`. Check operation semantics, units, sample counts, legends, and links. Use equivalent workloads and consistent statistical methods when comparing implementations.
- Keep comparison charts in the existing `MiniLSM vs. Crossbeam` section of the README. Keep individual test results in GitHub Actions summaries and reports.
