---
name: release
description: Use when preparing a version bump and changelog entry for an angelscript-api-dumper release.
---

# Prepare a Release

## Steps

1. Update the version in `CMakeLists.txt`:
   `project(angelscript-api-dumper VERSION X.Y.Z LANGUAGES CXX)`
2. Move `[Unreleased]` notes in `CHANGELOG.md` into a new `## [X.Y.Z] - YYYY-MM-DD` section (Keep a Changelog format: `### Added`, `### Changed`, `### Fixed`) ending with:
   `**Full Changelog**: https://github.com/angelscript-tools/angelscript-api-dumper/compare/v<prev>...vX.Y.Z`
   (or `https://github.com/angelscript-tools/angelscript-api-dumper/releases/tag/vX.Y.Z` for the first release).
3. Verify the submodule pin gate and test build pass locally:
   ```sh
   python scripts/check-submodule-pins.py --report
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ctest --test-dir build --output-on-failure
   ```
   Expected result: exit code `0` from the pin gate and `angelscript-api-dumper-tests` passing.
4. Hand off to the user to commit, tag `vX.Y.Z`, and push.

## Rules

- Never run `git commit`, `git tag`, or `git push`; only the user commits, tags, or pushes.
- Keep `CHANGELOG.md` free of personal paths, emails, or usernames.
- Keep `README.md` and `docs/README.es.md` in sync if documentation changed.
