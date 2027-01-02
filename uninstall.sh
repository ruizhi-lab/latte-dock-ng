#!/usr/bin/env bash
# Author: Ruizhi Zhong <ruizhi.zhong88@gmail.com>
# Summary: Uninstallation script for Latte Dock NG
#
# Run as root / sudo  → remove the source installation from /usr
# Run as normal user  → remove the user installation under ~/.local
# User data and autostart entries are preserved by default.

set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${script_dir}/scripts/install-common.sh"

dry_run="false"
manifest_file=""
purge_user_data="false"
legacy_user="false"
keep_install="false"
remove_kwin_glass="false"
install_mode="auto"   # auto | user | system

usage() {
    cat <<'EOF'
Usage:
  bash uninstall.sh [OPTIONS]

Install mode (auto-detected from EUID when not specified):
  --user         Remove user-local install (removes isolated Debug install first when present)
  --legacy-user  Remove the regular ~/.local user install when a Debug install is also present
  --system    Remove the source installation from /usr (requires root/sudo)

Options:
  --manifest <path>     Use a readable manifest file for a shared-prefix installation
  --keep-install        Clear caches without removing the installation
  --dry-run             Print what would be removed without deleting
  --purge-user-data     Also remove user config/layout data
  --no-purge-user-data  Keep user config/layout data; app caches are always removed
  --remove-kwin-glass   Also remove the system-wide glass KWin plugin copy (if unmanaged)
  --preserve-autostart  Keep user XDG autostart entries (default)
EOF
}

while (($# > 0)); do
    case "$1" in
        --user)          install_mode="user" ;;
        --system)        install_mode="system" ;;
        --legacy-user)   install_mode="user"; legacy_user="true" ;;
        --manifest)
            shift
            [[ -n "${1:-}" && "$1" != -* ]] || { echo "Error: --manifest requires a path." >&2; exit 2; }
            manifest_file="$1" ;;
        --manifest=*)
            manifest_file="${1#--manifest=}"
            [[ -n "$manifest_file" ]] || { echo "Error: --manifest requires a path." >&2; exit 2; } ;;
        --keep-install)       keep_install="true" ;;
        --remove-kwin-glass)   remove_kwin_glass="true" ;;
        --dry-run)            dry_run="true" ;;
        --purge-user-data)    purge_user_data="true" ;;
        --no-purge-user-data) purge_user_data="false" ;;
        --preserve-autostart) ;;
        --help|-h)            usage; exit 0 ;;
        *)
            echo "Error: unknown option '$1'." >&2; usage; exit 2 ;;
    esac
    shift
done

if [[ -n "$manifest_file" && ( ! -f "$manifest_file" || ! -r "$manifest_file" ) ]]; then
    printf 'Error: cannot read uninstall manifest: %s\n' "$manifest_file" >&2
    exit 2
fi

# ── Resolve install mode ──────────────────────────────────────────────────────
resolve_install_mode

echo "Info: uninstall mode = ${install_mode}, purge user data = ${purge_user_data}"

detect_user_homes

[[ "$dry_run" == "true" ]] && echo "Dry-run mode — no files will be deleted."

plan_system_removals="false"
removal_paths=()
removal_kinds=()

remove_file() {
    local path="$1"
    if [[ "$plan_system_removals" == "true" ]]; then
        removal_paths+=("$path")
        removal_kinds+=(remove_file)
        return
    fi
    [[ "$dry_run" == "true" ]] && { echo "rm -f -- $path"; return; }
    run_as_root rm -f -- "$path"
}

remove_tree() {
    local path="$1"
    if [[ "$plan_system_removals" == "true" ]]; then
        removal_paths+=("$path")
        removal_kinds+=(remove_tree)
        return
    fi
    [[ "$dry_run" == "true" ]] && { echo "rm -rf -- $path"; return; }
    run_as_root rm -rf -- "$path"
}

deferred_rmdirs=()
remove_dir_if_empty() {
    local path="$1"
    if [[ "$plan_system_removals" == "true" ]]; then
        removal_paths+=("$path")
        removal_kinds+=(remove_dir_if_empty)
    else
        deferred_rmdirs+=("$path")
    fi
}

# Run empty-directory candidates deepest-first after file removals so a parent
# directory is not skipped while child directories still exist.
flush_deferred_rmdirs() {
    (( ${#deferred_rmdirs[@]} > 0 )) || return 0
    local path
    while IFS= read -r path; do
        [[ -n "$path" ]] || continue
        if [[ "$dry_run" == "true" ]]; then
            echo "rmdir --ignore-fail-on-non-empty -- $path"
        else
            run_as_root rmdir --ignore-fail-on-non-empty -- "$path" 2>/dev/null || true
        fi
    done < <(printf '%s\n' "${deferred_rmdirs[@]}" | LC_ALL=C sort -u | awk '{ n = gsub(/\//, "/"); print n " " $0 }' | LC_ALL=C sort -k1,1nr -k2,2 | cut -d' ' -f2-)
    deferred_rmdirs=()
}

# User-home files are removed without sudo, as the invoking user.
remove_user_tree() {
    local path="$1"
    [[ "$dry_run" == "true" ]] && { echo "rm -rf -- $path"; return; }
    rm -rf -- "$path"
}

remove_user_local_launcher_link() {
    local user_home="$1"
    local local_bin="${user_home}/.local/bin/latte-dock-ng"

    [[ -L "$local_bin" ]] || return 0
    local resolved
    resolved="$(readlink -f "$local_bin" 2>/dev/null || true)"
    # Remove if pointing to any latte-dock-ng binary
    [[ "$resolved" == */latte-dock-ng ]] || return 0

    [[ "$dry_run" == "true" ]] && { echo "rm -f -- $local_bin"; return; }
    rm -f -- "$local_bin"
}

remove_user_stale_launchers() {
    local user_home="$1" stale_entry
    shopt -s nullglob
    for stale_entry in "${user_home}"/.local/bin/latte-dock-ng.stale.*; do
        [[ -e "$stale_entry" ]] || continue
        [[ "$dry_run" == "true" ]] && { echo "rm -f -- $stale_entry"; continue; }
        rm -f -- "$stale_entry"
    done
    shopt -u nullglob
}

cleanup_user_local_compat() {
    local user_home="$1"
    remove_user_local_launcher_link "$user_home"
    remove_user_stale_launchers "$user_home"

    # This private compatibility tree is generated by Latte. Shared Qt
    # module directories can belong to other installations.
    remove_user_tree "${user_home}/.local/share/latte-dock-ng/qml-kns-compat"
    remove_file "${user_home}/.local/share/latte-dock-ng/kns-compat.stamp"
    remove_dir_if_empty "${user_home}/.local/share/latte-dock-ng"
}

remove_latte_caches() {
    local user_home="$1"
    local cache_root runtime_dir account_home
    local -a cache_roots=("${user_home}/.cache")

    if [[ "$user_home" == "${HOME:-}" && -O "$user_home" ]]; then
        if [[ "${XDG_CACHE_HOME:-}" == /* && -O "$XDG_CACHE_HOME" ]]; then
            cache_roots+=("$XDG_CACHE_HOME")
        fi

        # Plasma can put its cache under the per-user runtime directory even
        # when this script runs from a shell without the session environment.
        runtime_dir="${XDG_RUNTIME_DIR:-}"
        if [[ -z "$runtime_dir" ]]; then
            # An alternate HOME, such as a test profile, does not own the
            # account's graphical session cache.
            account_home="$(getent passwd "$EUID" | cut -d: -f6 || true)"
            if [[ "$user_home" == "$account_home" ]]; then
                runtime_dir="/run/user/${EUID}"
            fi
        fi
        if [[ "$runtime_dir" == /* && -d "$runtime_dir/cache" && -O "$runtime_dir/cache" ]]; then
            cache_roots+=("$runtime_dir/cache")
        fi
    fi

    for cache_root in "${cache_roots[@]}"; do
        remove_user_tree "${cache_root}/latte-dock"
        remove_user_tree "${cache_root}/lattedock"
        remove_user_tree "${cache_root}/latte-dock-ng-dev"
    done
}

# latte/indicators also holds indicators installed through "Get New Indicators"
# (KNewStuff) in the user's data directory, and distribution packages may add
# their own under /usr. Only Latte's entries are removed here: the shipped
# packages, org.kde.latte.plasma from earlier releases, and the build files
# that older install.sh versions copied there. Removing the whole directory
# deleted downloaded indicators on every upgrade; --purge-user-data still
# deletes the whole user data directory, downloads included.
latte_indicator_entries=(
    default
    org.kde.latte.plasmatabstyle
    org.kde.latte.plasma
    CMakeLists.txt
    Messages.sh
)

# Usage: remove_latte_indicator_packages <indicators dir> <remove function>
remove_latte_indicator_packages() {
    local indicators_dir="$1"
    local remove_function="$2"
    local entry
    for entry in "${latte_indicator_entries[@]}"; do
        "$remove_function" "${indicators_dir}/${entry}"
    done
}

purge_latte_user_data() {
    local user_home="$1"
    local purge_path
    if [[ "$purge_user_data" == "true" ]]; then
        for purge_path in \
                "${user_home}/.config/latte" \
                "${user_home}/.config/lattedockrc" \
                "${user_home}/.local/share/latte-layouts" \
                "${user_home}/.local/share/latte" \
                "${user_home}/.local/state/latte"; do
            if [[ -d "$purge_path" ]]; then
                [[ "$dry_run" == "true" ]] && { echo "rm -rf -- $purge_path"; continue; }
                rm -rf -- "$purge_path"
            elif [[ -e "$purge_path" ]]; then
                [[ "$dry_run" == "true" ]] && { echo "rm -f -- $purge_path"; continue; }
                rm -f -- "$purge_path"
            fi
        done
    fi
}

if [[ "$keep_install" == "true" ]]; then
    for user_home in "${user_homes[@]}"; do
        remove_latte_caches "$user_home"
        purge_latte_user_data "$user_home"
    done
    exit 0
fi

# Keep lock acquisition after --keep-install: install.sh invokes --keep-install
# while already holding this lock, and a second flock would self-deadlock.
if [[ "$dry_run" != "true" && -d "$install_prefix" ]]; then
    exec {install_lock}< "$install_prefix"
    flock --exclusive "$install_lock"
fi
if [[ "$install_mode" == "system" ]]; then
    source "${script_dir}/scripts/check-system-package.sh"
    require_unmanaged_latte_install
    if (( EUID != 0 )) && ! run_as_root true; then
        echo "Error: system uninstall requires working sudo privileges." >&2
        exit 1
    fi
    plan_system_removals="true"
else
    # Unload a KWin effect loaded from a user plugin path before removing its .so.
    unload_kwin_liquid_glass
fi

if [[ "$remove_kwin_glass" == "true" ]]; then
    system_glass_plugin="$(kwin_system_plugins_dir)/latteliquidglass.so"
    if [[ -e "$system_glass_plugin" || -L "$system_glass_plugin" ]]; then
        if [[ "$plan_system_removals" != "true" ]]; then
            source "${script_dir}/scripts/check-system-package.sh"
        fi
        glass_candidate_file="$(mktemp "${TMPDIR:-/tmp}/latte-glass-candidate.XXXXXX")"
        trap 'rm -f -- "${glass_candidate_file:-}"' EXIT
        printf '%s\n' "$system_glass_plugin" > "$glass_candidate_file"
        if ! owned_glass="$(find_package_owned_paths "$glass_candidate_file")"; then
            echo "Error: could not check package ownership for $system_glass_plugin; refusing removal." >&2
            exit 1
        fi
        rm -f -- "$glass_candidate_file"
        if [[ -n "$owned_glass" ]]; then
            echo "Error: system glass effect is managed by a system package, refusing removal: $system_glass_plugin" >&2
            exit 1
        fi
        unload_kwin_liquid_glass
        if [[ "$dry_run" == "true" ]]; then
            echo "rm -f -- $system_glass_plugin"
        else
            if (( EUID == 0 )) || [[ "$install_mode" == "system" ]]; then
                run_as_root rm -f -- "$system_glass_plugin"
            else
                sudo rm -f -- "$system_glass_plugin"
            fi
        fi
    else
        [[ "$dry_run" == "true" ]] && echo "# system glass plugin not present: $system_glass_plugin"
    fi
fi

debug_prefix="$(realpath -m -- "${HOME}/.local/opt/latte-dock-ng-dev")"
if [[ "$install_mode" == "user" && "$legacy_user" != "true" && -z "$manifest_file" ]] \
        && [[ -f "${debug_prefix}/bin/latte-dock-ng" || -f "${debug_prefix}/share/latte-dock-ng/install-manifest.txt" \
              || -f "${HOME}/.local/bin/latte-dock-ng-dev" ]]; then
    remove_user_tree "$debug_prefix"
    for path in "${debug_registration_paths[@]}"; do
        remove_file "${HOME}/$path"
    done
    remove_dir_if_empty "${HOME}/.config/latte-dock-ng"
    cleanup_user_local_compat "$HOME"
    remove_latte_caches "$HOME"
    purge_latte_user_data "$HOME"
    flush_deferred_rmdirs
    refresh_desktop_database "${HOME}/.local/share/applications" "$HOME"
    refresh_kde_service_cache "$HOME"
    if [[ -f "${install_prefix}/bin/latte-dock-ng" || -f "${install_prefix}/share/latte-dock-ng/install-manifest.txt" ]]; then
        echo "Info: Regular user install is still present at ${install_prefix}. Remove it with: bash uninstall.sh --user --legacy-user"
    fi
    exit 0
fi

# ── Remove manifest-listed files ─────────────────────────────────────────────
installed_manifest="${install_prefix}/share/latte-dock-ng/install-manifest.txt"
if [[ -z "$manifest_file" && ! -f "$installed_manifest" ]]; then
    # Older install.sh versions left only CMake's manifest in the build tree.
    # Use it only when its metadata identifies this exact installation.
    build_dirs=()
    if [[ "$install_mode" == "user" ]]; then
        build_dirs=("${script_dir}/build-user-${USER:-user}")
    else
        build_dirs=("${script_dir}/build" "${script_dir}/build-${USER:-user}")
    fi
    for build_dir in "${build_dirs[@]}"; do
        build_manifest="${build_dir}/install_manifest.txt"
        [[ -f "$build_manifest" ]] || continue
        [[ -f "${build_dir}/.install-mode" && -f "${build_dir}/.install-prefix" ]] || continue
        [[ "$(< "${build_dir}/.install-mode")" == "$install_mode" ]] || continue
        [[ "$(< "${build_dir}/.install-prefix")" == "$install_prefix" ]] || continue
        manifest_file="$build_manifest"
        break
    done
fi
manifest_file="${manifest_file:-$installed_manifest}"
# Only the installed manifest with both the version header and its own path
# entry skips legacy fallback cleanup. External or legacy manifests run the
# package-checked legacy cleanup in addition to their listed files.
complete_manifest="false"
if [[ -f "$manifest_file" && -f "$installed_manifest" ]] \
        && [[ "$(realpath -m -- "$manifest_file")" == "$(realpath -m -- "$installed_manifest")" ]] \
        && grep -Fxq -- '# latte-dock-ng install-manifest v1' "$manifest_file" \
        && grep -Fxq -- "$installed_manifest" "$installed_manifest"; then
    complete_manifest="true"
fi
if [[ -f "$manifest_file" ]]; then
    echo "Using uninstall manifest: $manifest_file"
    while IFS= read -r file || [[ -n "$file" ]]; do
        [[ -z "$file" || "$file" == \#* ]] && continue
        # Skip old fallback taskmanager files that may still appear in
        # manifests from previous builds. These are handled safely by
        # the migration cleanup below (checks .latte-fallback-module).
        if [[ "$file" == */org/kde/plasma/private/taskmanager/* ]]; then
            continue
        fi
        # A stale or supplied manifest must never remove files outside this
        # install prefix. Canonicalization also rejects escaping parent links.
        if [[ "$file" != /* || "${file##*/}" == "." || "${file##*/}" == ".." ]]; then
            continue
        fi
        parent_dir="$(realpath -m -- "${file%/*}")"
        case "$parent_dir" in
            "${install_prefix}"|"${install_prefix}"/*)
                entry_path="${parent_dir}/${file##*/}"
                if [[ -d "$entry_path" && ! -L "$entry_path" ]]; then
                    remove_dir_if_empty "$entry_path"
                else
                    remove_file "$entry_path"
                fi
                if [[ "$complete_manifest" == "true" ]]; then
                    # Stop at the top-level prefix directories, which are shared.
                    while [[ "${parent_dir#"$install_prefix"/}" == */* && "$parent_dir" != "$install_prefix" ]]; do
                        remove_dir_if_empty "$parent_dir"
                        parent_dir="${parent_dir%/*}"
                    done
                fi
                ;;
            *) echo "Warning: skipping manifest path outside install prefix: $file" >&2 ;;
        esac
    done < "$manifest_file"
else
    echo "Warning: uninstall manifest not found. Using legacy package cleanup."
fi

if [[ "$complete_manifest" != "true" ]]; then
# ── Remove managed install-prefix directories and files ───────────────────────
managed_dirs=(
    "${install_prefix}/share/plasma/plasmoids/org.kde.latte.containment"
    "${install_prefix}/share/plasma/plasmoids/org.kde.latte.plasmoid"
    "${install_prefix}/share/plasma/plasmoids/org.kde.latte.separator"
    "${install_prefix}/share/plasma/plasmoids/org.kde.latte.spacer"
    "${install_prefix}/share/plasma/shells/org.kde.latte.shell"
    "${install_prefix}/share/kwin/scripts/lattewindowcolors"
    "${install_prefix}/share/kwin/scripts/latteborderless"
    "${install_prefix}/share/latte-dock-ng/help"
)

# The preview desktop entry is an install artifact, not purgeable user data.
# KWin resolves screencast authorization through its Exec path; a stale user
# entry shadows the system entry and denies capture after switching installs.
managed_files=(
    "${install_prefix}/share/latte-dock-ng/install-manifest.txt"
    "${install_prefix}/bin/latte-dock-ng"
    "${install_prefix}/bin/latte-dock-ng-add-launcher"
    "${install_prefix}/bin/latte-dock-ng-preview"
    "${install_prefix}/share/applications/org.kde.latte-dock.desktop"
    "${install_prefix}/share/applications/org.kde.latte-dock.preview.desktop"
    "${install_prefix}/share/plasma/kickeractions/org.kde.latte-dock.kickeractions.desktop"
    "${install_prefix}/share/metainfo/org.kde.latte-dock.appdata.xml"
    "${install_prefix}/share/dbus-1/interfaces/org.kde.LatteDock.xml"
    "${install_prefix}/share/knotifications6/lattedock.notifyrc"
    "${install_prefix}/share/knsrcfiles/latte-layouts.knsrc"
    "${install_prefix}/share/knsrcfiles/latte-indicators.knsrc"
    "${install_prefix}/share/kservicetypes6/latte-indicator.desktop"
    "${install_prefix}/share/kservices6/latte-indicator.desktop"
    "${install_prefix}/share/icons/breeze/applets/256/org.kde.latte.plasmoid.svg"
)

for dir_path in "${managed_dirs[@]}"; do
    remove_tree "$dir_path"
done
remove_latte_indicator_packages "${install_prefix}/share/latte/indicators" remove_tree

for file_path in "${managed_files[@]}"; do
    remove_file "$file_path"
done

# Remove only named Latte assets, never shared icon or locale directories.
cleanup_prefix_assets() {
    local prefix="$1" size name domain path plugin_dir resolved_plugin_dir
    for size in 16x16 22x22 24x24 32x32 48x48 scalable; do
        for name in latte-dock.svg latte-dock.png latte-dock-ng.svg latte-dock-ng.png; do
            remove_file "${prefix}/share/icons/hicolor/${size}/apps/${name}"
        done
    done
    remove_file "${prefix}/share/icons/hicolor/scalable/apps/org.kde.latte.plasmoid.svg"
    for domain in latte-dock plasma_containmentactions_lattecontextmenu plasma_applet_org.kde.latte.plasmoid plasma_applet_org.kde.latte.containment plasma_applet_org.kde.latte.separator plasma_applet_org.kde.latte.spacer latte_indicator_org.kde.latte.default latte_indicator_org.kde.latte.plasma; do
        for path in "${prefix}"/share/locale/*/LC_MESSAGES/"${domain}.mo"; do
            [[ -f "$path" ]] && remove_file "$path"
        done
    done
    while IFS= read -r plugin_dir; do
        resolved_plugin_dir="$(realpath -m -- "$plugin_dir")"
        case "$resolved_plugin_dir" in
            "${prefix}"/lib/*|"${prefix}"/lib64/*) ;;
            *) continue ;;
        esac
        remove_file "${plugin_dir}/kf6/packagestructure/latte_indicator.so"
        remove_file "${plugin_dir}/plasma/containmentactions/org.kde.latte.contextmenu.so"
        remove_file "${plugin_dir}/plasma/containmentactions/plasma_containmentactions_lattecontextmenu.so"
        remove_file "${plugin_dir}/kwin/effects/plugins/latteliquidglass.so"
    done < <(qt6_plugin_dirs_for_prefix "$prefix")
    return 0
}
cleanup_prefix_assets "$install_prefix"
[[ "$install_mode" != "system" ]] || cleanup_prefix_assets /usr/local

# For system installs also clean /usr/local paths (legacy)
if [[ "$install_mode" == "system" ]]; then
    prefix="/usr/local"
    for dir_path in \
            "${prefix}/share/plasma/plasmoids/org.kde.latte.containment" \
            "${prefix}/share/plasma/plasmoids/org.kde.latte.plasmoid" \
            "${prefix}/share/plasma/plasmoids/org.kde.latte.separator" \
            "${prefix}/share/plasma/plasmoids/org.kde.latte.spacer" \
            "${prefix}/share/plasma/shells/org.kde.latte.shell" \
            "${prefix}/share/kwin/scripts/lattewindowcolors" \
            "${prefix}/share/kwin/scripts/latteborderless"; do
        remove_tree "$dir_path"
    done
    remove_latte_indicator_packages "${prefix}/share/latte/indicators" remove_tree
    remove_dir_if_empty "${prefix}/share/latte/indicators"
    for file_path in \
            "${prefix}/bin/latte-dock-ng" \
            "${prefix}/bin/latte-dock-ng-add-launcher" \
            "${prefix}/bin/latte-dock-ng-preview" \
            "${prefix}/share/applications/org.kde.latte-dock.desktop" \
            "${prefix}/share/applications/org.kde.latte-dock.preview.desktop" \
            "${prefix}/share/plasma/kickeractions/org.kde.latte-dock.kickeractions.desktop" \
            "${prefix}/share/metainfo/org.kde.latte-dock.appdata.xml"; do
        remove_file "$file_path"
    done
fi

fi

# ── Clean the user's cache and optional data ──────────────────────────────────
if [[ "$complete_manifest" != "true" ]]; then
# ── Remove QML plugins ────────────────────────────────────────────────────────
if [[ "$install_mode" == "user" ]]; then
    qml_dirs=(
        "${install_prefix}/lib64/qt6/qml"
        "${install_prefix}/lib/qt6/qml"
        "${install_prefix}/lib/x86_64-linux-gnu/qt6/qml"
        "${install_prefix}/lib64/qml"
        "${install_prefix}/lib/qml"
    )
    while IFS= read -r extra_qml_dir; do
        qml_dirs+=("$extra_qml_dir")
    done < <(qt6_qml_dirs_for_prefix "$install_prefix")
else
    qml_dirs=(
        "/usr/lib64/qt6/qml"
        "/usr/lib/qt6/qml"
        "/usr/lib/x86_64-linux-gnu/qt6/qml"
        "/usr/lib64/qml"
        "/usr/lib/qml"
    )
    while IFS= read -r extra_qml_dir; do
        qml_dirs+=("$extra_qml_dir")
    done < <(qt6_qml_dirs_for_prefix "$install_prefix")
    qt6_qml_dir="$(qt6_query QT_INSTALL_QML || true)"
    if [[ -n "$qt6_qml_dir" ]]; then
        qml_dirs+=("$qt6_qml_dir")
    fi
fi

for qml_dir in "${qml_dirs[@]}"; do
    [[ -n "$qml_dir" ]] || continue
    resolved_qml_dir="$(realpath -m -- "$qml_dir")"
    case "$resolved_qml_dir" in
        "${install_prefix}"/lib/*|"${install_prefix}"/lib64/*) ;;
        *) continue ;;
    esac

    for qml_module_dir in \
            "${qml_dir}/org/kde/latte/core" \
            "${qml_dir}/org/kde/latte/components" \
            "${qml_dir}/org/kde/latte/abilities" \
            "${qml_dir}/org/kde/latte/private/tasks" \
            "${qml_dir}/org/kde/latte/private/containment" \
            "${qml_dir}/org/kde/latte/private/app" \
            "${qml_dir}/org/kde/latte/compat/taskmanager"; do
        remove_tree "$qml_module_dir"
    done

    # Only Latte-marked legacy fallbacks belong to us; Plasma owns unmarked
    # modules at this shared URI and they must survive uninstall.
    legacy_module="${qml_dir}/org/kde/plasma/private/taskmanager"
    if [[ -f "${legacy_module}/.latte-fallback-module" ]]; then
        remove_tree "$legacy_module"
    fi

    # Drop empty parent dirs left after module removal
    for parent_dir in \
            "${qml_dir}/org/kde/latte/private" \
            "${qml_dir}/org/kde/latte/compat" \
            "${qml_dir}/org/kde/latte"; do
        remove_dir_if_empty "$parent_dir"
    done
done

# ── Remove containment actions plugin ─────────────────────────────────────────
if [[ "$install_mode" == "system" ]]; then
    plugin_dirs=(
        "/usr/lib/qt6/plugins/plasma/containmentactions"
        "/usr/lib64/qt6/plugins/plasma/containmentactions"
        "/usr/lib/x86_64-linux-gnu/qt6/plugins/plasma/containmentactions"
        "/usr/local/lib/qt6/plugins/plasma/containmentactions"
        "/usr/local/lib64/qt6/plugins/plasma/containmentactions"
        "/usr/lib/plugins/plasma/containmentactions"
        "/usr/lib64/plugins/plasma/containmentactions"
        "/usr/lib/x86_64-linux-gnu/plugins/plasma/containmentactions"
        "/usr/local/lib/plugins/plasma/containmentactions"
        "/usr/local/lib64/plugins/plasma/containmentactions"
    )
    while IFS= read -r plugin_root; do
        plugin_dirs+=("${plugin_root}/plasma/containmentactions")
    done < <(qt6_plugin_dirs_for_prefix "$install_prefix")
    for plugin_dir in "${plugin_dirs[@]}"; do
        remove_file "${plugin_dir}/org.kde.latte.contextmenu.so"
        remove_file "${plugin_dir}/plasma_containmentactions_lattecontextmenu.so"
    done
fi

# ── Clean empty parent dirs ───────────────────────────────────────────────────
remove_dir_if_empty "${install_prefix}/share/latte/indicators"
remove_dir_if_empty "${install_prefix}/share/latte"

for user_home in "${user_homes[@]:-}"; do
    if [[ "$dry_run" == "true" ]]; then
        echo "rmdir --ignore-fail-on-non-empty -- ${user_home}/.local/share/latte/indicators"
        echo "rmdir --ignore-fail-on-non-empty -- ${user_home}/.local/share/latte"
        echo "rmdir --ignore-fail-on-non-empty -- ${user_home}/.local/share/plasma/plasmoids"
        echo "rmdir --ignore-fail-on-non-empty -- ${user_home}/.local/share/plasma/shells"
    else
        rmdir --ignore-fail-on-non-empty -- "${user_home}/.local/share/latte/indicators" 2>/dev/null || true
        rmdir --ignore-fail-on-non-empty -- "${user_home}/.local/share/latte" 2>/dev/null || true
        rmdir --ignore-fail-on-non-empty -- "${user_home}/.local/share/plasma/plasmoids" 2>/dev/null || true
        rmdir --ignore-fail-on-non-empty -- "${user_home}/.local/share/plasma/shells" 2>/dev/null || true
    fi
done

fi

# The full plan must pass before deleting anything. A complete manifest and
# the legacy cleanup both use this path, including recursive QML removal.
if [[ "$plan_system_removals" == "true" ]]; then
    plan_system_removals="false"
    plan_dir="$(mktemp -d)"
    trap 'rm -rf -- "$plan_dir"' EXIT
    : > "$plan_dir/required"
    : > "$plan_dir/optional"
    for index in "${!removal_paths[@]}"; do
        path="${removal_paths[index]}"
        [[ -e "$path" || -L "$path" ]] || continue
        resolved="$(realpath -m -- "${path%/*}")/${path##*/}"
        case "${removal_kinds[index]}" in
            remove_tree)
                find "$path" -print >> "$plan_dir/required"
                if [[ "$path" != "$resolved" ]]; then
                    find "$resolved" -print >> "$plan_dir/required"
                fi
                ;;
            remove_file) printf '%s\n' "$path" "$resolved" >> "$plan_dir/required" ;;
            remove_dir_if_empty) printf '%s\n' "$path" "$resolved" >> "$plan_dir/optional" ;;
        esac
    done
    LC_ALL=C sort -u "$plan_dir/required" "$plan_dir/optional" > "$plan_dir/all"
    if ! find_package_owned_paths "$plan_dir/all" > "$plan_dir/owned"; then
        echo "Error: could not check package ownership before system uninstall." >&2
        exit 1
    fi
    LC_ALL=C sort -u "$plan_dir/required" -o "$plan_dir/required"
    conflicts="$(LC_ALL=C comm -12 "$plan_dir/owned" "$plan_dir/required")"
    if [[ -n "$conflicts" ]]; then
        printf 'Error: package-managed uninstall paths:\n%s\n' "$conflicts" >&2
        exit 1
    fi
    unload_kwin_liquid_glass

    # Deduplicate operations and skip paths already gone; execute as one root
    # batch so a non-root uninstall does not spawn sudo once per path.
    declare -A planned_ops=()
    : > "$plan_dir/batch-plan"
    : > "$plan_dir/rmdir-list"
    for index in "${!removal_paths[@]}"; do
        path="${removal_paths[index]}"
        kind="${removal_kinds[index]}"
        if [[ "$kind" == "remove_dir_if_empty" ]]; then
            resolved="$(realpath -m -- "${path%/*}")/${path##*/}"
            if grep -Fxq -e "$path" -e "$resolved" "$plan_dir/owned"; then
                continue
            fi
            printf '%s\n' "$path" >> "$plan_dir/rmdir-list"
            continue
        elif [[ ! -e "$path" && ! -L "$path" ]]; then
            continue
        fi
        if [[ -z "${planned_ops["${kind}:${path}"]:-}" ]]; then
            planned_ops["${kind}:${path}"]=1
            printf '%s\0%s\0' "$kind" "$path" >> "$plan_dir/batch-plan"
        fi
    done
    while IFS= read -r path; do
        if [[ -n "$path" && -z "${planned_ops["remove_dir_if_empty:${path}"]:-}" ]]; then
            planned_ops["remove_dir_if_empty:${path}"]=1
            printf '%s\0%s\0' "remove_dir_if_empty" "$path" >> "$plan_dir/batch-plan"
        fi
    done < <(awk '{ n = gsub(/\//, "/"); print n " " $0 }' "$plan_dir/rmdir-list" | LC_ALL=C sort -k1,1nr -k2,2 | cut -d' ' -f2-)
    if [[ "$dry_run" == "true" ]]; then
        for pass in remove rmdir; do
            while IFS= read -r -d '' kind && IFS= read -r -d '' path; do
                if [[ "$pass" == "rmdir" && "$kind" != "remove_dir_if_empty" ]] ||
                   [[ "$pass" == "remove" && "$kind" == "remove_dir_if_empty" ]]; then
                    continue
                fi
                case "$kind" in
                    remove_file) echo "rm -f -- $path" ;;
                    remove_tree) echo "rm -rf -- $path" ;;
                    remove_dir_if_empty) echo "rmdir --ignore-fail-on-non-empty -- $path" ;;
                esac
            done < "$plan_dir/batch-plan"
        done
    else
        run_as_root bash -s -- "$plan_dir/batch-plan" <<'SYSTEM_UNINSTALL_BATCH'
set -euo pipefail
for pass in remove rmdir; do
    while IFS= read -r -d '' kind && IFS= read -r -d '' path; do
        if [[ "$pass" == "rmdir" && "$kind" != "remove_dir_if_empty" ]] ||
           [[ "$pass" == "remove" && "$kind" == "remove_dir_if_empty" ]]; then
            continue
        fi
        case "$kind" in
            remove_file) rm -f -- "$path" ;;
            remove_tree) rm -rf -- "$path" ;;
            remove_dir_if_empty) rmdir --ignore-fail-on-non-empty -- "$path" 2>/dev/null || true ;;
        esac
    done < "$1"
done
SYSTEM_UNINSTALL_BATCH
    fi
fi

for user_home in "${user_homes[@]:-}"; do
    if [[ "$install_mode" == "user" && ! -d "${user_home}/.local/opt/latte-dock-ng-dev" ]]; then
        remove_file "${user_home}/.config/latte-dock-ng/dev-env.sh"
    fi

    # Compiled QML and graphics caches can survive an upgrade with stale
    # runtime artifacts, so clear application-owned caches on uninstall and
    # after successful clean installs.
    remove_latte_caches "$user_home"

    if [[ "$install_mode" == "system" && "$purge_user_data" != "true" ]]; then
        continue
    fi

    cleanup_user_local_compat "$user_home"
    purge_latte_user_data "$user_home"
done

flush_deferred_rmdirs

# Refresh the desktop entries in each affected scope.
for user_home in "${user_homes[@]}"; do
    refresh_kde_service_cache "$user_home"
    refresh_desktop_database "${user_home}/.local/share/applications" "$user_home"
done
if [[ "$install_mode" == "system" ]]; then
    refresh_desktop_database "${install_prefix}/share/applications"
fi

[[ "$dry_run" == "true" ]] && echo "Dry run complete." || echo "Uninstall complete."
