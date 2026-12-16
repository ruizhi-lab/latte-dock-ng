#!/usr/bin/env bash
# Local QML development gate for use before pushing changes.
#
# It runs the syntax gate, verifies that the tracked QML file set matches
# docs/qmllint-baseline.json, and compares deep lint diagnostics against a
# local reference captured from the same toolchain. The local reference lets
# development catch new diagnostics even when the local qmllint version differs
# from the reviewed CI baseline fingerprint.
#
# Usage:
#   scripts/qmllint-local-check.sh [BUILD_DIR] --record
#   scripts/qmllint-local-check.sh [BUILD_DIR]
#
# Record the reference on a clean QML tree before editing. The reference lives
# in BUILD_DIR/qmllint-local-reference.json and must be regenerated after
# changing build directories or toolchains.

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="$root/build/modernization/gcc-debug"
mode="compare"

for arg in "$@"; do
    case "$arg" in
        --record)
            mode="record"
            ;;
        --help|-h)
            sed -n '2,16p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *)
            build_dir="$arg"
            ;;
    esac
done

cd "$root"
reference="$build_dir/qmllint-local-reference.json"
current="$build_dir/qmllint-baseline/current.json"

if [[ "$mode" == "record" ]]; then
    if [[ -n "$(git status --porcelain -- '*.qml')" ]]; then
        echo "error: record the local reference on a clean QML tree" >&2
        exit 2
    fi
fi

bash "$root/scripts/qmllint.sh"

if [[ "$mode" == "record" ]]; then
    bash "$root/scripts/qmllint-deep.sh" "$build_dir" --no-baseline
    cp "$current" "$reference"
    echo "qmllint-local-check: recorded $reference"
    exit 0
fi

if [[ ! -f "$reference" ]]; then
    echo "error: local QML reference is missing: $reference" >&2
    echo "Record it on a clean tree first: scripts/qmllint-local-check.sh $build_dir --record" >&2
    exit 2
fi

bash "$root/scripts/qmllint-deep.sh" "$build_dir" --no-baseline

python3 "$root/scripts/qmllint-baseline.py" compare \
    --baseline "$reference" \
    --current "$current" \
    --output "$build_dir/qmllint-baseline/local-comparison.json"
