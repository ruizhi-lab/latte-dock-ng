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
        if ((EUID != 0)); then
            sudo_cmd=(sudo)
        fi
    else
        # shellcheck disable=SC2034
        install_prefix="${HOME}/.local"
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
