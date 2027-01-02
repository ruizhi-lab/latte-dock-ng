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

# Read each package database once, even for manifests with many files.
list_system_package_paths() {
    export LC_ALL=C
    if command -v dpkg-query >/dev/null 2>&1 && [[ -s /var/lib/dpkg/status ]]; then
        dpkg-query -S '/*' | awk 'index($0, ": /") { print substr($0, index($0, ": /") + 2) }' || return
    fi
    if command -v rpm >/dev/null 2>&1; then
        rpm -qal || return
    fi
    if command -v pacman >/dev/null 2>&1; then
        pacman -Qlq || return
    fi
    if [[ -d /var/db/pkg ]]; then
        find /var/db/pkg -mindepth 3 -maxdepth 3 -type f -name CONTENTS -exec awk '
            /^obj / { sub(/^obj /, ""); sub(/ [^ ]+ [^ ]+$/, ""); print }
            /^sym / { sub(/^sym /, ""); sub(/ -> .*/, ""); print }
            /^dir / { sub(/^dir /, ""); print }
        ' {} + || return
    fi
}

find_package_owned_paths() {
    local candidates="$1"
    local alias target aliases=""
    [[ -s "$candidates" ]] || return 0

    # Package databases can retain pre-usrmerge spellings. Compare those
    # entries with the paths reached through the host's actual aliases.
    for alias in /bin /sbin /lib /lib32 /lib64; do
        if [[ -L "$alias" ]]; then
            target="$(realpath -- "$alias")" || return
            aliases+="$alias=$target "
        fi
    done
    list_system_package_paths | awk -v aliases="$aliases" '
        BEGIN {
            n = split(aliases, entries, " ")
            for (i = 1; i <= n; ++i) {
                split(entries[i], pair, "=")
                links[pair[1]] = pair[2]
            }
        }
        function normalized(path, prefix) {
            sub(/\/$/, "", path)
            for (prefix in links) {
                if (path == prefix || index(path, prefix "/") == 1) {
                    return links[prefix] substr(path, length(prefix) + 1)
                }
            }
            return path
        }
        FILENAME != "-" {
            path = normalized($0)
            paths[$0] = path
            candidates[path] = 1
            next
        }
        /^\// {
            path = normalized($0)
            if (path in candidates) {
                owned[path] = 1
            }
        }
        END {
            for (path in paths) {
                if (paths[path] in owned) {
                    print path
                }
            }
        }
    ' "$candidates" - | LC_ALL=C sort -u
}
