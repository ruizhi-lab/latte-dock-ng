#!/usr/bin/env bash
# Shared tracked-QML inventory for syntax and deep lint.
#
# Keep fixtures and help examples in lint coverage. Exclude historical run
# evidence so the same inventory command also works on older checkouts.
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "usage: qmllint-files.sh GIT_ROOT" >&2
    exit 2
fi

git -C "$1" ls-files -- '*.qml' ':(exclude)docs/modernization-results/**'
