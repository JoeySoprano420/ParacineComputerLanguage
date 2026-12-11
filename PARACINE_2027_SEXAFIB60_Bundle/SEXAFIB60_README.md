# Paracine 2027 / SEXAFIB-60 integration bundle

This package contains a **proposed Edition-2027 numerical extension** and a **portable C++23 reference subset**, not an already integrated Paracine compiler feature.

## Files

- `PARACINE_2027_SEXAFIB60_Addendum.md` — formal design/specification addendum, proposed APIs, runtime semantics, optimizer obligations and 12 new qualification gates.
- `sexafib60_reference.hpp` — C++23, no external dependencies; strict unsigned-64 Base-60 parsing; allocation-free writer; convenient allocating formatter; checked Fibonacci/SEXAFIB scaling.
- `sexafib60_reference_test.cpp` — deterministic correctness, overflow and 10,000 round-trip cases.

## Build and run (any C++23 toolchain with `<expected>`)

```sh
g++ -std=c++23 -O2 -Wall -Wextra -Wpedantic sexafib60_reference_test.cpp -o sexafib60_reference_test
./sexafib60_reference_test
```

Expected output:

```text
PASS: SEXAFIB-60 C++23 reference tests
150 in base60 = 2:30
scale60(150,4) = 72000 = 20:00:00
```

## Proposed compiler integration

Start with Paracine 2027 standard-library modules `std.num.sexagesimal` and `std.num.sexafib`. Implement both fallible parsing and scaling as ordinary typed library routines first. Then add SAGE constant folding / semantic facts and PCIR reference-interpreter equivalence checks before considering optimizer intrinsics. Do not alter frozen Edition-2026 rules or change the meaning of `fib(n)` / `fib_big(n)`.

## Scope restrictions

The C++23 reference header covers **unsigned 64-bit integers only**; signed, arbitrary-width `bitint<N>`, ABI integration, native backend, proof engines, Paracine `.pcn` source compatibility and other proposed features remain separate work. The test results do not qualify an actual Paracine compiler implementation.
