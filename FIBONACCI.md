# Boolean inversion and Fibonacci intrinsics

## Boolean inversion

Boolean negation is available as either `!value` or `not value`. Both require a `bool` operand and produce a `bool`. They can be used in conditions and assignments, including state toggles such as `is_open = !is_open`. Boolean values retain ordinary logical semantics; active-low hardware signaling is a representation convention and does not change the language's `bool` type.

## Signed 64-bit Fibonacci

`fib(index)` is a runtime intrinsic with the signature `fib(index: long) -> long`. It returns exact integer values and uses the standard extension to negative indices:

- `F(0) = 0`, `F(1) = 1`
- `F(-n) = (-1)^(n+1) * F(n)`
- The supported index range is `-92..92`, because `F(92)` fits in signed 64-bit while `F(93)` does not.

A runtime index outside that range traps; a top-level constant using an out-of-range index is rejected during compilation. No floating-point approximation is used. Runtime evaluation takes at most 91 additions. Calls to `fib` in top-level constant initializers are evaluated during compilation; calls in routine bodies remain runtime operations, even when their argument is a literal.

## Compile-time arbitrary precision

`fib_big(index)` is an opt-in intrinsic for top-level constants only and produces decimal UTF-8 `text`:

```pcn
const F500: text = fib_big(500)
const NEGATIVE: text = fib_big(-10)
```

The result uses exact arbitrary-precision integer arithmetic and the same negative-index rule. Compile-time indices are limited to `-10000..10000` to bound compiler resource use; the result itself is not limited to 64 bits. `fib_big` in a runtime expression is diagnosed; use `fib` when the index is only known at runtime.

The arbitrary-precision constant evaluator uses fast doubling and never evaluates Binet's formula with floating-point values. It returns decimal text rather than introducing a general-purpose runtime big-integer type.

## SEXAFIB-60 C++ reference

`sexafib60_reference.hpp` provides a standalone C++23 host-side reference API in `paracine::num::sexafib60`. It parses and formats canonical unsigned 64-bit base-60 strings and computes checked Fibonacci scaling using `F(level + 2)`. The algorithms share a C++20-compatible core with the compiler; that core remains host-side and is not embedded in generated programs. Parsing, arithmetic and buffer failures return `std::expected` error values; `format60_into` does not allocate and leaves an undersized output buffer unchanged. `format60` returns an allocating C++ string. `scale60` checks the factor `60 * F(level + 2)` before multiplying by the value, including when the value is zero. Fibonacci indices above 93 and levels above 91 are rejected.

The compiler also accepts canonical base-60 integer literals with a `0s` prefix, such as `0s2:30`. Direct literals in explicitly typed `ulong` and `size` local initializers, assignments to locals, record fields and fixed-array elements, and ordinary routine returns accept the full unsigned 64-bit range; other literal contexts remain limited to the signed 64-bit range. The PCIR lowerer preserves unsignedness for some `ulong` and `size` expressions, including unsigned division, remainder, comparisons, and right shift, but this is not yet complete unsigned type, literal, constant, or conversion support. This does not yet expose `parse60`, `format60`, or `scale60` as Paracine routines: recoverable errors, runtime support, effects, and native code generation for those operations remain unimplemented. The compiler's embedded self-tests run the C++ reference tests when built with a C++23 standard library providing `std::expected`; C++20 builds report that reference test as skipped. Compile `tools\test_sexafib60.cpp` with C++23 and `PARACINE_SEXAFIB60_STANDALONE` defined to run the same tests independently.
