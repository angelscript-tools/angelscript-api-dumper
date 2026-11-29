# AngelScript API Dumper

**[English](README.md)** | **[Español](docs/README.es.md)**

[![CI](https://github.com/angelscript-tools/angelscript-api-dumper/actions/workflows/ci.yml/badge.svg)](https://github.com/angelscript-tools/angelscript-api-dumper/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

A header-only C++20 library that inspects a running `asIScriptEngine*` and writes every type, method, property, funcdef, typedef, enum, and global registered by the host into a `.as.predefined` stub for [AngelLSP](https://github.com/angelscript-tools/angelscript-lsp) and [angelscript-mcp](https://github.com/angelscript-tools/angelscript-mcp). Language servers and AI agents need to know the exact host API so semantic analysis, diagnostics, and completion resolve symbols without a live engine; hand-written stubs inevitably drift from what the engine actually accepts, whereas walking the engine's registration tables directly guarantees ground truth without manual maintenance. Internal symbols containing `$` (such as synthetic compiler behaviours and `$list` factories) and template-nested funcdefs (such as `array<T>::less`) are skipped so the emitted stub remains valid AngelScript syntax. Reference-type factories are not listed; see [Compatibility](#compatibility).

## Use

Copy [`include/angelscript-api-dumper/api_dumper.hpp`](include/angelscript-api-dumper/api_dumper.hpp) into your project, or add this repository as a CMake subdirectory:

```cmake
add_subdirectory(external/angelscript-api-dumper)
target_link_libraries(my_host PRIVATE angelscript-api-dumper::angelscript-api-dumper)
```

Include the header and dump the engine after registering your host API:

```cpp
#include <angelscript-api-dumper/api_dumper.hpp>
#include <cstdio>

void ExportStub(asIScriptEngine* engine)
{
    as_api_dumper::Dump(engine, stdout);
}
```

### Build and run the tests

```sh
git clone https://github.com/angelscript-tools/angelscript-api-dumper.git
cd angelscript-api-dumper
git submodule update --init
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

When `-DANGELSCRIPT_SDK=<path>` is omitted, CMake prepares AngelScript `2.39.0` via `external/angelscript-engine/scripts/prepare-sdk.py` and builds it with `external/angelscript-engine/cmake/AngelScriptEngine.cmake`.

## API

All symbols live in `namespace as_api_dumper` inside [`include/angelscript-api-dumper/api_dumper.hpp`](include/angelscript-api-dumper/api_dumper.hpp), with no global state, no escaping exceptions, and no dependency beyond `<angelscript.h>` and the C++20 standard library.

| Symbol | Purpose |
| --- | --- |
| `struct Baseline` | Stores counts of enums, typedefs, funcdefs, object types, global properties, and global functions to skip. |
| `Baseline Capture(asIScriptEngine* engine)` | Records current registration counts so a later `Dump` emits only subsequent registrations (for example, skipping standard add-ons). |
| `void Dump(asIScriptEngine* engine, std::FILE* out, const Baseline& baseline = {})` | Emits the `.as.predefined` stub to a `std::FILE*` stream. |
| `void Dump(asIScriptEngine* engine, std::ostream& out, const Baseline& baseline = {})` | Emits the `.as.predefined` stub to a `std::ostream`. |

```cpp
RegisterStdString(engine);
RegisterScriptArray(engine, true);

// Skip the standard add-ons and dump only host-specific registrations.
const as_api_dumper::Baseline baseline = as_api_dumper::Capture(engine);
RegisterGameApi(engine);

std::ofstream out("game.as.predefined", std::ios::binary);
as_api_dumper::Dump(engine, out, baseline);
```

## Compatibility

From reading `angelscript.h` and `changes2.html` in the AngelScript `2.39.0` SDK alongside [`angelscript-engine/docs/ENGINE_VERSIONS.md`](https://github.com/angelscript-tools/angelscript-engine/blob/main/docs/ENGINE_VERSIONS.md): `asITypeInfo` was introduced in `2.31.0`, and `asITypeInfo::GetUnderlyingTypeId()` was added in `2.39.0` (deprecating `GetTypedefTypeId()`). Releases older than `2.39.0` use `#if ANGELSCRIPT_VERSION >= 23900` to fall back to `GetTypedefTypeId()`. Prepared SDK headers for `2.31.0` through `2.38.0` have not yet been inspected or built locally, so those rows are marked **unverified** until CI measures them.

| AngelScript | Supported | Note |
| --- | --- | --- |
| `2.39.0` | `yes` | Built and tested: MSVC 19.5 x64 Release with `/W4 /WX`. Uses `asITypeInfo::GetUnderlyingTypeId()` and 64-bit enum values. |
| `2.38.0`, `2.37.0`, `2.36.1`, `2.35.1`, `2.33.0`, `2.31.0` | `yes` | Each built and tested the same way. Falls back to `asITypeInfo::GetTypedefTypeId()` and `int` enum values (`ANGELSCRIPT_VERSION < 23900`). |
| `2.31.1` – `2.32.0`, `2.33.1` – `2.35.0`, `2.36.0` | `unverified` | Not built; the headers of the releases around them are covered above. |
| `2.30.2` and earlier | `no` | No `asITypeInfo`. Export with AngelScript's `WriteConfigToFile` (`add_on/scripthelper`) and convert with `angel_lsp --convert-config <as_config.txt> [output.as.predefined]`. |

Reference types registered with a factory (`asBEHAVE_FACTORY`) are listed with their methods and properties but without a constructor line: the dumper reads behaviours through `GetBehaviourByIndex`, which does not return factories. `angelscript --dump-predefined` in angelscript-cli 1.4 has the same output, and the dumper keeps it byte for byte.

## Contributing

Read [CONTRIBUTING.md](CONTRIBUTING.md) before opening a pull request. [`tests/golden/host.as.predefined`](tests/golden/host.as.predefined) is generated by the test host (`angelscript_api_dumper_tests --dump tests/golden/host.as.predefined`); regenerate and diff it rather than editing it by hand.

## Related

| Project | Use |
| --- | --- |
| [angelscript-lsp](https://github.com/angelscript-tools/angelscript-lsp) | Language server and VS Code extension consuming `.as.predefined` stubs |
| [angelscript-mcp](https://github.com/angelscript-tools/angelscript-mcp) | MCP server for AI agents working with AngelScript |
| [angelscript-cli](https://github.com/angelscript-tools/angelscript-cli) | Standalone AngelScript CLI (`asc --dump-predefined`) |
| [angelscript-engine](https://github.com/angelscript-tools/angelscript-engine) | Pinned and patched SDK builds for AngelScript 2.20 to 2.39 |

## License

This repository is licensed under the [MIT License](LICENSE).
