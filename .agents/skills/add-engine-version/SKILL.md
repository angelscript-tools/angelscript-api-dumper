---
name: add-engine-version
description: Use when adding an AngelScript release to the CI build matrix, compatibility table, and changelog.
---

# Add an AngelScript Release

## Steps

1. Verify `external/angelscript-engine` prepares and builds the release:
   ```sh
   python external/angelscript-engine/scripts/prepare-sdk.py <version> --out build/sdk
   ```
   Expected result: exit code `0` and the SDK directory printed on the last line (if not pinned in `angelscript-engine`, bump `external/angelscript-engine` first via `bump-dependency`).
2. Build and run the dumper tests against that SDK:
   ```sh
   cmake -S . -B build-<version> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DANGELSCRIPT_SDK=<sdk-dir>
   cmake --build build-<version>
   ctest --test-dir build-<version> --output-on-failure
   ```
   Expected result: zero warnings and `angelscript-api-dumper-tests` passing.
3. Add `'<version>'` to `jobs.build.strategy.matrix.engine` in `.github/workflows/ci.yml` (exclude `macos-15` if `< 2.37.0` or unsupported per `angelscript-engine/docs/ENGINE_VERSIONS.md`).
4. Add or update the release row in the Compatibility table of both `README.md` and `docs/README.es.md` with only observed status (`yes`, `partial`, `no`, or `unverified` until measured in CI).
5. Add a bullet under `## [Unreleased]` in `CHANGELOG.md`.

## Rules

- Never claim a release is verified unless you read its `angelscript.h` and ran the build and tests on it.
- Keep `README.md` and `docs/README.es.md` in sync.
- Never edit files inside `external/angelscript-engine/`.
