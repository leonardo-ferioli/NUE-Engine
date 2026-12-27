#!/usr/bin/env bash
# single_steps.sh <folder>: the processor against SingleStepTests/m68000 (MIT), 127 files with 2,500 steps each, about 140 MB. Fetches them into <folder> at a fixed commit unless they are there, builds the module alone and runs
# the one test that wants them. For the job that runs other projects' suites (src/legacy/sh/ci/suites.sh); from the root of the repository, on Linux with clang and ninja.
set -euo pipefail
folder=$1
commit=64b253116a3de04aaac4346c43680960dc9b67e5
steps="$folder/m68000-$commit/v1"
if [ ! -d "$steps" ]; then
    mkdir -p "$folder"
    curl -fsSL --retry 3 "https://github.com/SingleStepTests/m68000/archive/$commit.tar.gz" | tar -xz -C "$folder"
fi
build=build/m68k-single-steps
cmake --preset linux-x64 -B "$build" -DNUE_BACKEND_SDL3=OFF -DNUE_BUILD_SAMPLES=OFF -DNUE_INSTALL=OFF -DNUE_WITH_LEGACY_M68K=ON
cmake --build "$build" --target nue_test_legacy_m68k_single_steps
NUE_M68K_STEPS="$(cd "$steps" && pwd)" ctest --test-dir "$build" -R '^nue_test_legacy_m68k_single_steps$' --no-tests=error --output-on-failure
