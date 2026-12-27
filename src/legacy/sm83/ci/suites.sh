#!/usr/bin/env bash
# suites.sh <folder>: the tests of other projects for the Game Boy's processor. Fetches them at a fixed commit into <folder>, unless they are there, builds what runs them and nothing else, and runs them. At its end
# the same for the consoles, if suites_consoles.sh is beside this file. Called from the root of the repository by the job `suites` of .github/workflows/legacy-sh8.yml; Linux. See README.md.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repository=$(cd "$here/../../../.." && pwd)
mkdir -p "$1"
suites=$(cd "$1" && pwd)

# ---- SingleStepTests/sm83, MIT: 500 files with 1,000 cases each, 160 MB of JSON
commit=f9c30210245dd691661db39f5ace022c465ecc2f
vectors=$suites/SingleStepTests__sm83-$commit
if [ ! -f "$vectors/.complete" ]; then
    rm -rf "$vectors"
    git init -q "$vectors"
    git -C "$vectors" fetch -q --depth 1 https://github.com/SingleStepTests/sm83.git "$commit"
    git -C "$vectors" checkout -q FETCH_HEAD
    rm -rf "$vectors/.git"                      # what is kept for the next run is the files
    touch "$vectors/.complete"
fi

cd "$repository"
mkdir -p build
build=build/suites-sm83
cmake --preset linux-x64 -B "$build" -DNUE_BACKEND_SDL3=OFF -DNUE_BUILD_SAMPLES=OFF -DNUE_INSTALL=OFF -DNUE_WITH_LEGACY_SM83=ON > "$build.log" 2>&1 || { cat "$build.log"; exit 1; }
cmake --build "$build" --target nue_test_legacy_sm83_vectors
runner=$(find "$build" -name nue_test_legacy_sm83_vectors -type f | head -n 1)
code=0
"$runner" "$vectors/v1" || code=$?
if [ "$code" != 0 ]; then echo "::error::SingleStepTests/sm83: exit code $code"; fi

if [ -f "$here/suites_consoles.sh" ]; then
    bash "$here/suites_consoles.sh" "$suites" || code=$?
fi
exit "$code"
