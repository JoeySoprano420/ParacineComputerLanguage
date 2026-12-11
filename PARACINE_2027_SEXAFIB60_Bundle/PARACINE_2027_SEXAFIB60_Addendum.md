# PARACINE 2027 — SEXAFIB-60
## Advanced Numerics Extension: Sexagesimal Representation and Fibonacci Scaling

**Feature ID:** P27-NUM-SF60-001  
**Proposed edition:** 2027 only  
**Status:** Adopted for design consideration / specification addendum; **not** a claim of compiler implementation or passing conformance  
**Integration point:** Part II §16 (advanced numerics), cross-referenced by Part I §2 R6/R9/R33/R47/R50/R67, Part I §§6–10, Parts III–VII, and 2027 edition feature register  
**Implementation priority:** Library-first; proof-checked intrinsics only when they demonstrate a material benefit  
**Reference implementation:** `sexafib60_reference.hpp` (portable C++23, unsigned-64-bit proof-of-concept); `sexafib60_reference_test.cpp`

### A. Motivation and boundaries

Paracine 2027 MAY provide an opt-in SEXAFIB-60 numerical library combining:

1. **Exact integer sexagesimal input/output**: a base-60 *representation* of an integer, not a new alternative integer-arithmetic rule.
2. **Fibonacci scaling**: multiply an integer by the Fibonacci coefficient at a specified nonnegative level.
3. **SEXAFIB-60 scaling**: multiply by `60 × F_(level + 2)`.

This feature MUST NOT change Edition-2026 semantics, ordinary positional integer arithmetic, the 2026 builtins `fib(n)` and `fib_big(n)`, or existing `bitint<N>`/`ubitint<N>` definitions. It introduces no implicit numeric conversions, mandatory garbage collection, foreign compilation step, optimizer permission to rewrite behavior without proof, or implicit cross-Capsule authority.

The existing frozen rule R67 defines `fib(n)` as checked signed-64 Fibonacci with negafibonacci for negative indices and `fib_big(n)` as a bounded compile-time decimal-text facility. New `F_(n+2)` coefficients in SEXAFIB-60 use the same standard Fibonacci sequence `F_0=0, F_1=1` but enforce their own explicit nonnegative level and destination-range contracts. Existing APIs are not reinterpreted.

### B. Mathematical contract

For an integer `x` and nonnegative integer level `n`:

```
F_0 = 0
F_1 = 1
F_(k+2) = F_(k+1) + F_k
fib_scale(x, n) = x × F_(n+2)
sexafib60_scale(x, n) = x × 60 × F_(n+2)
```

These equations describe *mathematical values*. A checked API returns a value only if its output is representable in the explicitly selected type and its bounded computation completes; otherwise it returns a typed error. No integer wraparound may silently substitute for checked scaling. Ordinary Paracine modular arithmetic elsewhere remains unchanged.

The sequence of factors in SEXAFIB-60 starts `60, 120, 180, 300, 480, 780, 1260, 2040, 3300, 5340, ...` for levels `0..9`.

For any fixed integer `x`, and **as mathematical integers**, `S_(n+2)(x) = S_(n+1)(x) + S_n(x)`; for `x ≠ 0`, consecutive nonzero scale ratios approach the golden ratio `φ = (1+√5)/2`. This is not an exact constant ratio at finite levels. A compiler MUST NOT use the recurrence to change checked overflow/error ordering without a semantic-equivalence proof.

**Golden example:** `parse60("2:30") = 150` and `sexafib60_scale(150, 4) = 150 × 60 × F_6 = 150 × 60 × 8 = 72,000`, which `format60` writes as `"20:00:00"`. The coefficient-only `fib_scale(150,4)` is `1,200` or `"20:00"`.

### C. Canonical sexagesimal representation

The canonical serialization for nonnegative integer `v` is its base-60 positional digits, **each individual digit written in decimal** from `0` to `59`, separated by `:`. The most significant group is 1–2 digits with no leading zero (except the single value `0`). Every subsequent group is exactly two decimal digits, `00` through `59`.

Examples:

| Decimal integer | Canonical base-60 |
|---:|---|
| 0 | `0` |
| 59 | `59` |
| 60 | `1:00` |
| 150 | `2:30` |
| 3,600 | `1:00:00` |
| 5,340 | `1:29:00` |
| 9,045 | `2:30:45` |
| 72,000 | `20:00:00` |

Strict parsing rejects an empty string, whitespace, a leading `+`, non-ASCII numeral characters, missing groups, digits outside `0..59`, noncanonical leading zeros, and one-digit non-leading groups. For signed destination types, an initial `-` is allowed only for nonzero values; `-0` is noncanonical. An optional, explicitly named permissive parser may be proposed later but MUST NOT change the strict parser. A colon is a sexagesimal **digit separator**, not a time-unit declaration. Fractions, clock times, angles, arithmetic with mixed units, and `;` fractional notation are outside the initial extension.

Parsing and formatting MUST be locale-independent, Unicode-normalization-independent for this ASCII wire format, and round-trip exactly for every valid representable value. Parsing checks multiplication/addition bounds before evaluation to prevent overflow. Signed minimum values require absolute-magnitude handling without negating a potentially unrepresentable minimum.

### D. Proposed Paracine 2027 library surface

**Module identities:** `std.num.sexagesimal` and `std.num.sexafib`. These are *planned APIs*, not claims about executable `.pcn` syntax or existing compiler support.

| Proposed operation | Conceptual signature / contract |
|---|---|
| `parse60<T>(source)` | `text -> result<T, Sex60Error>`; strict exact signed/unsigned integer parsing. |
| `format60_into<T>(value, output)` | Write canonical ASCII to a caller-owned fixed buffer; `result<size, Sex60Error>`, no mandatory allocation. |
| `try_format60<T>(value)` | Allocation-dependent `result<string, Sex60Error>` in the alloc tier, with `alloc` effect. |
| `fib_coefficient_checked<T>(level)` | `level -> result<T, SexafibError>`; computes `F_(level+2)`. |
| `fib_scale_checked<T>(value, level)` | `result<T, SexafibError>` for `value * F_(level+2)`. |
| `sexafib60_scale_checked<T>(value, level)` | `result<T, SexafibError>` for `value * 60 * F_(level+2)`. |

`T` denotes explicitly supported signed and unsigned integer types, including appropriate widths of `bitint<N>`/`ubitint<N>` when those types become implementation-qualified. Version 1 should qualify a small fixed-width profile before claiming all 1–4096 widths. All conversions to `T` are explicit and checked. These functions do not provide custom user-overloaded arithmetic operators; they are normal typed operations.

**Error classes:** `invalid_syntax`, `noncanonical`, `digit_out_of_range`, `numeric_overflow`, `level_out_of_range`, `budget_exceeded`, and `buffer_too_small` as applicable. Typed failures do not become terminal traps, except through an explicitly chosen caller-side trapping adapter. Allocation failures are recoverable on `try_` operations.

**Evaluation rule:** The implementation MUST compute the exact mathematical value within an approved, deterministic, resource-bounded algorithm, then range-check the destination type. A level outside the profile's published bounds returns `level_out_of_range`; the implementation cannot silently downgrade to approximate floating point. `value = 0` does not bypass an invalid-level check. No unpinned algorithmic heuristic may alter the answer or error class. Published resource limits must be stable for a declared library/profile version.

### E. Provisional programming illustration (NOT compiler-verified)

```pcn
module demo.sexafib
import std.num.sexagesimal
import std.num.sexafib

# API illustration; generic call syntax and error surface require final checking.
routine example() gives result<long, SexafibError>
    let source: long = try parse60<long>("2:30")
    let scaled: long = try sexafib60_scale_checked<long>(source, 4)
    give scaled  # 72000; canonical Base-60 display is "20:00:00"
```

In the actual library contract, parse and scale error types must share an explicit sum/adapter representation for this illustrative propagation to type-check. The sample demonstrates **intent**, not the existence of implemented syntax or validated compiler integration. No new `0s60...` literal is initially needed: strings are parsed only through an explicit function.

### F. SAGE, PCIR, ACO, PITEL, PMIR and native code

**SAGE / SKM / VSJ**
- Establish destination integer type, admissible level type/range, explicit conversions and result error domain.
- Check `parse60` on constant inputs at compile time when allowed, recording value and canonicality as verifiable facts; reject invalid const expressions or represent their recoverable errors in accordance with const rules.
- Treat Fibonacci identities as mathematical propositions, not overflow proofs. Checked overflow, input validation, resource failure and effect obligations remain visible.
- Carry per-call provenance and proof records when specializing on known `level`, known `x` or constrained ranges.

**PCIR**
- Preferred baseline lowering uses existing typed checked arithmetic, comparisons, result constructors, bounded control flow, and source spans. It MUST be legal without a custom SEXAFIB opcode.
- Optional intrinsic nodes `sex60.parse.checked`, `sex60.format_into`, `sexafib.coefficient.checked`, and `sexafib.scale.checked` require type, error-order, budget and reference-interpreter semantics, verified both before and after every optimization batch.
- When proven safe and profitable, constant factors may be folded or a checked multiply may be strength-reduced without changing outcomes, resource limits or error behavior.

**ACO / PITEL / POLR**
- ACO may propose recurrence reductions, fast-doubling or constant specializations but only after SAGE/VSJ establishes legality under checked semantics. PITEL prioritizes bounded analysis; POLR chooses among verified routes. Heuristics cannot silently relax checks.

**PMIR / Tier-1 Windows x86-64**
- Target-aware lowering uses checked 64-bit multiplication and overflow branches where applicable. Wider integer support may use compiler-owned multiword routines while preserving full-width semantics.
- No external assembler, foreign compiler, mandatory interpreter/VM, or compulsory heap is introduced. Const folding and runtime native execution require differential equivalence.

**Capsules / Chains**
- Parsing or scaling confers no new capability authority. Crossing an isolated Capsule still uses the existing declared typed mediation interface. A scale transform in a Chain is a pure stage with its failures explicitly propagated; stage fusion must preserve mediation and observable failures.

### G. Required qualification gates

| Gate | Pass criterion |
|---|---|
| SF60-01 | Canonical parse/format round-trip for boundary and random representable values. |
| SF60-02 | Reject noncanonical groups, out-of-range digits, malformed signs, empty inputs, and whitespace. |
| SF60-03 | Verify `"2:30" = 150`, `S_4(150) = 72000`, `format60(72000) = "20:00:00"`. |
| SF60-04 | Compare coefficients for at least levels 0–30 against independent Fibonacci values. |
| SF60-05 | Verify checked overflow for output width boundaries and huge levels; no modular wrap in checked helpers. |
| SF60-06 | Prove deterministic and bounded error behavior for invalid and resource-excessive inputs. |
| SF60-07 | Check const evaluation, SAGE facts, PCIR reference execution, optimized PCIR and native results agree. |
| SF60-08 | Verify Edition-2026 regression suite remains byte/semantic compatible under the original edition. |
| SF60-09 | Verify reproducible build artifacts, source spans and no accidental higher-tier library dependency. |
| SF60-10 | Verify no authority/mediation bypass from optimized SEXAFIB stages inside Capsules/Chains. |
| SF60-11 | Verify all supported `T` widths and signed minimum handling on Tier-1 and published secondary targets. |
| SF60-12 | Verify `-O0`/`-O3` equivalence with typed result and trap/effect ordering. |

These gates are **additional**, not replacements for the original project's 88 conformance gates. No gate is considered passed until implemented, executed and independently recorded.

### H. Deliberately deferred: Fibonacci-weighted positions

`W_n = 60^n F_(n+2)` is a mathematically valid family of weights, but the naive digit-weighted scheme with sexagesimal digits `0..59` **is not an ordinary complete radix-60 representation**. It has gaps, including values `60..119` when its first two place weights are `1` and `120`. Therefore it MUST NOT be sold as a universally decodable, unique numeral representation without additional coding/canonicalization rules. It remains an explicitly separate research track, `sexafib.weighted_positions`, with no grammar or ABI commitment.

### I. Engineering integration order

1. Integrate this addendum into the 2027 feature register and §16 numerical extensions, explicitly edition-gated and marked proposed.
2. Qualify a no-allocation unsigned/signed fixed-width library using typed results and rigorous parse/format tests.
3. Implement checked coefficient/scale operations and reproducible compiler constant evaluation.
4. Wire SAGE typed facts, PCIR reference lowering, and differential native tests.
5. Optionally introduce proven intrinsics after profiling; integrate wider `bitint<N>`/`ubitint<N>` support.
6. Update conformance gate inventory and release reports before claiming feature support.

**Status boundary:** This addendum defines a feature and includes a separately tested C++23 reference implementation for one narrow type profile. It does **not** modify or certify a Paracine compiler executable, and it does not establish that `.pcn` example code is presently runnable.
