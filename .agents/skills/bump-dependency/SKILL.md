---
name: bump-dependency
description: Use when updating a pinned git submodule in external/ or tests/vendor/ to a new stable release tag.
---

# Bump a Pinned Submodule

Every submodule in `.gitmodules` is pinned by its gitlink to a stable release tag named by `tag =`.

## Steps

1. Fetch tags inside the target submodule (`external/angelscript-engine` or `tests/vendor/doctest`) and check out the stable tag (no `-rc`, `-beta`, `-alpha`, `-dev`, `-pre`, `-snapshot`):
   ```sh
   git -C <submodule-path> fetch --tags
   git -C <submodule-path> checkout <tag>
   ```
   Expected result: `<submodule-path>` HEAD points to the peeled commit of `<tag>`.
2. Update `tag = <tag>` under `[submodule "<submodule-path>"]` in `.gitmodules`, then stage the submodule and `.gitmodules` together (`git add <submodule-path> .gitmodules`): the gate reads the staged state, and fails while the checkout and the staged gitlink differ.
3. Run the pin gate from the repository root (an exception in `scripts/submodule-pins.json` needs a nonblank reason and skips every check for its path):
   ```sh
   python scripts/check-submodule-pins.py --report
   ```
   Expected result: exit code `0`, printing `ok   <submodule-path>: <tag>` for every submodule.
4. Rebuild and run CTest using the `build-and-test` skill:
   ```sh
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ctest --test-dir build --output-on-failure
   ```
   Expected result: clean build and all CTest cases passing.

## Rules

- Never run `git submodule update --remote`.
- Never edit files inside `external/` or `tests/vendor/`.
- Only use `scripts/submodule-pins.json` (`{"<submodule-path>": "<reason>"}`) for an explicit, justified exception.
- Only the user commits or pushes the updated gitlink and `.gitmodules`.
