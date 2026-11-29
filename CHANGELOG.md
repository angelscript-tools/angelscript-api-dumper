# Changelog

All notable changes to this project are documented in this file. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

## [0.1.0] - 2026-11-28

### Added

- Header-only C++20 API dumper in `include/angelscript-api-dumper/api_dumper.hpp` (`as_api_dumper::Baseline`, `Capture`, and `Dump` overloads for `std::FILE*` and `std::ostream&`), extracted from `angelscript-cli`'s `DumpRegistry.h` with `#if ANGELSCRIPT_VERSION >= 23900` guards for AngelScript 2.31.0+.
- CMake `INTERFACE` target `angelscript-api-dumper` (`angelscript-api-dumper::angelscript-api-dumper`) and test suite (`tests/host.cpp`, `tests/golden/host.as.predefined`) built via `external/angelscript-engine`.
- GitHub Actions CI matrix across AngelScript `2.31.0`, `2.33.0`, `2.35.1`, `2.36.1`, `2.37.0`, `2.38.0`, and `2.39.0`, submodule pin verification (`scripts/check-submodule-pins.py`), an `angel_lsp --convert-config` smoke check, and a check that AngelLSP (through angelscript-mcp) reads the dumped stub.
- English and Spanish READMEs (`README.md`, `docs/README.es.md`), contributing guide, style configurations, `AGENTS.md`, and `.agents/skills/`.
- Verified against AngelScript 2.31.0, 2.33.0, 2.35.1, 2.36.1, 2.37.0, 2.38.0 and 2.39.0 on MSVC x64 with `/W4 /WX`; enum values use `int` before 2.39.0, where `asITypeInfo::GetEnumValueByIndex` takes a 64-bit value.

**Full Changelog**: https://github.com/angelscript-tools/angelscript-api-dumper/commits/v0.1.0
