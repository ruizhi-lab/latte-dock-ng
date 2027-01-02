#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Publish a staged shared-prefix installation atomically and optionally roll back.
# Invoked by install.sh via: run_as_root bash -s -- <staged_prefix> <prefix> <work_dir> <clean> [package_guard] < <this script>

set -euo pipefail
staged_prefix="$1"
prefix="$2"
work_dir="$3"
clean="$4"
manifest="share/latte-dock-ng/install-manifest.txt"
mkdir -p "$prefix" "$work_dir/previous-files"

list_files() {
    local list="$1"
    local path parent
    [[ -f "$list" ]] || return 0
    while IFS= read -r path || [[ -n "$path" ]]; do
        [[ "$path" == "$prefix"/* && "${path##*/}" != "." && "${path##*/}" != ".." ]] || continue
        parent="$(realpath -m -- "${path%/*}")"
        case "$parent" in
            "$prefix"|"$prefix"/*) printf '%s\n' "${path#"$prefix"/}" ;;
            *) echo "Error: install path escapes the prefix: $path" >&2; return 1 ;;
        esac
    done < "$list" | LC_ALL=C sort -u
}

list_files "$staged_prefix/$manifest" > "$work_dir/new-list"
list_files "$prefix/$manifest" > "$work_dir/old-list"
if [[ "$clean" == "true" ]]; then
    LC_ALL=C comm -23 "$work_dir/old-list" "$work_dir/new-list" > "$work_dir/obsolete-list"
else
    : > "$work_dir/obsolete-list"
fi

# Snapshot every affected file before publishing any part of the new build.
LC_ALL=C sort -u "$work_dir/new-list" "$work_dir/obsolete-list" > "$work_dir/affected-list"
if [[ -n "$5" ]]; then
    # shellcheck disable=SC1090
    source "$5"
    while IFS= read -r path; do
        if [[ "$clean" != "true" && ! -e "$staged_prefix/$path" && ! -L "$staged_prefix/$path" ]]; then
            continue
        fi
        destination="$prefix/$path"
        parent="$(realpath -m -- "${destination%/*}")"
        printf '%s\n' "$destination" "$parent/${destination##*/}"
    done < "$work_dir/affected-list" > "$work_dir/package-check-list"
    if ! owned_paths="$(find_package_owned_paths "$work_dir/package-check-list")"; then
        echo "Error: could not check package ownership under $prefix." >&2
        exit 1
    fi
    if [[ -n "$owned_paths" ]]; then
        printf 'Error: package-managed install paths:\n%s\n' "$owned_paths" >&2
        exit 1
    fi
fi
cd "$prefix"
while IFS= read -r path; do
    if [[ -e "$path" || -L "$path" ]]; then
        if [[ ! -f "$path" && ! -L "$path" ]]; then
            echo "Error: install target is not a file: $prefix/$path" >&2
            exit 1
        fi
        cp -a --parents -- "$path" "$work_dir/previous-files"
    fi
done < "$work_dir/affected-list"

rollback() {
    local status=$?
    local restore_failed=false
    trap - EXIT
    if ((status != 0)); then
        echo "Info: restoring the previous installation." >&2
        while IFS= read -r path; do
            if [[ -e "$work_dir/previous-files/$path" || -L "$work_dir/previous-files/$path" ]]; then
                cp -a --remove-destination -- "$work_dir/previous-files/$path" "$path" || restore_failed=true
            else
                rm -f -- "$path" || restore_failed=true
            fi
        done < "$work_dir/affected-list"
        if [[ "$restore_failed" == true ]]; then
            touch "$work_dir/retain-backup"
            echo "Error: restore failed. Backup files remain in $work_dir." >&2
        fi
    fi
    exit "$status"
}

trap rollback EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
while IFS= read -r path; do
    if [[ ! -e "$staged_prefix/$path" && ! -L "$staged_prefix/$path" ]]; then
        continue
    fi
    if [[ "$path" == */* && ! -d "${path%/*}" ]]; then
        mkdir -p -- "${path%/*}"
    fi
    cp -a --remove-destination --no-preserve=ownership -- "$staged_prefix/$path" "$path"
done < "$work_dir/new-list"
while IFS= read -r path; do
    rm -f -- "$path"
done < "$work_dir/obsolete-list"
