# Shared by the source install and uninstall entry points.

require_unmanaged_latte_install() {
    local package_db
    for package_db in /var/db/pkg/kde-misc/latte-dock-ng-*/CONTENTS; do
        if [[ -f "$package_db" ]]; then
            echo "Error: Portage manages the system Latte Dock NG installation." >&2
            return 1
        fi
    done

    # Check the installed package even if its executable is missing. Also
    # check the executable owner to recognize locally renamed packages.
    if command -v dpkg-query >/dev/null 2>&1 &&
        { [[ "$(dpkg-query -W -f='${db:Status-Status}' latte-dock-ng 2>/dev/null)" == installed ]] ||
            dpkg-query -S /usr/bin/latte-dock-ng >/dev/null 2>&1; }; then
        echo "Error: dpkg manages the system Latte Dock NG installation." >&2
        return 1
    fi
    if command -v rpm >/dev/null 2>&1 &&
        { rpm -q latte-dock-ng >/dev/null 2>&1 || rpm -qf /usr/bin/latte-dock-ng >/dev/null 2>&1; }; then
        echo "Error: RPM manages the system Latte Dock NG installation." >&2
        return 1
    fi
    if command -v pacman >/dev/null 2>&1 &&
        { pacman -Q latte-dock-ng >/dev/null 2>&1 || pacman -Qo /usr/bin/latte-dock-ng >/dev/null 2>&1; }; then
        echo "Error: pacman manages the system Latte Dock NG installation." >&2
        return 1
    fi
}
