# SPDX-License-Identifier: GPL-2.0-or-later
# Shared paths and desktop cache handling for source installs.

# shellcheck disable=SC2034
debug_registration_paths=(
    .config/latte-dock-ng/dev-env.sh
    .local/share/applications/org.kde.latte-dock.dev.desktop
    .local/share/applications/org.kde.latte-dock.preview.dev.desktop
    .local/bin/latte-dock-ng-dev
)
declare -a user_homes=()

validate_user_mode_home() {
    local euid="$1" sudo_user="$2" home_owner_uid="$3"
    if [[ "$euid" != "0" ]]; then
        return 0
    fi
    if [[ -n "$sudo_user" && "$sudo_user" != "root" ]]; then
        echo "Error: refusing --user mode as root with SUDO_USER='$sudo_user'. Run without sudo as the target user so user files stay in that user's own home." >&2
        return 1
    fi
    if [[ "$home_owner_uid" != "0" ]]; then
        echo "Error: refusing --user mode as root for a non-root-owned HOME. Run without sudo as the target user so user files stay in that user's own home." >&2
        return 1
    fi
    return 0
}

resolve_install_mode() {
    if [[ "$install_mode" == "auto" ]]; then
        if ((EUID == 0)); then
            install_mode="system"
        else
            install_mode="user"
        fi
    fi

    sudo_cmd=()
    if [[ "$install_mode" == "system" ]]; then
        install_prefix="/usr"
        install_prefix="$(realpath -m -- "$install_prefix")"
        if ((EUID != 0)); then
            sudo_cmd=(sudo)
        fi
    else
        if [[ -z "${HOME:-}" ]]; then
            echo "Error: HOME must be set for a user install." >&2
            return 1
        fi
        local home_owner_uid
        if [[ -e "$HOME" ]]; then
            home_owner_uid="$(stat -c '%u' -- "$HOME" 2>/dev/null || true)"
        else
            home_owner_uid="$EUID"
        fi
        validate_user_mode_home "$EUID" "${SUDO_USER:-}" "$home_owner_uid" || return 1
        HOME="$(realpath -m -- "$HOME")"
        export HOME
        # shellcheck disable=SC2034
        install_prefix="$(realpath -m -- "${HOME}/.local")"
    fi
}

run_as_root() {
    "${sudo_cmd[@]}" "$@"
}

detect_user_homes() {
    user_homes=()
    sudo_home=""
    if [[ -d "${HOME:-}" ]]; then
        user_homes+=("$HOME")
    fi
    # User-mode cleanup must never touch other users' homes.
    if [[ "${install_mode:-}" == "user" ]]; then
        return 0
    fi
    if [[ -n "${SUDO_USER:-}" && "$SUDO_USER" != "root" ]]; then
        sudo_home="$(getent passwd "$SUDO_USER" 2>/dev/null | cut -d: -f6 || true)"
        sudo_home="${sudo_home:-/home/$SUDO_USER}"
        if [[ -d "$sudo_home" && "$sudo_home" != "${HOME:-}" ]]; then
            user_homes+=("$sudo_home")
        fi
    fi
}

run_for_user_home() {
    local user_home="$1"
    shift
    if ((EUID != 0)); then
        "$@" >/dev/null 2>&1 || true
        return
    fi

    local target_user
    if [[ -n "${sudo_home:-}" && "$sudo_home" == "$user_home" ]]; then
        target_user="$SUDO_USER"
    else
        target_user="$(stat -c '%U' "$user_home" 2>/dev/null || basename "$user_home")"
    fi
    if [[ "$target_user" == root ]]; then
        "$@" >/dev/null 2>&1 || true
    else
        local command
        printf -v command '%q ' "$@"
        if command -v runuser >/dev/null 2>&1; then
            runuser -l "$target_user" -s /bin/bash -c "$command" >/dev/null 2>&1 || true
        else
            su -l "$target_user" -s /bin/bash -c "$command" >/dev/null 2>&1 || true
        fi
    fi
}

refresh_kde_service_cache() {
    local tool
    for tool in kbuildsycoca6 kbuildsycoca5 kbuildsycoca; do
        if command -v "$tool" >/dev/null 2>&1; then
            if [[ "${dry_run:-false}" == "true" ]]; then
                printf '%s --noincremental # home: %q\n' "$tool" "$1"
            else
                run_for_user_home "$1" "$tool" --noincremental
            fi
            return
        fi
    done
}

refresh_desktop_database() {
    local applications_dir="$1"
    local user_home="${2:-}"
    [[ -d "$applications_dir" ]] && command -v update-desktop-database >/dev/null 2>&1 || return 0
    if [[ "${dry_run:-false}" == "true" ]]; then
        printf 'update-desktop-database %q\n' "$applications_dir"
    elif [[ -n "$user_home" ]]; then
        run_for_user_home "$user_home" update-desktop-database "$applications_dir"
    else
        run_as_root update-desktop-database "$applications_dir" >/dev/null 2>&1 || true
    fi
}

qt6_query() {
    local query="$1" tool path
    for tool in qtpaths6 /usr/lib64/qt6/bin/qtpaths6 /usr/lib/qt6/bin/qtpaths6 qtpaths; do
        if command -v "$tool" >/dev/null 2>&1; then
            path="$("$tool" --query "$query" 2>/dev/null || true)"
            if [[ -n "$path" ]]; then
                printf '%s\n' "$path"
                return 0
            fi
        fi
    done
    return 1
}

# Print candidate Qt6 plugin roots below prefix, including multiarch triples.
qt6_plugin_dirs_for_prefix() {
    local prefix="$1" dir
    printf '%s\n' \
        "${prefix}/lib/qt6/plugins" \
        "${prefix}/lib64/qt6/plugins" \
        "${prefix}/lib/x86_64-linux-gnu/qt6/plugins" \
        "${prefix}/lib/plugins" \
        "${prefix}/lib64/plugins"
    dir="$(qt6_query QT_INSTALL_PLUGINS || true)"
    case "$dir" in
        "$prefix"/*) printf '%s\n' "$dir" ;;
        /usr/local/*) printf '%s/%s\n' "$prefix" "${dir#/usr/local/}" ;;
        /usr/*)       printf '%s/%s\n' "$prefix" "${dir#/usr/}" ;;
    esac
    (
        shopt -s nullglob
        for dir in "${prefix}"/lib/*/qt6/plugins "${prefix}"/lib/*/plugins; do
            if [[ -d "$dir" ]]; then
                printf '%s\n' "$dir"
            fi
        done
    )
}

# Print candidate Qt6 QML roots below prefix, including multiarch triples.
qt6_qml_dirs_for_prefix() {
    local prefix="$1" dir
    printf '%s\n' \
        "${prefix}/lib64/qt6/qml" \
        "${prefix}/lib/qt6/qml" \
        "${prefix}/lib/x86_64-linux-gnu/qt6/qml" \
        "${prefix}/lib64/qml" \
        "${prefix}/lib/qml"
    dir="$(qt6_query QT_INSTALL_QML || true)"
    case "$dir" in
        "$prefix"/*) printf '%s\n' "$dir" ;;
        /usr/local/*) printf '%s/%s\n' "$prefix" "${dir#/usr/local/}" ;;
        /usr/*)       printf '%s/%s\n' "$prefix" "${dir#/usr/}" ;;
    esac
    (
        shopt -s nullglob
        for dir in "${prefix}"/lib/*/qt6/qml "${prefix}"/lib/*/qml; do
            if [[ -d "$dir" ]]; then
                printf '%s\n' "$dir"
            fi
        done
    )
}

qt6_system_plugins_dir() {
    local dir
    dir="$(qt6_query QT_INSTALL_PLUGINS || true)"
    if [[ -z "$dir" ]]; then
        if [[ -d /usr/lib64/qt6 ]]; then
            dir="/usr/lib64/qt6/plugins"
        else
            dir="/usr/lib/qt6/plugins"
        fi
    fi
    printf '%s\n' "$dir"
}

kwin_system_plugins_dir() {
    if [[ -n "${LATTE_KWIN_SYSTEM_PLUGINS_DIR:-}" ]]; then
        printf '%s\n' "${LATTE_KWIN_SYSTEM_PLUGINS_DIR}"
        return
    fi
    printf '%s/kwin/effects/plugins\n' "$(qt6_system_plugins_dir)"
}

# Best-effort unload before removing a system KWin effect binary so running KWin
# instances do not keep a deleted module's D-Bus service and background state.
unload_kwin_liquid_glass() {
    [[ "${dry_run:-false}" != "true" ]] || return 0
    local qdbus_bin="" candidate
    for candidate in qdbus6 /usr/lib64/qt6/bin/qdbus /usr/lib/qt6/bin/qdbus; do
        if command -v "$candidate" >/dev/null 2>&1; then
            qdbus_bin="$candidate"
            break
        fi
    done
    [[ -n "$qdbus_bin" ]] || return 0

    local user_home uid runtime bus user_name
    for user_home in "${user_homes[@]}"; do
        [[ -d "$user_home" ]] || continue
        uid="$(stat -c '%u' "$user_home" 2>/dev/null || true)"
        [[ "$uid" =~ ^[0-9]+$ ]] || continue
        runtime="/run/user/$uid"
        if [[ -n "${XDG_RUNTIME_DIR:-}" && -d "${XDG_RUNTIME_DIR}" \
                && "$(stat -c '%u' "${XDG_RUNTIME_DIR}" 2>/dev/null || true)" == "$uid" ]]; then
            runtime="${XDG_RUNTIME_DIR}"
        fi
        bus="${runtime}/bus"
        [[ -S "$bus" ]] || continue
        if (( EUID == 0 )) && [[ "$uid" != "0" ]]; then
            user_name="$(stat -c '%U' "$user_home" 2>/dev/null || true)"
            if [[ -n "$user_name" && "$user_name" != "root" ]] && command -v runuser >/dev/null 2>&1; then
                runuser -u "$user_name" -- env XDG_RUNTIME_DIR="$runtime" DBUS_SESSION_BUS_ADDRESS="unix:path=$bus" \
                    "$qdbus_bin" org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect latteliquidglass >/dev/null 2>&1 || true
            fi
        else
            XDG_RUNTIME_DIR="$runtime" DBUS_SESSION_BUS_ADDRESS="unix:path=$bus" \
                "$qdbus_bin" org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect latteliquidglass >/dev/null 2>&1 || true
        fi
    done
}
