# Changelog

All notable changes to this project are documented in this file. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

## [0.2.0] - 2026-11-28

### Added

- `as_api_dumper::Alignment`, `as_api_dumper::DumpOptions`, and four-argument `Dump` overloads for `std::FILE*` and `std::ostream&` to control indentation, brace placement, trailing blank line, and `&`/`@` alignment while keeping default output byte-identical.
- Layout and alignment unit tests in `tests/host.cpp`, `--layout` support in `--dump`, and layout goldens `tests/golden/host.left.as.predefined` and `tests/golden/host.attach.as.predefined`.
- `--format-golden` mode in `tests/lsp-check/check.mjs` and CI steps in `.github/workflows/ci.yml` to compare layout goldens against `angel_lsp` `textDocument/formatting`.

**Full Changelog**: https://github.com/angelscript-tools/angelscript-api-dumper/compare/v0.1.0...v0.2.0

## [0.1.0] - 2026-11-28

### Added

- Header-only C++20 API dumper in `include/angelscript-api-dumper/api_dumper.hpp` (`as_api_dumper::Baseline`, `Capture`, and `Dump` overloads for `std::FILE*` and `std::ostream&`), extracted from `angelscript-cli`'s `DumpRegistry.h` with `#if ANGELSCRIPT_VERSION >= 23900` guards for AngelScript 2.31.0+.
- CMake `INTERFACE` target `angelscript-api-dumper` (`angelscript-api-dumper::angelscript-api-dumper`) and test suite (`tests/host.cpp`, `tests/golden/host.as.predefined`) built via `external/angelscript-engine`.
- GitHub Actions CI matrix across AngelScript `2.31.0`, `2.33.0`, `2.35.1`, `2.36.1`, `2.37.0`, `2.38.0`, and `2.39.0`, submodule pin verification (`scripts/check-submodule-pins.py`), an `angel_lsp --convert-config` smoke check, and a check that AngelLSP (through angelscript-mcp) reads the dumped stub.
- English and Spanish READMEs (`README.md`, `docs/README.es.md`), contributing guide, style configurations, `AGENTS.md`, and `.agents/skills/`.
- Verified against AngelScript 2.31.0, 2.33.0, 2.35.1, 2.36.1, 2.37.0, 2.38.0 and 2.39.0 on MSVC x64 with `/W4 /WX`; enum values use `int` before 2.39.0, where `asITypeInfo::GetEnumValueByIndex` takes a 64-bit value.

**Full Changelog**: https://github.com/angelscript-tools/angelscript-api-dumper/commits/v0.1.0
