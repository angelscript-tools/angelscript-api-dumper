---
name: build-and-test
description: Use when configuring, building, or running the angelscript-api-dumper test suite against the default or a specific AngelScript SDK.
---

# Build and Test

Run all commands from the repository root. Requires a C++20 compiler, CMake 3.21+, Ninja, and Python 3.

## Default Build (AngelScript 2.39.0)

1. Initialize submodules (never use `--remote`):
   ```sh
   git submodule update --init
   ```
2. Configure, build, and run CTest:
   ```sh
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ctest --test-dir build --output-on-failure
   ```
   Expected result: zero warnings (`/W4 /WX` on MSVC, `-Wall -Wextra -Werror` elsewhere) and `angelscript-api-dumper-tests` passing.

## Specific AngelScript Release

1. Prepare the target SDK (for example `2.36.1`):
   ```sh
   python external/angelscript-engine/scripts/prepare-sdk.py <version> --out build/sdk
   ```
2. Configure with `-DANGELSCRIPT_SDK=<printed path>`, build, and run CTest:
   ```sh
   cmake -S . -B build-<version> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DANGELSCRIPT_SDK=<sdk-dir>
   cmake --build build-<version>
   ctest --test-dir build-<version> --output-on-failure
   ```

## Check the Dump with AngelLSP

CI dumps the host API with the 2.39.0 test host and loads it into `angel_lsp` through angelscript-mcp. Locally, with an `angel_lsp` executable and Node.js 20 or later:

```sh
cd tests/lsp-check && npm install
node check.mjs <path to angel_lsp> ../golden/host.as.predefined
```
Expected result: `good.as: No problems found.` and an `E111 Undefined identifier 'missingHostFunction'` error for `bad.as`, then exit code 0.

## Regenerating the Golden Stub

```sh
./build/bin/angelscript_api_dumper_tests --dump tests/golden/host.as.predefined
```
Expected result: `tests/golden/host.as.predefined` updated with LF line endings for `git diff` review.

## Rules

- Never edit files inside `external/` or `tests/vendor/`.
- Never commit `build/` directories or personal paths.
