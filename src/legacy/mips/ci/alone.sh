#!/usr/bin/env bash
# alone.sh <preset>: configures, builds and tests every module of src/legacy/mips/consoles.cmake with nothing but its own option, each in a build folder of its own. Shows that a module needs what it
# declares and nothing else. raster_bgfx has a job of its own (it needs the bgfx submodule).
set -u
preset=$1
modules=$(sed -n 's/^nue_legacy_declare(\([a-z0-9_]*\) .*/\1/p' src/legacy/mips/consoles.cmake | grep -v '^raster_bgfx$')
launcher=()
if command -v ccache > /dev/null; then launcher=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache); fi
failed=()
for id in $modules; do
    echo "::group::$id"
    folder=build/alone-$id
    option=NUE_WITH_LEGACY_$(echo "$id" | tr '[:lower:]' '[:upper:]')
    if cmake --preset "$preset" -B "$folder" -DNUE_BACKEND_SDL3=OFF -DNUE_BUILD_SAMPLES=OFF -DNUE_INSTALL=OFF "${launcher[@]}" "-D$option=ON" > "$id.log" 2>&1 \
        && cmake --build "$folder" --target nue_legacy_mips_everything >> "$id.log" 2>&1 \
        && ctest --test-dir "$folder" -R "^nue_test_legacy_${id}_" --output-on-failure >> "$id.log" 2>&1; then
        tail -n 4 "$id.log"
        echo "::endgroup::"
        echo "ok      $id  ($(grep -c 'Passed' "$id.log") tests)"
    else
        echo "::endgroup::"
        echo "FAILED  $id"
        tail -n 60 "$id.log"
        failed+=("$id")
    fi
    rm -rf "$folder"
done
if [ ${#failed[@]} -gt 0 ]; then echo "::error::modules that do not stand alone: ${failed[*]}"; exit 1; fi
