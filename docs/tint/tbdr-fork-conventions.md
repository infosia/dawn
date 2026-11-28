# Tint TBDR fork conventions (`feature/tiled`)

This branch is a fork of Dawn/Tint that extends backend coverage for tile-based
deferred rendering (TBDR) shader features. This document records the conventions
that keep the fork **easy to rebase on upstream Dawn** and enumerates every point
where the fork diverges from upstream. The design rationale lives in `TILED.md`
(repo root); this file is the operational rebase aid.

## The `tint-tbdr:` marker convention

Every edit to an **upstream-shared file** is fenced with a pair of marker
comments:

```cpp
// tint-tbdr: begin <tag>
... fork code ...
// tint-tbdr: end <tag>
```

`core.def` uses the same markers with `//` line comments. A single command
enumerates the entire divergence surface:

```sh
git grep -n "tint-tbdr:"
```

Rules:

1. **Shared files carry only minimal, additive, marker-fenced wiring.** Bulk
   logic lives in **fork-only files** (no upstream counterpart), which need only
   a single file-level marker.
2. **Additive `Options` fields only** — no wrapper option structs.
3. **Generated files are never hand-edited** and never marker-fenced; they are
   reproduced mechanically (see below) and committed separately.
4. **No panics / no new ICEs on normal paths.** Unsupported shapes return
   `Failure(...)`; backends that previously rejected a construct with a clean
   `Failure` must not regress to an ICE.

## Divergence map

### Fork-only files (no upstream counterpart)

| File | Purpose |
|------|---------|
| `src/tint/lang/msl/writer/raise/input_attachment.h` | MSL input-attachment lowering transform — interface |
| `src/tint/lang/msl/writer/raise/input_attachment.cc` | MSL input-attachment lowering transform — implementation |
| `src/tint/lang/msl/writer/raise/input_attachment_test.cc` | unit tests for the above |

### Marker-fenced edits to upstream-shared files

| File | Marker tag(s) | What |
|------|---------------|------|
| `src/tint/lang/msl/writer/common/options.h` | `input_attachment-msl` | `input_attachment_to_color_index` option + reflection |
| `src/tint/lang/msl/writer/writer.cc` | `input_attachment-msl` | remove the blanket rejection; validate per-attachment color slot in `CanGenerate` |
| `src/tint/lang/msl/writer/writer_fuzz.cc` | `input_attachment-msl` | populate the color-index map so the fuzzer exercises the path |
| `src/tint/lang/msl/writer/raise/raise.cc` | `input_attachment-msl` | run the new transform before BindingRemapper/ShaderIO/ModuleScopeVars |
| `src/tint/lang/msl/writer/writer_test.cc` | `input_attachment-msl` | writer-level tests (`[[color(N)]]` output, missing-slot failure) |
| `src/tint/lang/core/core.def` | `spirv-msaa-input-attachment-overload` | 2-arg `inputAttachmentLoad(ia, sample_index)` overload (core IR table) — **must be paired with the `wgsl.def` entry below** |
| `src/tint/lang/wgsl/wgsl.def` | `spirv-msaa-input-attachment-overload` | same 2-arg overload in the **WGSL frontend/resolver table** (see the gotcha below) |
| `src/tint/lang/wgsl/resolver/input_attachments_extension_test.cc` | `spirv-msaa-input-attachment-overload` | resolver tests for the 1-arg and 2-arg forms |
| `src/tint/lang/spirv/writer/common/options.h` | `spirv-msaa-input-attachment-option`, `…-option-reflect`, `…-per-binding-option`, `…-per-binding-option-reflect`, `…-per-binding-include` | `multisampled_input_attachment` module-wide flag and the per-binding `multisampled_input_attachments` list, with reflection |
| `src/tint/lang/spirv/writer/raise/builtin_polyfill.h` | `spirv-msaa-input-attachment-config`, `…-per-binding-config`, `…-per-binding-resolve`, `…-per-binding-include` | `PolyfillConfig` flag and variable set; `MultisampledInputAttachmentVars`, `ResolveInputAttachmentSampling` (with `check_unreached`) and its result types |
| `src/tint/lang/spirv/writer/raise/raise.cc` | `spirv-msaa-input-attachment-config`, `…-per-binding-config`, `…-per-binding-remap` | thread the flag into the polyfill config; select the multisampled variables with `MultisampledInputAttachmentVars` before `BindingRemapper` and pass that variable set |
| `src/tint/lang/spirv/writer/raise/builtin_polyfill.cc` | `…-type-param`, `…-replacement-callsite`, `…-load`, `…-sample-operand`, `…-per-binding-include`, `…-per-binding-resolve`, `…-per-binding-state` | per-value multisampling through `ImageFromTexture`/`ReplacementType`; the per-variable resolver; multisampled `SubpassData` image; emit `Sample` operand |
| `src/tint/lang/spirv/writer/writer.cc` | `spirv-msaa-input-attachment-can-generate` | per-call arity check against the resolved attachment, and the mixed-parameter shape, with clean `Failure`s (prevents an ICE) |
| `src/tint/lang/spirv/writer/raise/builtin_polyfill_test.cc` | `spirv-msaa-input-attachment-test`, `…-per-binding-test` | multisampled lowering tests, module-wide and per binding |
| `src/tint/lang/spirv/writer/writer_test.cc` | `spirv-msaa-input-attachment-can-generate-test`, `…-per-binding-can-generate-test` | arity and mixed-shape failure tests; per-binding SPIR-V output |

### Generated files (reproduce, never hand-edit)

These are regenerated by `./tools/run gen` from the sources above and are kept in
**separate mechanical commits**:

- `src/tint/lang/core/intrinsic/data.cc` — core intrinsic table (from `core.def`).
- `src/tint/lang/wgsl/intrinsic/data.cc` — WGSL frontend/resolver intrinsic table
  (from `wgsl.def`).
- `test/tint/builtins/gen/{var,literal}/inputAttachmentLoad/*` — builtin-gen test
  fixtures and their `.expected.*` files. New overloads in `wgsl.def` auto-create
  fixtures via `./tools/run gen`; regenerate their expectations with
  `./tools/run tests --generate-expected` (WGSL round-trip passes) and
  `--generate-skip` (other backends SKIP without the required option/color map).
- `src/tint/lang/msl/writer/raise/BUILD.{gn,cmake,bazel}` — build file lists
  (from the directory scan that picks up the new fork-only files).

After adding/renaming source files or editing `core.def`/`wgsl.def`, run
`./tools/run gen` (needs Go + network; its Go build cache lives outside the
sandbox — redirect it with `GOCACHE=$PWD/out/.gocache` to run under a sandbox).

### Gotcha: builtins live in **two** intrinsic tables

`inputAttachmentLoad` (and every other WGSL builtin) is declared in **both**
`src/tint/lang/core/core.def` (the core IR table the backends consume) **and**
`src/tint/lang/wgsl/wgsl.def` (the table the WGSL **resolver** consumes). A new
overload added to only one table silently half-works: editing just `core.def`
makes the backend lowering accept the call but the **resolver rejects it** in
real WGSL (the call never reaches IR); editing just `wgsl.def` resolves the call
but the backend cannot lower it. **Always update both `.def` files together and
regenerate both `intrinsic/data.cc` tables.** Note that backend transform unit
tests build IR directly and bypass the resolver, so they will not catch a
missing `wgsl.def` overload — cover new overloads with a resolver test too.

## Scope

- **In scope:** MSL `input_attachment` → `[[color(N)]]`; SPIR-V MSAA
  `input_attachment`.
- **Deferred / out of scope:** the GLSL and HLSL backends; depth/stencil-aspect
  subpass inputs; MSL MSAA subpass input (Metal exposes the sample via
  `[[sample_id]]`, not an explicit index).

## Rebasing on upstream Dawn

1. `git grep -n "tint-tbdr:"` to list every divergence point.
2. Re-apply the marker-fenced hunks; the fork-only files usually apply cleanly.
3. Drop the generated-file commits and re-run `./tools/run gen` to reproduce
   them against the new upstream base.
4. Rebuild with `-j 1` (high parallelism exhausts memory on the dev machine) and
   run `--gtest_filter='*InputAttachment*'` plus the `*Msl*` / `*Spirv*` suites.
