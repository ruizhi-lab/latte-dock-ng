#!/usr/bin/env bash
# Author: Ruizhi Zhong <ruizhi.zhong88@gmail.com>
# Summary: Installation script for Latte Dock NG
#
# Run as root / sudo  → system install to /usr        (needs write access)
# Run as normal user  → user install under ~/.local (no sudo needed)
# Override with --system or --user flags.

set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${script_dir}/scripts/install-common.sh"

build_type="Release"
enable_make_unique="OFF"
l10n_auto_translations="OFF"
l10n_branch=""
clean_install="true"
purge_user_data="false"
install_mode="auto"   # auto | user | system
clean_build="false"
install_kwin_glass="false"
build_jobs=""         # empty = auto-detect from available memory
build_dir_override="${LATTE_BUILD_DIR:-}"

cgroup_memory_available_kb() {
    local root="$1" limit current=0
    [[ -r "$root/memory.max" ]] || return 0
    read -r limit < "$root/memory.max" || return 0
    [[ "$limit" =~ ^[0-9]+$ ]] || return 0
    if [[ -r "$root/memory.current" ]]; then
        read -r current < "$root/memory.current" || current=0
        [[ "$current" =~ ^[0-9]+$ ]] || current=0
    fi
    printf '%d\n' "$(( (limit > current ? limit - current : 0) / 1024 ))"
}

cgroup_cpu_limit() {
    local root="$1" quota period
    [[ -r "$root/cpu.max" ]] || return 0
    read -r quota period < "$root/cpu.max" || return 0
    [[ "$quota" =~ ^[0-9]+$ && "$period" =~ ^[1-9][0-9]*$ ]] || return 0
    printf '%d\n' "$(( quota < period ? 1 : quota / period ))"
}

cgroup_build_limits() {
    local root="$1" membership="$2" relative="" hierarchy controllers path
    local memory=- cpus=- group_memory group_cpus
    if [[ -r "$membership" ]]; then
        while IFS=: read -r hierarchy controllers path; do
            if [[ "$hierarchy" == 0 && -z "$controllers" && "$path" == /* && "$path/" != */../* ]]; then
                relative="${path%/}"
                break
            fi
        done < "$membership"
    fi

    # A parent can limit the build even when the current scope is unlimited.
    while :; do
        group_memory="$(cgroup_memory_available_kb "$root$relative")"
        group_cpus="$(cgroup_cpu_limit "$root$relative")"
        if [[ -n "$group_memory" ]] && { [[ "$memory" == - ]] || ((group_memory < memory)); }; then
            memory="$group_memory"
        fi
        if [[ -n "$group_cpus" ]] && { [[ "$cpus" == - ]] || ((group_cpus < cpus)); }; then
            cpus="$group_cpus"
        fi
        [[ -n "$relative" ]] || break
        relative="${relative%/*}"
    done
    printf '%s %s\n' "$memory" "$cpus"
}

# Auto-detect parallel jobs based on available memory (each job needs ~2GB)
detect_build_jobs() {
    local mem_kb=0 cgroup_available_kb cpus cgroup_cpus
    if [[ -r /proc/meminfo ]]; then
        mem_kb=$(awk '/MemAvailable/ {print $2}' /proc/meminfo 2>/dev/null)
        [[ -z "$mem_kb" ]] && mem_kb=$(awk '/MemTotal/ {print $2}' /proc/meminfo 2>/dev/null)
    fi
    read -r cgroup_available_kb cgroup_cpus < <(cgroup_build_limits /sys/fs/cgroup /proc/self/cgroup)
    if [[ "$cgroup_available_kb" =~ ^[0-9]+$ ]] &&
            ((mem_kb == 0 || cgroup_available_kb < mem_kb)); then
        mem_kb="$cgroup_available_kb"
    fi
    local mem_gb=$((mem_kb / 1048576))
    ((mem_gb < 1)) && mem_gb=1

    cpus=$(nproc 2>/dev/null || echo 1)
    if [[ "$cgroup_cpus" =~ ^[1-9][0-9]*$ ]] && ((cgroup_cpus < cpus)); then
        cpus="$cgroup_cpus"
    fi
    local max_jobs=$((mem_gb / 2))
    ((max_jobs < 1)) && max_jobs=1
    ((max_jobs > cpus)) && max_jobs=$cpus
    build_jobs="$max_jobs"
    echo "Info: auto-detected ${build_jobs} parallel job(s) (${mem_gb}GB mem, ${cpus} CPUs)"
}

# Reject malformed release overrides before configuring the build.
if [[ -n "${LATTE_RELEASE_VERSION:-}" ]] &&
   [[ ! "$LATTE_RELEASE_VERSION" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$ ]]; then
    echo "Error: LATTE_RELEASE_VERSION must be X.Y.Z." >&2
    exit 2
fi

usage() {
    cat <<'EOF'
Usage:
  bash install.sh [OPTIONS] [BuildType]

Install mode (auto-detected from EUID when not specified):
  --user      Install to ~/.local (Debug uses ~/.local/opt/latte-dock-ng-dev)
  --system    Install to /usr      (requires root/sudo)

Build options:
  Debug | Release | RelWithDebInfo | MinSizeRel
  --enable-make-unique
  --translations | --translations-stable
  --clean | --no-clean      Control upgrade cleanup (default: --clean)
  --clean-build             Recompile from scratch (default: incremental)
  --install-kwin-glass      Also copy bundled liquid/frosted glass KWin effect to the
                            system KWin plugin directory (atomic, asks sudo if needed)
  --purge-user-data         Wipe user config after a successful clean install
  --build-dir <path>        Build outside the source tree (or set LATTE_BUILD_DIR)
  --jobs N | -jN | --jobs=N Cap parallel compile jobs (default: auto-detect from memory).
                            Use a small value on memory-constrained hosts to
                            avoid OOM (each clang/g++ peaks at 1-2 GiB).

Examples:
  bash install.sh                 # auto: user if no root, system if root
  bash install.sh Debug           # same, Debug build
  bash install.sh --user Debug    # always user-local
  bash install.sh --build-dir /tmp/latte-build
  bash install.sh --user --jobs 2 # cap at 2 parallel compile jobs
  sudo bash install.sh            # system install
  sudo bash install.sh --system   # explicit system install
EOF
}

build_type_is_set="false"

validate_jobs() {
    [[ "$1" =~ ^[1-9][0-9]*$ ]] || { echo "Error: --jobs requires a positive integer, got '$1'." >&2; exit 2; }
}

while (($# > 0)); do
    arg="$1"
    case "$arg" in
        --help|-h)            usage; exit 0 ;;
        --user)               install_mode="user" ;;
        --system)             install_mode="system" ;;
        --enable-make-unique) enable_make_unique="ON" ;;
        --clean)              clean_install="true" ;;
        --no-clean)           clean_install="false" ;;
        --clean-build)        clean_build="true" ;;
        --install-kwin-glass) install_kwin_glass="true" ;;
        --purge-user-data)    purge_user_data="true" ;;
        --translations)       l10n_auto_translations="ON"; l10n_branch="trunk" ;;
        --translations-stable) l10n_auto_translations="ON"; l10n_branch="stable" ;;
        --build-dir)
            shift
            [[ -n "${1:-}" && "$1" != -* ]] || { echo "Error: --build-dir requires a path." >&2; exit 2; }
            build_dir_override="$1" ;;
        --build-dir=*)
            build_dir_override="${arg#--build-dir=}"
            [[ -n "$build_dir_override" ]] || { echo "Error: --build-dir requires a path." >&2; exit 2; } ;;
        --jobs)
            shift
            (($# > 0)) || { echo "Error: --jobs requires a value." >&2; exit 2; }
            validate_jobs "$1"; build_jobs="$1" ;;
        --jobs=*)
            validate_jobs "${arg#--jobs=}"; build_jobs="${arg#--jobs=}" ;;
        -j*)
            validate_jobs "${arg#-j}"; build_jobs="${arg#-j}" ;;
        Release|Debug|RelWithDebInfo|MinSizeRel)
            if [[ "$build_type_is_set" == "true" ]]; then
                echo "Error: multiple build types provided." >&2; usage; exit 2
            fi
            build_type="$arg"; build_type_is_set="true" ;;
        -*)
            echo "Error: unknown option '$arg'." >&2; usage; exit 2 ;;
        *)
            if [[ "$build_type_is_set" == "true" ]]; then
                echo "Error: multiple build types provided." >&2; usage; exit 2
            fi
            echo "Error: unsupported build type '$arg'." >&2; usage; exit 2 ;;
    esac
    shift
done

# ── Resolve install mode ─────────────────────────────────────────────────────
resolve_install_mode

echo "Info: install mode = ${install_mode}"

if [[ "$install_mode" == "user" ]]; then
    if [[ "$build_type" == "Debug" ]]; then
        install_prefix="${HOME}/.local/opt/latte-dock-ng-dev"
    fi
    build_dir="${script_dir}/build-user-${USER:-user}"
    if [[ "$build_type" == "Debug" ]]; then
        build_dir+="-debug"
    fi

    # Detect the Qt QML relative path (lib, lib64, or Debian multiarch) by
    # querying the system path and mirroring it under ~/.local.
    sys_qml_dir="$(qt6_query QT_INSTALL_QML || true)"
    qml_relative_dir=""
    if [[ -n "$sys_qml_dir" ]]; then
        case "$sys_qml_dir" in
            /usr/local/*) qml_relative_dir="${sys_qml_dir#/usr/local/}" ;;
            /usr/*)       qml_relative_dir="${sys_qml_dir#/usr/}" ;;
        esac
    fi
    if [[ -z "$qml_relative_dir" ]]; then
        qml_relative_dir="lib/qt6/qml"
        [[ -d "/usr/lib64/qt6" ]] && qml_relative_dir="lib64/qt6/qml"
        [[ -d "/usr/lib/x86_64-linux-gnu/qt6" ]] && qml_relative_dir="lib/x86_64-linux-gnu/qt6/qml"
    fi
    kde_install_qmldir="${install_prefix}/${qml_relative_dir}"
else
    source "${script_dir}/scripts/check-system-package.sh"
    require_unmanaged_latte_install
    build_dir="${script_dir}/build"
    kde_install_qmldir=""   # Use cmake/KDE defaults for system install
fi

if [[ -n "$build_dir_override" ]]; then
    build_dir="$build_dir_override"
    echo "Info: build directory = ${build_dir}"
elif [[ "$install_mode" == "system" && -d "$build_dir" && ! -w "$build_dir" ]]; then
    # If the default build dir isn't writable (built by another user), use a personal one
    build_dir="${script_dir}/build-${USER:-user}"
    echo "Info: '${script_dir}/build' is not writable, using '${build_dir}'."
fi

# ── Build ─────────────────────────────────────────────────────────────────────
mkdir -p "$build_dir"
build_dir="$(cd "$build_dir" && pwd)"
cd "$build_dir"
exec {build_lock}< "$build_dir"
flock --exclusive "$build_lock"

cmake_args=(
    -DCMAKE_INSTALL_PREFIX="${install_prefix}"
    # Installation builds must not require the optional autotest runtime
    # (dbus-run-session, a graphical session, etc.); CI runs autotests
    # separately in the dedicated GCC/Clang jobs.
    -DBUILD_TESTING=OFF
    -DENABLE_MAKE_UNIQUE="${enable_make_unique}"
    -DCMAKE_BUILD_TYPE="${build_type}"
    # Re-evaluate ECM's Qt install paths for the current prefix.
    -UKDE_INSTALL_USE_QT_SYS_PATHS
)

# CI supplies the candidate version independently of the checkout's default.
# Forward it for native install verification as well as package builds.
if [[ -n "${LATTE_RELEASE_VERSION:-}" ]]; then
    cmake_args+=(-DVERSION="$LATTE_RELEASE_VERSION")
else
    # A previous candidate may have cached VERSION in a reused build tree.
    # Clear that override so ordinary installs return to the source default.
    cmake_args+=(-UVERSION)
fi

if [[ "$install_mode" == "user" ]]; then
    cmake_args+=(-DLATTE_INSTALL_USER_KICKERACTION_EXECUTABLE=ON)
else
    cmake_args+=(-DLATTE_INSTALL_USER_KICKERACTION_EXECUTABLE=OFF)
fi

if [[ -n "$kde_install_qmldir" ]]; then
    cmake_args+=(-DKDE_INSTALL_QMLDIR="${kde_install_qmldir}")
else
    cmake_args+=(-UKDE_INSTALL_QMLDIR)
fi
if [[ "$install_mode" == "user" && "$build_type" == "Debug" ]]; then
    cmake_args+=(-DKDE_INSTALL_QTPLUGINDIR="${kde_install_qmldir%/qml}/plugins")
else
    cmake_args+=(-UKDE_INSTALL_QTPLUGINDIR)
fi

if [[ "$l10n_auto_translations" == "ON" ]]; then
    cmake_args+=(-DKDE_L10N_AUTO_TRANSLATIONS=ON -DKDE_L10N_BRANCH="${l10n_branch}")
else
    cmake_args+=(-DKDE_L10N_AUTO_TRANSLATIONS=OFF)
fi

cmake "${cmake_args[@]}" "${script_dir}"

[[ "$l10n_auto_translations" == "ON" ]] && cmake --build . --target fetch-translations

if [[ -z "$build_jobs" ]]; then
    detect_build_jobs
fi

build_args=(--parallel "${build_jobs}")
if [[ "$clean_build" == "true" ]]; then
    build_args+=(--clean-first)
fi
echo "Info: capping parallel compile jobs at ${build_jobs}"
cmake --build . "${build_args[@]}"

refresh_service_caches() {
    if [[ "$install_mode" == "user" ]]; then
        refresh_desktop_database "${HOME}/.local/share/applications" "$HOME"
        refresh_kde_service_cache "$HOME"
    else
        refresh_desktop_database "${install_prefix}/share/applications"
        local user_home
        for user_home in "${user_homes[@]}"; do
            refresh_kde_service_cache "$user_home"
        done
    fi
}

# ── Install ───────────────────────────────────────────────────────────────────
detect_user_homes

publish_shared_install() {
    local package_guard=""
    if [[ "$install_mode" == "system" ]]; then
        package_guard="${script_dir}/scripts/check-system-package.sh"
    fi
    run_as_root bash -s -- "$staged_prefix" "$install_prefix" "$stage_dir" "$clean_install" "$package_guard" <<'PUBLISH'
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
PUBLISH
}

stage_debug_registration() {
    local registration_dir="$1"
    local env_file="${registration_dir}/.config/latte-dock-ng/dev-env.sh"
    mkdir -p -- "${env_file%/*}"
    cat > "$env_file" <<ENVEOF
# latte-dock-ng user-local install environment
# Generated by install.sh — source this before running latte-dock-ng
export XDG_DATA_DIRS="${install_prefix}/share:\${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
export QT_PLUGIN_PATH="${kde_install_qmldir%/qml}/plugins\${QT_PLUGIN_PATH:+:\${QT_PLUGIN_PATH}}"
export LATTE_DISABLE_USER_LOCAL_QML_IMPORTS=1
# KSycoca hashes the data search path. Debug's extra directory would otherwise
# invalidate the cache used by the desktop session on each alternating launch.
latte_debug_cache="\${XDG_CACHE_HOME:-\${HOME}/.cache}/latte-dock-ng-dev"
mkdir -p -- "\$latte_debug_cache" || return
export KDESYCOCA="\$latte_debug_cache/ksycoca"
unset latte_debug_cache
export QML2_IMPORT_PATH="${kde_install_qmldir}\${QML2_IMPORT_PATH:+:\${QML2_IMPORT_PATH}}"
export QML_IMPORT_PATH="${kde_install_qmldir}\${QML_IMPORT_PATH:+:\${QML_IMPORT_PATH}}"
export QT_QML_IMPORT_PATH="${kde_install_qmldir}\${QT_QML_IMPORT_PATH:+:\${QT_QML_IMPORT_PATH}}"
# Plasma stores the session's selected look-and-feel package in the KDE
# defaults overlay. A set XDG_CONFIG_DIRS keeps its search path behind the
# overlay, as the XDG desktop-session launch does. An unset or empty value (the
# XDG Base Directory specification treats both alike) must not become
# "defaults:/etc/xdg" alone: a dock started from a bare SSH shell with that value
# made the Dock, plasmashell and KWin rewrite the shared KSycoca database against
# each other. The session's value is read from the user manager instead, used
# exactly as reported, and the variable stays unset when the manager reports
# none. autotests/installscriptbehavior.py renders this block and checks the cases.
if [[ -n "\${XDG_CONFIG_DIRS:-}" ]]; then
    export XDG_CONFIG_DIRS="\${HOME}/.config/kdedefaults:/etc/xdg:\${XDG_CONFIG_DIRS}"
else
    latte_session_config_dirs="\$(systemctl --user show-environment 2>/dev/null | sed -n 's/^XDG_CONFIG_DIRS=//p' | head -n 1)"
    if [[ -n "\${latte_session_config_dirs}" ]]; then
        export XDG_CONFIG_DIRS="\${latte_session_config_dirs}"
    else
        unset XDG_CONFIG_DIRS
    fi
    unset latte_session_config_dirs
fi
# Match the KDE session language for terminal/nohup debug launches.  A stale
# LC_ALL from the command runner otherwise overrides plasma-localerc.
if [[ -f "\${HOME}/.config/plasma-localerc" ]]; then
    latte_debug_lang="\$(sed -n 's/^LANG=//p' "\${HOME}/.config/plasma-localerc" | head -n 1)"
    latte_debug_language="\$(sed -n 's/^LANGUAGE=//p' "\${HOME}/.config/plasma-localerc" | head -n 1)"
    [[ -n "\${latte_debug_lang}" ]] && export LANG="\${latte_debug_lang}"
    [[ -n "\${latte_debug_language}" ]] && export LANGUAGE="\${latte_debug_language}"
    [[ -n "\${latte_debug_lang}" ]] && export LC_MESSAGES="\${latte_debug_lang}"
    unset LC_ALL
fi
ENVEOF

    # KWin uses the real executable in Exec to authorize Wayland protocols.
    # Register only desktop metadata, without exporting the Debug data tree.
    local applications_dir="${registration_dir}/.local/share/applications"
    local launcher="${registration_dir}/.local/bin/latte-dock-ng-dev"
    mkdir -p -- "$applications_dir" "${launcher%/*}"
    awk '
        /^\[Desktop Entry\]$/ { print; print "NoDisplay=true"; next }
        !/^NoDisplay=/
    ' "${staged_prefix}/share/applications/org.kde.latte-dock.desktop" \
        > "${applications_dir}/org.kde.latte-dock.dev.desktop"
    if [[ -f "${staged_prefix}/share/applications/org.kde.latte-dock.preview.desktop" ]]; then
        cp -- "${staged_prefix}/share/applications/org.kde.latte-dock.preview.desktop" \
            "${applications_dir}/org.kde.latte-dock.preview.dev.desktop"
    fi
    printf '#!%s\n' "$(command -v bash)" > "$launcher"
    cat >> "$launcher" <<'LAUNCHER'
set -e
source "${HOME}/.config/latte-dock-ng/dev-env.sh"
exec "${HOME}/.local/opt/latte-dock-ng-dev/bin/latte-dock-ng" "$@"
LAUNCHER
    chmod +x "$launcher"
}

publish_debug_install() (
    registration_dir="$stage_dir/debug-registration"
    previous_entries="$stage_dir/previous-registration"
    previous_prefix="$stage_dir/previous-install"
    stage_debug_registration "$registration_dir"
    mkdir -p -- "$previous_entries"

    cd "$HOME"
    registrations=()
    for path in "${debug_registration_paths[@]}"; do
        if [[ -e "$path" || -L "$path" ]]; then
            if [[ ! -f "$path" && ! -L "$path" ]]; then
                echo "Error: Debug registration target is not a file: $HOME/$path" >&2
                exit 1
            fi
            cp -a --parents -- "$path" "$previous_entries"
        fi
        registrations+=("$path")
    done

    prefix_publish_started=false
    touched_entries=()
    rollback_debug_install() {
        local status=$?
        local restore_failed=false path
        trap - EXIT
        if ((status != 0)); then
            echo "Info: restoring the previous Debug installation." >&2
            for path in "${touched_entries[@]}"; do
                if [[ -e "$previous_entries/$path" || -L "$previous_entries/$path" ]]; then
                    cp -a --remove-destination -- "$previous_entries/$path" "$path" || restore_failed=true
                else
                    rm -f -- "$path" || restore_failed=true
                fi
            done
            if [[ "$prefix_publish_started" == true ]]; then
                rm -rf -- "$install_prefix" || restore_failed=true
            fi
            if [[ -e "$previous_prefix" || -L "$previous_prefix" ]]; then
                mv -T -- "$previous_prefix" "$install_prefix" || restore_failed=true
            fi
            if [[ "$restore_failed" == true ]]; then
                touch "$stage_dir/retain-backup"
                echo "Error: Debug restore failed. Backup files remain in $stage_dir." >&2
            fi
        fi
        exit "$status"
    }
    trap rollback_debug_install EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM

    if [[ -e "$install_prefix" || -L "$install_prefix" ]]; then
        mv -T -- "$install_prefix" "$previous_prefix"
    fi
    prefix_publish_started=true
    mv -T -- "$staged_prefix" "$install_prefix"
    for path in "${registrations[@]}"; do
        if [[ -f "$registration_dir/$path" ]]; then
            mkdir -p -- "${path%/*}"
            touched_entries+=("$path")
            cp -a --remove-destination -- "$registration_dir/$path" "$path"
        elif [[ -e "$path" || -L "$path" ]]; then
            touched_entries+=("$path")
            rm -f -- "$path"
        fi
    done
)

# Complete the install into a staging tree before touching the active prefix.
# Keep it on the same filesystem for the isolated Debug directory swap.
stage_parent="${TMPDIR:-/tmp}"
if [[ "$install_mode" == "user" && "$build_type" == "Debug" ]]; then
    stage_parent="${install_prefix%/*}"
    mkdir -p "$stage_parent"
fi
stage_dir="$(mktemp -d "${stage_parent}/latte-install.XXXXXXXX")"
trap '[[ -f "$stage_dir/retain-backup" ]] || rm -rf -- "$stage_dir" 2>/dev/null || run_as_root rm -rf -- "$stage_dir"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
DESTDIR="$stage_dir" cmake --install .
staged_prefix="${stage_dir}${install_prefix}"
for artifact in \
        bin/latte-dock-ng \
        share/applications/org.kde.latte-dock.desktop \
        share/plasma/plasmoids/org.kde.latte.plasmoid/metadata.json \
        share/plasma/plasmoids/org.kde.latte.containment/metadata.json \
        share/plasma/shells/org.kde.latte.shell/metadata.json \
        share/kwin/scripts/lattewindowcolors/metadata.json \
        share/kwin/scripts/latteborderless/metadata.json \
        share/latte/indicators/default/metadata.json; do
    if [[ ! -s "${staged_prefix}/${artifact}" ]]; then
        echo "Error: staged install is missing ${artifact}." >&2
        exit 1
    fi
done
if [[ -n "$kde_install_qmldir" && ! -s "${stage_dir}${kde_install_qmldir}/org/kde/latte/core/qmldir" ]]; then
    echo "Error: staged install is missing the Latte core QML module." >&2
    exit 1
fi
mkdir -p "${staged_prefix}/share/latte-dock-ng"

# The installed manifest includes only this staged payload. Use CMake's
# installation rules for package resources so ebuild and script installs agree.
staged_manifest="${staged_prefix}/share/latte-dock-ng/install-manifest.txt"
(
    cd "$staged_prefix"
    # The directory scan can run before the output file is created.
    printf '%s/share/latte-dock-ng/install-manifest.txt\n' "$install_prefix"
    find . \( -type f -o -type l \) -print | while IFS= read -r entry; do
        printf '%s/%s\n' "$install_prefix" "${entry#./}"
    done
) | LC_ALL=C sort -u > "$staged_manifest"

# Serialize publication with other installs and uninstalls of this prefix.
lock_dir="$install_prefix"
if [[ "$install_mode" == "user" ]]; then
    lock_dir="${HOME}/.local"
    mkdir -p "$lock_dir"
fi
exec {install_lock}< "$lock_dir"
flock --exclusive "$install_lock"
if [[ "$install_mode" == "system" ]]; then
    require_unmanaged_latte_install
fi

if [[ "$install_mode" == "user" && "$build_type" == "Debug" ]]; then
    publish_debug_install
else
    previous_manifest="${install_prefix}/share/latte-dock-ng/install-manifest.txt"
    if [[ "$clean_install" != "true" && -f "$previous_manifest" ]]; then
        LC_ALL=C sort -u "$staged_manifest" "$previous_manifest" > "$stage_dir/overlay-manifest"
        mv -- "$stage_dir/overlay-manifest" "$staged_manifest"
    fi
    publish_shared_install
fi

# Remove caches and explicitly requested user data only after publication.
if [[ "$clean_install" == "true" ]]; then
    cleanup_cmd=(bash "${script_dir}/uninstall.sh" "--${install_mode}" --keep-install)
    if [[ "$purge_user_data" == "true" ]]; then
        cleanup_cmd+=(--purge-user-data)
    fi
    "${cleanup_cmd[@]}"
elif [[ "$purge_user_data" == "true" ]]; then
    echo "Warning: --purge-user-data is ignored when --no-clean is set."
fi
refresh_service_caches

# ── Save install metadata ─────────────────────────────────────────────────────
printf '%s\n' "$install_mode"   > "${build_dir}/.install-mode"
printf '%s\n' "$install_prefix" > "${build_dir}/.install-prefix"
if [[ -n "$kde_install_qmldir" ]]; then
    printf '%s\n' "$kde_install_qmldir" > "${build_dir}/.install-qmldir"
else
    rm -f -- "${build_dir}/.install-qmldir"
fi

# ── Post-install instructions ─────────────────────────────────────────────────
if [[ "$install_mode" == "user" && "$build_type" == "Debug" ]]; then
    printf 'Info: Run the isolated build with %s/.local/bin/latte-dock-ng-dev --replace\n' "$HOME"
elif [[ "$install_mode" == "user" ]]; then
    printf 'Info: Run the user build with %s/bin/latte-dock-ng --replace\n' "$install_prefix"
else
    echo "Info: System installation complete."
fi

kwin_effect_plugin=""
for candidate_dir in lib/qt6/plugins lib64/qt6/plugins lib/x86_64-linux-gnu/qt6/plugins lib/plugins lib64/plugins; do
    if [[ -f "${install_prefix}/${candidate_dir}/kwin/effects/plugins/latteliquidglass.so" ]]; then
        kwin_effect_plugin="${install_prefix}/${candidate_dir}/kwin/effects/plugins/latteliquidglass.so"
        break
    fi
done
if [[ -n "$kwin_effect_plugin" ]]; then
    kwin_system_plugins="$(kwin_system_plugins_dir)"
    if [[ "$install_kwin_glass" == "true" ]]; then
        system_glass_plugin="${kwin_system_plugins}/latteliquidglass.so"
        if [[ -e "$system_glass_plugin" || -L "$system_glass_plugin" ]]; then
            source "${script_dir}/scripts/check-system-package.sh"
            printf '%s\n' "$system_glass_plugin" > "$stage_dir/glass-candidate.txt"
            if ! glass_owned="$(find_package_owned_paths "$stage_dir/glass-candidate.txt")"; then
                echo "Error: could not check package ownership for $system_glass_plugin." >&2
                exit 1
            fi
            if [[ -n "$glass_owned" ]]; then
                echo "Error: system glass effect is managed by a system package: $system_glass_plugin" >&2
                echo "      Update or remove the distribution package instead of overwriting it." >&2
                exit 1
            fi
        fi
        dry_run="false"
        unload_kwin_liquid_glass
        glass_tmp="${kwin_system_plugins}/.latteliquidglass.so.tmp.$$"
        if (( EUID == 0 )); then
            mkdir -p -- "$kwin_system_plugins"
            cp -- "$kwin_effect_plugin" "$glass_tmp"
            chmod 755 "$glass_tmp"
            mv -f -- "$glass_tmp" "$system_glass_plugin"
        else
            sudo mkdir -p -- "$kwin_system_plugins"
            sudo cp -- "$kwin_effect_plugin" "$glass_tmp"
            sudo chmod 755 "$glass_tmp"
            sudo mv -f -- "$glass_tmp" "$system_glass_plugin"
        fi
        printf 'Info: Bundled glass effect installed/updated atomically to %s\n' "$system_glass_plugin"
        echo "      Restart the Plasma session after installing or updating that binary so KWin loads the new binary."
    elif [[ "$install_mode" == "user" ]]; then
        printf 'Info: Optional glass effect is outside KWin system plugin search paths: %s\n' "$kwin_effect_plugin"
        printf 'Info: Liquid Glass / Frosted Glass use native blur fallback unless you copy it system-wide:\n'
        printf '      sudo install -Dm755 "%s" "%s/latteliquidglass.so"\n' "$kwin_effect_plugin" "$kwin_system_plugins"
        echo "      Restart the Plasma session after installing or updating that binary so KWin loads the new binary."
        if [[ -f "${kwin_system_plugins}/latteliquidglass.so" ]] && ! cmp -s -- "$kwin_effect_plugin" "${kwin_system_plugins}/latteliquidglass.so"; then
            echo "      Warning: the existing system glass effect binary differs from this build:"
            echo "               ${kwin_system_plugins}/latteliquidglass.so"
            echo "               Re-run with --install-kwin-glass to update it atomically."
        fi
    else
        printf 'Info: Bundled glass effect is in KWin plugin directory (%s). Restart the Plasma session if an older\n' "$kwin_system_plugins"
        echo "      effect binary was already loaded in this session so KWin loads the new binary."
    fi
elif [[ "$install_kwin_glass" == "true" ]]; then
    echo "Info: --install-kwin-glass requested, but this build did not produce latteliquidglass.so (KWin headers missing?)."
fi
