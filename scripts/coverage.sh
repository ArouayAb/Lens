#!/usr/bin/env bash
# Builds the project instrumented, runs the tests of some layers and prints which lines of internal/ they ran, per file.
# Uses clang's source-based coverage (llvm-cov, llvm-profdata: Xcode's command line tools have them).
#
# Usage: scripts/coverage.sh [layer ...]      layers: unit integration api (default: unit)
#        scripts/coverage.sh unit integration  -> lines run by either layer
# Output: a table (file, lines, covered, percent) and the HTML report in build-coverage/html/index.html
set -euo pipefail

cd "$(dirname "$0")/.."
layers=("$@")
[ ${#layers[@]} -gt 0 ] || layers=(unit)
dir=build-coverage

cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DLENS_COVERAGE=ON >/dev/null
cmake --build "$dir" >/dev/null

rm -rf "$dir/prof" && mkdir -p "$dir/prof"
label_regex=$(IFS='|'; echo "${layers[*]}")
LLVM_PROFILE_FILE="$PWD/$dir/prof/%p-%m.profraw" ctest --test-dir "$dir" -L "^(${label_regex})$" -j8 --output-on-failure >/dev/null || {
    echo "some tests failed; the report below is incomplete" >&2
}

xcrun llvm-profdata merge -sparse "$dir"/prof/*.profraw -o "$dir/prof/all.profdata"
objects=()
for layer in "${layers[@]}"; do
    case "$layer" in
        unit) objects+=("$dir/tests/lens_unit_tests") ;;
        integration) objects+=("$dir/tests/lens_integration_tests") ;;
        api) objects+=("$dir/tests/lens_api_tests") ;;
    esac
done
args=("${objects[0]}")
for object in "${objects[@]:1}"; do args+=(-object "$object"); done

xcrun llvm-cov report "${args[@]}" -instr-profile="$dir/prof/all.profdata" -ignore-filename-regex='(_deps|/tests/|/usr/|generated)' \
    -show-functions=false | sed -E 's|'"$PWD"'/||' | awk 'NR<3 || /internal\/|include\/|TOTAL|Filename/'
xcrun llvm-cov show "${args[@]}" -instr-profile="$dir/prof/all.profdata" -ignore-filename-regex='(_deps|/tests/|/usr/|generated)' \
    -format=html -output-dir="$dir/html" >/dev/null 2>&1 || true
echo "HTML report: $dir/html/index.html"
