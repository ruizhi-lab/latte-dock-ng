from pathlib import Path
import os
import shutil
import socket
import subprocess
import tempfile


repo = Path(__file__).resolve().parents[1]
bash_path = shutil.which("bash")
assert bash_path is not None
bash_shebang = f"#!{bash_path}\n"


def write_executable(path, content):
    path.write_text(content.replace("#!/usr/bin/env bash\n", bash_shebang))
    path.chmod(0o755)


def copy_install_helpers(destination):
    helpers = destination / "scripts"
    helpers.mkdir(exist_ok=True)
    for name in ("install-common.sh", "publish-shared-install.sh"):
        shutil.copy(repo / f"scripts/{name}", helpers)


with tempfile.TemporaryDirectory(prefix="latte-script-test-") as temporary_directory:
    test_root = Path(temporary_directory)
    home = test_root / "home"
    home.mkdir()
    prefix = home / ".local"
    cache_home = test_root / "custom-cache"
    runtime_dir = test_root / "runtime"
    environment = dict(
        os.environ, HOME=str(home), USER="isolated", SUDO_USER="",
        XDG_CACHE_HOME=str(cache_home), XDG_RUNTIME_DIR=str(runtime_dir),
    )
    # CI supplies a candidate version. Each fixture controls its own override.
    environment.pop("LATTE_RELEASE_VERSION", None)

    files = [
        "lib64/plugins/kf6/packagestructure/latte_indicator.so",
        "lib64/plugins/plasma/containmentactions/org.kde.latte.contextmenu.so",
        "share/icons/hicolor/16x16/apps/latte-dock-ng.svg",
        "share/locale/zh_CN/LC_MESSAGES/latte-dock.mo",
        "share/locale/zh_CN/LC_MESSAGES/plasma_applet_org.kde.latte.separator.mo",
        "share/locale/zh_CN/LC_MESSAGES/plasma_applet_org.kde.latte.spacer.mo",
        "share/icons/hicolor/16x16/apps/unrelated.svg",
        "lib64/qt6/qml/org/kde/plasma/private/taskmanager/qmldir",
    ]
    packages = [
        "share/plasma/plasmoids/org.kde.latte.separator",
        "share/plasma/plasmoids/org.kde.latte.spacer",
    ]
    kwin_scripts = [
        "share/kwin/scripts/lattewindowcolors/metadata.json",
        "share/kwin/scripts/latteborderless/metadata.json",
    ]
    for relative_path in files + kwin_scripts + [f"{package}/metadata.desktop" for package in packages]:
        path = prefix / relative_path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("fixture")

    guide = prefix / "share/latte-dock-ng/help/zh_CN/index.html"
    guide.parent.mkdir(parents=True)
    guide.write_text("offline help")

    cache_files = [
        home / ".cache/latte-dock/legacy-cache",
        home / ".cache/lattedock/qmlcache/compiled.qmlc",
        cache_home / "lattedock/qmlcache/compiled.qmlc",
        runtime_dir / "cache/lattedock/qmlcache/compiled.qmlc",
    ]
    for cache_file in cache_files:
        cache_file.parent.mkdir(parents=True, exist_ok=True)
        cache_file.write_text("rebuildable")
    unrelated_cache = runtime_dir / "cache/plasmashell"
    unrelated_cache.mkdir()

    config = home / ".config/lattedockrc"
    config.parent.mkdir(parents=True, exist_ok=True)
    config.write_text("keep")

    source_copy = test_root / "src"
    source_copy.mkdir()
    shutil.copy(repo / "uninstall.sh", source_copy)
    copy_install_helpers(source_copy)
    uninstall_command = ["bash", str(source_copy / "uninstall.sh"), "--user"]
    for arguments, message in (
        (["--manifest", str(test_root / "missing-manifest.txt")], "cannot read uninstall manifest"),
        (["--manifest", "--dry-run"], "--manifest requires a path"),
        (["--manifest="], "--manifest requires a path"),
    ):
        rejected = subprocess.run(
            [*uninstall_command, *arguments],
            env=environment, capture_output=True, text=True,
        )
        assert rejected.returncode == 2 and message in rejected.stderr, rejected
        assert guide.is_file() and config.read_text() == "keep"
        assert all(cache_file.is_file() for cache_file in cache_files)
    kwin_effect_files = [
        prefix / "lib64/qt6/plugins/kwin/effects/plugins/latteliquidglass.so",
        prefix / "lib/x86_64-linux-gnu/qt6/plugins/kwin/effects/plugins/latteliquidglass.so",
    ]
    for path in kwin_effect_files:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("kwin effect")
    subprocess.run(
        ["bash", str(source_copy / "uninstall.sh"), "--user", "--no-purge-user-data"],
        env=environment,
        check=True,
        stdout=subprocess.DEVNULL,
    )
    for path in kwin_effect_files:
        assert not path.exists(), path
    for relative_path in files[:6]:
        assert not (prefix / relative_path).exists(), relative_path
    for relative_path in files[6:]:
        assert (prefix / relative_path).exists(), relative_path
    for package in packages:
        assert not (prefix / package).exists(), package
    for relative_path in kwin_scripts:
        assert not (prefix / relative_path).exists(), relative_path
    assert config.exists()
    assert not guide.exists()
    assert all(not cache_file.parent.exists() for cache_file in cache_files)
    assert unrelated_cache.is_dir()

    # Only explicitly marked legacy taskmanager modules belong to Latte.
    legacy_module = prefix / "lib64/qml/org/kde/plasma/private/taskmanager"
    legacy_module.mkdir(parents=True)
    (legacy_module / ".latte-fallback-module").write_text("owned")
    subprocess.run(
        ["bash", str(source_copy / "uninstall.sh"), "--user", "--no-purge-user-data", "--dry-run"],
        env=environment,
        check=True,
        stdout=subprocess.DEVNULL,
    )
    assert legacy_module.exists()
    subprocess.run(
        ["bash", str(source_copy / "uninstall.sh"), "--user", "--no-purge-user-data"],
        env=environment,
        check=True,
        stdout=subprocess.DEVNULL,
    )
    assert not legacy_module.exists()

    # Older installs have no published manifest, but their default build tree
    # can provide one when its metadata matches the requested installation.
    build_artifact = prefix / "share/build-manifest-artifact"
    build_artifact.write_text("remove")
    build_dir = source_copy / "build-user-isolated"
    build_dir.mkdir()
    (build_dir / ".install-mode").write_text("user\n")
    (build_dir / ".install-prefix").write_text(f"{prefix}\n")
    (build_dir / "install_manifest.txt").write_text(f"{build_artifact}\n")
    result = subprocess.run(
        ["bash", str(source_copy / "uninstall.sh"), "--user", "--no-purge-user-data"],
        env=environment, check=True, capture_output=True, text=True,
    )
    assert f"Using uninstall manifest: {build_dir / 'install_manifest.txt'}" in result.stdout
    assert "Warning: uninstall manifest not found" not in result.stdout
    assert not build_artifact.exists()

    # Persisted manifests support custom build directories and reject escapes.
    outside_file = test_root / "unrelated"
    outside_file.write_text("keep")
    custom_file = prefix / "share/custom-artifact"
    custom_file.parent.mkdir(parents=True, exist_ok=True)
    custom_file.write_text("remove")
    manifest = prefix / "share/latte-dock-ng/install-manifest.txt"
    manifest.parent.mkdir(parents=True, exist_ok=True)
    manifest.write_text(f"{custom_file}\n{outside_file}\n")
    subprocess.run(
        [*uninstall_command, f"--manifest={manifest}", "--no-purge-user-data"],
        env=environment,
        check=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    assert not custom_file.exists()
    assert outside_file.exists()

    # Configure and compile failures must not invoke pre-install cleanup.
    shutil.copy(repo / "install.sh", source_copy)
    write_executable(source_copy / "uninstall.sh", '#!/usr/bin/env bash\ntouch "${HOME}/cleanup-called"\n')
    fake_tools = test_root / "tools"
    fake_tools.mkdir()
    cmake = fake_tools / "cmake"
    write_executable(cmake, "#!/usr/bin/env bash\nexit 73\n")
    environment["PATH"] = f"{fake_tools}:{environment['PATH']}"

    for arguments in (["--build-dir", "--clean-build"], ["--build-dir="]):
        rejected = subprocess.run(
            ["bash", str(source_copy / "install.sh"), "--user", *arguments],
            env=environment, capture_output=True, text=True,
        )
        assert rejected.returncode == 2 and "--build-dir requires a path" in rejected.stderr, rejected

    for arguments, message in (
        (["DefinitelyNotAType"], "unsupported build type 'DefinitelyNotAType'"),
        (["Debug", "Release"], "multiple build types provided"),
    ):
        rejected = subprocess.run(
            ["bash", str(source_copy / "install.sh"), "--user", *arguments],
            env=environment, capture_output=True, text=True,
        )
        assert rejected.returncode == 2 and message in rejected.stderr, rejected

    install_command = [
        "bash", str(source_copy / "install.sh"), "--user",
        "--build-dir", str(test_root / "build"), "--jobs", "1",
    ]
    result = subprocess.run(
        install_command,
        env=environment, capture_output=True, text=True,
    )
    assert result.returncode == 73, result
    assert not (home / "cleanup-called").exists()

    write_executable(cmake, '#!/usr/bin/env bash\n[[ "$1" != "--build" ]] || exit 74\nexit 0\n')
    result = subprocess.run(
        install_command,
        env=environment, capture_output=True, text=True,
    )
    assert result.returncode == 74, result
    assert not (home / "cleanup-called").exists()

    # latte/indicators also holds indicators installed through "Get New
    # Indicators" (KNewStuff). Install, pre-install cleanup and uninstall may
    # only replace Latte's own packages there, never the downloaded ones.
    install_source = test_root / "install-src"
    install_source.mkdir()
    shutil.copy(repo / "install.sh", install_source)
    shutil.copy(repo / "uninstall.sh", install_source)
    copy_install_helpers(install_source)
    shutil.copytree(repo / "indicators", install_source / "indicators")
    for package in ["containment", "plasmoid", "separator", "shell"]:
        (install_source / package / "package").mkdir(parents=True)
    install_tools = test_root / "install-tools"
    install_tools.mkdir()
    succeeding_tools = {
        # Emulate CMake's DESTDIR output without building the application.
        "cmake": """#!/usr/bin/env bash
set -eu
case "$1" in
    --install)
        [[ "${LATTE_TEST_STAGE_FAIL:-0}" == 0 ]] || exit 75
        [[ "${LATTE_TEST_STAGE_INCOMPLETE:-0}" == 0 ]] || exit 0
        install_prefix=$(cat .test-prefix)
        qml_dir="$install_prefix/lib/qt6/qml"
        if [[ -f .test-qml-dir ]]; then qml_dir=$(cat .test-qml-dir); fi
        staged="${DESTDIR:?}$install_prefix"
        install -d "$staged/bin" "$staged/share/applications" "$DESTDIR$qml_dir/org/kde/latte/core"
        printf '#!/usr/bin/env bash\nprintf "%%s\\n" "$XDG_DATA_DIRS"\n' > "$staged/bin/latte-dock-ng"
        chmod +x "$staged/bin/latte-dock-ng"
        printf '[Desktop Entry]\nExec=%s/bin/latte-dock-ng\n' "$install_prefix" > "$staged/share/applications/org.kde.latte-dock.desktop"
        if [[ "${LATTE_TEST_SKIP_PREVIEW:-0}" == 0 ]]; then
            printf '[Desktop Entry]\nExec=%s/bin/latte-dock-ng-preview\n' "$install_prefix" > "$staged/share/applications/org.kde.latte-dock.preview.desktop"
        fi
        printf 'module org.kde.latte.core\n' > "$DESTDIR$qml_dir/org/kde/latte/core/qmldir"
        for script in lattewindowcolors latteborderless; do
            mkdir -p "$staged/share/kwin/scripts/$script"
            printf '{}\n' > "$staged/share/kwin/scripts/$script/metadata.json"
        done
        for package in plasmoids/org.kde.latte.plasmoid plasmoids/org.kde.latte.containment shells/org.kde.latte.shell; do
            mkdir -p "$staged/share/plasma/$package/contents/ui" "$staged/share/plasma/$package/contents/config"
            printf '{}\n' > "$staged/share/plasma/$package/metadata.json"
            printf 'Item {}\n' > "$staged/share/plasma/$package/contents/ui/main.qml"
            printf '<kcfg/>\n' > "$staged/share/plasma/$package/contents/config/main.xml"
        done
        if [[ "${LATTE_TEST_WITH_KWIN_PLUGIN:-0}" == 1 ]]; then
            plugdir="lib/qt6/plugins"
            if [[ -f .test-plugin-dir ]]; then
                plugdir=$(cat .test-plugin-dir)
                plugdir="${plugdir#${install_prefix}/}"
            fi
            install -d "$staged/$plugdir/kwin/effects/plugins"
            printf 'kwin effect\n' > "$staged/$plugdir/kwin/effects/plugins/latteliquidglass.so"
        fi
        source_dir="${LATTE_TEST_INSTALL_SOURCE:?}"
        mkdir -p "$staged/share/latte/indicators"
        cp -R "$source_dir"/indicators/default "$source_dir"/indicators/org.kde.latte.plasmatabstyle "$staged/share/latte/indicators/"
        ;;
    --build) printf '%s\\n' "$@" > .test-build-args ;;
    *)
        for arg in "$@"; do
            case "$arg" in
                -DVERSION=*|-UVERSION) printf '%s' "$arg" > .test-version ;;
                -DCMAKE_BUILD_TYPE=*) printf '%s' "${arg#*=}" > .test-build-type ;;
                -DCMAKE_INSTALL_PREFIX=*) printf '%s' "${arg#*=}" > .test-prefix ;;
                -DKDE_INSTALL_QMLDIR=*) printf '%s' "${arg#*=}" > .test-qml-dir ;;
                -DKDE_INSTALL_QTPLUGINDIR=*) printf '%s' "${arg#*=}" > .test-plugin-dir ;;
                -UKDE_INSTALL_QMLDIR) rm -f .test-qml-dir ;;
                -UKDE_INSTALL_QTPLUGINDIR) rm -f .test-plugin-dir ;;
                -UKDE_INSTALL_USE_QT_SYS_PATHS) rm -f .test-qt-system-paths ;;
            esac
        done
        ;;
esac
""",
        "kbuildsycoca6": "#!/usr/bin/env bash\nexit 0\n",
        "update-desktop-database": "#!/usr/bin/env bash\nexit 0\n",
        "sudo": '#!/usr/bin/env bash\nexec "$@"\n',
        # Simulate the staging scan running before the manifest exists.
        "find": (
            '#!/usr/bin/env bash\nset -o pipefail\n'
            'if [[ "$PWD" == */latte-install.*/* && "$1" == . ]]; then\n'
            f'    "{shutil.which("find")}" "$@" | sed "\\|^\\./share/latte-dock-ng/install-manifest\\.txt$|d"\n'
            'else\n'
            f'    exec "{shutil.which("find")}" "$@"\n'
            'fi\n'
        ),
    }
    write_executable(
        install_tools / "qdbus6",
        '#!/usr/bin/env bash\n'
        'printf "%s|%s|%s\\n" "${XDG_RUNTIME_DIR:-}" "${DBUS_SESSION_BUS_ADDRESS:-}" "$*" >> "${LATTE_TEST_QDBUS_LOG:?}"\n',
    )
    for name, script in succeeding_tools.items():
        write_executable(install_tools / name, script)
    qdbus_log = test_root / "qdbus.log"
    runtime_dir.mkdir(parents=True, exist_ok=True)
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as bus_socket:
        bus_socket.bind(str(runtime_dir / "bus"))
    install_environment = dict(
        environment, PATH=f"{install_tools}:{os.environ['PATH']}",
        LATTE_TEST_INSTALL_SOURCE=str(install_source),
        LATTE_TEST_QDBUS_LOG=str(qdbus_log),
    )

    # Run the public system entry points with fake package databases. The
    # guard must stop both scripts before a build, sudo, or any removal.
    guard = repo / "scripts/check-system-package.sh"
    fake_package_db = test_root / "portage"
    (install_source / "scripts" / guard.name).write_text(
        guard.read_text().replace("/var/db/pkg", str(fake_package_db))
    )
    package_queries = {
        "dpkg-query": ("-W", "-S", "dpkg"),
        "rpm": ("-q", "-qf", "RPM"),
        "pacman": ("-Q", "-Qo", "pacman"),
    }
    for tool in package_queries:
        query = install_tools / tool
        write_executable(
            query,
            '#!/usr/bin/env bash\n'
            'case "${0##*/} $1 $2" in\n'
            '    "dpkg-query -S /*"|"rpm -qal "|"pacman -Qlq ")\n'
            '        if [[ -n "${LATTE_TEST_OWNED_PATH:-}" && "${0##*/}" == "${LATTE_TEST_PATH_MANAGER:-}" ]]; then\n'
            '            if [[ "${0##*/}" == dpkg-query ]]; then printf "fixture: "; fi\n'
            '            printf "%s\\n" "$LATTE_TEST_OWNED_PATH"\n'
            '        fi; exit 0 ;;\n'
            'esac\n'
            '[[ "${0##*/} $1" == "${LATTE_TEST_OWNER_QUERY:-}" ]] || exit 1\n'
            'if [[ "${0##*/} $1" == "dpkg-query -W" ]]; then printf installed; fi\n'
        )

    for tool, (package_flag, owner_flag, manager) in package_queries.items():
        for flag in (package_flag, owner_flag):
            for script, arguments in (("install.sh", []), ("uninstall.sh", ["--dry-run"])):
                blocked = subprocess.run(
                    ["bash", str(install_source / script), "--system", *arguments],
                    env=dict(install_environment, LATTE_TEST_OWNER_QUERY=f"{tool} {flag}"),
                    capture_output=True, text=True,
                )
                assert blocked.returncode == 1, blocked
                assert f"{manager} manages the system Latte Dock NG installation." in blocked.stderr, blocked
    assert not (install_source / "build").exists()


    # The real system entry points operate on a disposable prefix with fake
    # package databases. A differently named package owns only a desktop file.
    system_prefix = test_root / "system-prefix"
    system_prefix.mkdir()
    common_script = install_source / "scripts/install-common.sh"
    system_prefix_assignment = 'install_prefix="/usr"'
    common_source = common_script.read_text()
    assert system_prefix_assignment in common_source
    common_script.write_text(common_source.replace(
        system_prefix_assignment, f'install_prefix="{system_prefix}"',
    ))
    system_build = test_root / "system-build"
    system_build.mkdir()
    for override in (".test-qml-dir", ".test-plugin-dir", ".test-qt-system-paths"):
        (system_build / override).write_text(str(prefix / "opt/latte-dock-ng-dev"))
    for script in ("install.sh", "uninstall.sh"):
        script_path = install_source / script
        script_path.write_text(
            script_path.read_text()
            .replace('"/usr/local', f'"{test_root}/legacy')
            .replace('"/usr/lib', f'"{system_prefix}/lib')
        )
    guard_path = install_source / "scripts" / guard.name
    fake_status = test_root / "dpkg-status"
    fake_status.write_text("fixture")
    guard_path.write_text(guard_path.read_text().replace("/var/lib/dpkg/status", str(fake_status)))

    desktop = system_prefix / "share/applications/org.kde.latte-dock.desktop"
    desktop.parent.mkdir(parents=True)
    desktop.write_text("Package desktop")
    system_binary = system_prefix / "bin/latte-dock-ng"
    system_manifest = system_prefix / "share/latte-dock-ng/install-manifest.txt"
    system_install = [
        "bash", str(install_source / "install.sh"), "--system",
        "--build-dir", str(system_build), "--jobs", "1",
    ]
    system_uninstall = ["bash", str(install_source / "uninstall.sh"), "--system"]
    for tool in package_queries:
        owned_environment = dict(
            install_environment, LATTE_TEST_PATH_MANAGER=tool, LATTE_TEST_OWNED_PATH=str(desktop)
        )
        # Check each package database independently before writing any file.
        blocked = subprocess.run(system_install, env=owned_environment, capture_output=True, text=True)
        assert blocked.returncode == 1 and str(desktop) in blocked.stderr, blocked
        assert desktop.read_text() == "Package desktop" and not system_binary.exists()

    # Once the package releases the file, migration to a source install works.
    subprocess.run(system_install, env=install_environment, check=True, stdout=subprocess.DEVNULL)
    assert system_binary.exists() and system_manifest.exists()
    assert not (system_build / ".test-qml-dir").exists()
    assert not (system_build / ".test-plugin-dir").exists()
    assert not (system_build / ".test-qt-system-paths").exists()
    assert (system_prefix / "lib/qt6/qml/org/kde/latte/core/qmldir").is_file()
    assert desktop.read_text().startswith("[Desktop Entry]")
    owned_environment = dict(
        install_environment, LATTE_TEST_PATH_MANAGER="dpkg-query", LATTE_TEST_OWNED_PATH=str(desktop)
    )
    empty_manifest = test_root / "empty-manifest.txt"
    empty_manifest.touch()
    for command in (system_uninstall, [*system_uninstall, "--manifest", str(empty_manifest)]):
        blocked = subprocess.run(command, env=owned_environment, capture_output=True, text=True)
        assert blocked.returncode == 1 and str(desktop) in blocked.stderr, blocked
        assert system_binary.exists() and system_manifest.exists() and desktop.exists()
    nested = system_prefix / "share/plasma/plasmoids/org.kde.latte.plasmoid/extra.qml"
    nested.write_text("Package QML")
    owned_environment["LATTE_TEST_OWNED_PATH"] = str(nested)
    blocked = subprocess.run(
        [*system_uninstall, "--manifest", str(empty_manifest)],
        env=owned_environment, capture_output=True, text=True,
    )
    assert blocked.returncode == 1 and str(nested) in blocked.stderr, blocked
    assert nested.exists() and desktop.exists() and system_binary.exists()
    assert not qdbus_log.exists()

    # A clean upgrade would delete an obsolete manifest entry. An overlay
    # carries it forward without writing that path.
    with system_manifest.open("a") as handle:
        handle.write(f"{nested}\n")
    blocked = subprocess.run(system_install, env=owned_environment, capture_output=True, text=True)
    assert blocked.returncode == 1 and str(nested) in blocked.stderr, blocked
    subprocess.run(
        [*system_install, "--no-clean"], env=owned_environment, check=True, stdout=subprocess.DEVNULL
    )
    assert nested.read_text() == "Package QML"
    subprocess.run([*system_uninstall, "--dry-run"], env=install_environment, check=True, stdout=subprocess.DEVNULL)
    assert not qdbus_log.exists()
    subprocess.run(system_uninstall, env=install_environment, check=True, stdout=subprocess.DEVNULL)
    assert not any(path.exists() for path in (system_binary, system_manifest, desktop, nested))
    assert not (system_prefix / "share/plasma/plasmoids/org.kde.latte.plasmoid").exists()
    assert not (system_prefix / "share/plasma/plasmoids/org.kde.latte.containment").exists()
    qdbus_calls = qdbus_log.read_text().splitlines()
    assert any(
        f"unix:path={runtime_dir / 'bus'}" in call and "org.kde.kwin.Effects.unloadEffect latteliquidglass" in call
        for call in qdbus_calls
    ), qdbus_calls

    # Manifestless fallback also removes the bundled KWin effect plugin binary.
    subprocess.run(system_install, env=install_environment, check=True, stdout=subprocess.DEVNULL)
    fallback_effects = [
        system_prefix / "lib64/qt6/plugins/kwin/effects/plugins/latteliquidglass.so",
        system_prefix / "lib/x86_64-linux-gnu/qt6/plugins/kwin/effects/plugins/latteliquidglass.so",
    ]
    for path in fallback_effects:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("kwin effect")
    system_manifest.unlink()
    subprocess.run(system_uninstall, env=install_environment, check=True, stdout=subprocess.DEVNULL)
    assert not any(path.exists() for path in fallback_effects)
    assert not system_binary.exists()
    for script in ("install.sh", "uninstall.sh"):
        shutil.copy(repo / script, install_source)
    copy_install_helpers(install_source)

    indicators = prefix / "share/latte/indicators"
    downloaded = indicators / "org.example.downloaded/metadata.json"
    stale_shipped_file = indicators / "default/package/stale.qml"
    stray_build_files = [indicators / "CMakeLists.txt", indicators / "Messages.sh"]

    # Older install.sh versions copied the build files into the data directory;
    # cleanup removes them, and --no-clean must at least not create them.
    def seed_indicators(with_stray_build_files=True):
        seeded = [downloaded, stale_shipped_file]
        if with_stray_build_files:
            seeded += stray_build_files
        for path in seeded:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("fixture")

    def assert_installed_indicators():
        assert downloaded.exists()
        assert (indicators / "default/metadata.json").exists()
        assert (indicators / "org.kde.latte.plasmatabstyle/metadata.json").exists()
        assert stale_shipped_file.exists()
        assert stray_build_files[0].exists()

    for clean_option in ["--clean", "--no-clean"]:
        seed_indicators(with_stray_build_files=(clean_option == "--clean"))
        subprocess.run(
            ["bash", str(install_source / "install.sh"), "--user", clean_option,
             "--build-dir", str(test_root / "install-build"), "--jobs", "1"],
            env=install_environment,
            check=True,
            stdout=subprocess.DEVNULL,
        )
        assert_installed_indicators()

    # Clean upgrades remove files owned by the old manifest, preserving
    # unknown neighboring files. Publishing failure rolls back changed files.
    installed_manifest = prefix / "share/latte-dock-ng/install-manifest.txt"
    assert str(installed_manifest) in installed_manifest.read_text().splitlines()
    obsolete = prefix / "share/latte-dock-ng/obsolete"
    obsolete.write_text("obsolete")
    with installed_manifest.open("a") as handle:
        handle.write(f"{obsolete}\n")
    previous_binary = prefix / "bin/latte-dock-ng"
    previous_binary.write_text("previous binary")
    bad_copy = install_tools / "cp"
    write_executable(
        bad_copy,
        '#!/usr/bin/env bash\n'
        'if [[ "${LATTE_TEST_PUBLISH_FAIL:-}" == 1 && "${@: -1}" == share/applications/org.kde.latte-dock.desktop '
        '&& "$*" == *--no-preserve=ownership* ]]; then exit 76; fi\n'
        'if [[ "${LATTE_TEST_DEBUG_PUBLISH_FAIL:-}" == 1 && "${@: -1}" == .local/bin/latte-dock-ng-dev '
        '&& "${@: -2:1}" == */debug-registration/* ]]; then\n'
        '    printf "partial launcher" > "${@: -1}"; exit 77\n'
        'fi\n'
        f'exec "{shutil.which("cp")}" "$@"\n'
    )
    release_install = [
        "bash", str(install_source / "install.sh"), "--user", "--clean",
        "--build-dir", str(test_root / "install-build"), "--jobs", "1",
    ]
    purge_config = home / ".config/lattedockrc"
    purge_config.parent.mkdir(parents=True, exist_ok=True)
    purge_config.write_text("preserve this configuration")
    failed = subprocess.run(
        [*release_install, "--purge-user-data"], env=dict(install_environment, LATTE_TEST_PUBLISH_FAIL="1"),
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    assert failed.returncode == 76
    assert previous_binary.read_text() == "previous binary"
    assert obsolete.exists()
    assert purge_config.read_text() == "preserve this configuration"
    subprocess.run([*release_install, "--purge-user-data"], env=install_environment, check=True, stdout=subprocess.DEVNULL)
    assert not purge_config.exists()
    assert not obsolete.exists()

    install_build = test_root / "install-build"
    assert "--clean-first" not in (install_build / ".test-build-args").read_text().splitlines()
    subprocess.run(
        [*release_install, "--clean-build", "RelWithDebInfo"],
        env=dict(install_environment, LATTE_RELEASE_VERSION="9.8.7"),
        check=True, stdout=subprocess.DEVNULL,
    )
    assert "--clean-first" in (install_build / ".test-build-args").read_text().splitlines()
    assert (install_build / ".test-version").read_text() == "-DVERSION=9.8.7"
    assert (install_build / ".test-build-type").read_text() == "RelWithDebInfo"
    subprocess.run(release_install, env=install_environment, check=True, stdout=subprocess.DEVNULL)
    assert (install_build / ".test-version").read_text() == "-UVERSION"
    assert (install_build / ".test-build-type").read_text() == "Release"

    seed_indicators()
    subprocess.run(
        ["bash", str(install_source / "uninstall.sh"), "--user", "--no-purge-user-data"],
        env=install_environment,
        check=True,
        stdout=subprocess.DEVNULL,
    )
    assert downloaded.exists()
    assert not (indicators / "default/metadata.json").exists()
    assert not (indicators / "org.kde.latte.plasmatabstyle").exists()
    assert stale_shipped_file.exists()
    assert all(path.exists() for path in stray_build_files)
    assert not (prefix / "share/plasma/plasmoids/org.kde.latte.plasmoid").exists()
    assert not (prefix / "share/plasma/plasmoids/org.kde.latte.containment").exists()

    # An explicit purge still removes all user data, downloads included.
    subprocess.run(
        ["bash", str(install_source / "uninstall.sh"), "--user", "--purge-user-data"],
        env=install_environment,
        check=True,
        stdout=subprocess.DEVNULL,
    )
    assert not (prefix / "share/latte").exists()

    debug_prefix = prefix / "opt/latte-dock-ng-dev"
    debug_wrapper = prefix / "bin/latte-dock-ng-dev"
    debug_desktop = prefix / "share/applications/org.kde.latte-dock.dev.desktop"
    debug_preview = prefix / "share/applications/org.kde.latte-dock.preview.dev.desktop"
    debug_environment = home / ".config/latte-dock-ng/dev-env.sh"
    autostart = home / ".config/autostart/org.kde.latte-dock.desktop"
    autostart.parent.mkdir()
    autostart.write_text("Exec=/usr/bin/latte-dock-ng")
    debug_command = [
        "bash", str(install_source / "install.sh"), "--user", "Debug",
        "--build-dir", str(test_root / "debug-build"), "--jobs", "1",
    ]
    failed = subprocess.run(
        debug_command,
        env=dict(install_environment, LATTE_TEST_DEBUG_PUBLISH_FAIL="1"),
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    assert failed.returncode == 77, failed
    assert not any(path.exists() for path in (debug_prefix, debug_wrapper, debug_desktop, debug_preview, debug_environment))
    subprocess.run(debug_command, env=install_environment, check=True, stdout=subprocess.DEVNULL)
    kwin_info = subprocess.run(
        debug_command, env=dict(install_environment, LATTE_TEST_WITH_KWIN_PLUGIN="1"),
        check=True, capture_output=True, text=True,
    ).stdout
    assert "sudo install -Dm755" in kwin_info and "latteliquidglass.so" in kwin_info, kwin_info
    assert "kwin/effects/plugins" in kwin_info and "outside KWin system plugin search paths" in kwin_info, kwin_info
    assert "Restart the Plasma session after installing or updating that binary" in kwin_info, kwin_info

    kwin_sys_dir = test_root / "kwin-system-plugins"
    kwin_env = dict(install_environment, LATTE_KWIN_SYSTEM_PLUGINS_DIR=str(kwin_sys_dir), LATTE_TEST_WITH_KWIN_PLUGIN="1")
    opt_install = [*debug_command, "--install-kwin-glass"]
    subprocess.run(opt_install, env=kwin_env, check=True, stdout=subprocess.DEVNULL)
    sys_glass = kwin_sys_dir / "latteliquidglass.so"
    assert sys_glass.is_file() and sys_glass.read_text() == "kwin effect\n"
    assert sys_glass.stat().st_mode & 0o111
    assert not list(kwin_sys_dir.glob(".latteliquidglass.so.tmp.*"))

    sys_glass.write_text("old kwin effect\n")
    default_info = subprocess.run(debug_command, env=kwin_env, check=True, capture_output=True, text=True).stdout
    assert sys_glass.read_text() == "old kwin effect\n"
    assert "outside KWin system plugin search paths" in default_info and "--install-kwin-glass" in default_info

    blocked_glass = subprocess.run(
        opt_install, env=dict(kwin_env, LATTE_TEST_OWNED_PATH=str(sys_glass), LATTE_TEST_PATH_MANAGER="dpkg-query"),
        capture_output=True, text=True,
    )
    assert blocked_glass.returncode != 0 and sys_glass.read_text() == "old kwin effect\n", blocked_glass

    help_i = subprocess.run(["bash", str(install_source / "install.sh"), "--help"], check=True, capture_output=True, text=True).stdout
    assert "--install-kwin-glass" in help_i
    help_u = subprocess.run(["bash", str(install_source / "uninstall.sh"), "--help"], check=True, capture_output=True, text=True).stdout
    assert "--remove-kwin-glass" in help_u

    user_uninstall_cmd = ["bash", str(install_source / "uninstall.sh"), "--user"]
    before_log = qdbus_log.read_text() if qdbus_log.exists() else ""
    subprocess.run(user_uninstall_cmd, env=kwin_env, check=True, stdout=subprocess.DEVNULL)
    assert "unloadEffect latteliquidglass" in qdbus_log.read_text()[len(before_log):]
    assert sys_glass.is_file()

    blocked_rm_glass = subprocess.run(
        [*user_uninstall_cmd, "--remove-kwin-glass"],
        env=dict(kwin_env, LATTE_TEST_OWNED_PATH=str(sys_glass), LATTE_TEST_PATH_MANAGER="dpkg-query"),
        capture_output=True, text=True,
    )
    assert blocked_rm_glass.returncode != 0 and sys_glass.is_file(), blocked_rm_glass

    dry_rm = subprocess.run([*user_uninstall_cmd, "--remove-kwin-glass", "--dry-run"], env=kwin_env, check=True, capture_output=True, text=True)
    assert sys_glass.is_file() and str(sys_glass) in dry_rm.stdout

    subprocess.run([*user_uninstall_cmd, "--remove-kwin-glass"], env=kwin_env, check=True, stdout=subprocess.DEVNULL)
    assert not sys_glass.exists()

    # Restore the Debug user tree for the checks below.
    subprocess.run(debug_command, env=kwin_env, check=True, stdout=subprocess.DEVNULL)

    assert debug_wrapper.is_file()
    assert "NoDisplay=true" in debug_desktop.read_text()
    assert f"Exec={debug_prefix}/bin/latte-dock-ng" in debug_desktop.read_text()
    assert not (prefix / "bin/latte-dock-ng").exists()
    assert not (prefix / "share/plasma/plasmoids/org.kde.latte.plasmoid").exists()
    assert not (indicators / "default").exists()
    manifest = (debug_prefix / "share/latte-dock-ng/install-manifest.txt").read_text()
    assert f"{debug_prefix}/share/plasma/plasmoids/org.kde.latte.plasmoid/metadata.json" in manifest
    launched = subprocess.run(
        [str(debug_wrapper)], env=dict(install_environment, XDG_DATA_DIRS="/system/share"),
        check=True, capture_output=True, text=True,
    )
    assert launched.stdout.strip() == f"{debug_prefix}/share:/system/share", launched.stdout

    # An upgrade removes registration entries that disappeared from the new
    # payload without disturbing the remaining Debug installation.
    subprocess.run(
        debug_command, env=dict(install_environment, LATTE_TEST_SKIP_PREVIEW="1"),
        check=True, stdout=subprocess.DEVNULL,
    )
    assert not debug_preview.exists()
    assert debug_wrapper.is_file() and debug_desktop.is_file() and debug_environment.is_file()
    assert (debug_prefix / "bin/latte-dock-ng").is_file()

    for variable, expected_status in [("LATTE_TEST_STAGE_FAIL", 75), ("LATTE_TEST_STAGE_INCOMPLETE", 1)]:
        result = subprocess.run(
            debug_command, env=dict(install_environment, **{variable: "1"}),
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        assert result.returncode == expected_status
        assert (debug_prefix / "bin/latte-dock-ng").exists()
        assert debug_wrapper.exists()

    previous_files = (
        debug_prefix / "bin/latte-dock-ng", debug_wrapper, debug_desktop, debug_preview, debug_environment,
    )
    for path in previous_files:
        path.write_text(f"previous {path.name}")
    purge_config.write_text("preserve this configuration")
    failed = subprocess.run(
        [*debug_command, "--purge-user-data"],
        env=dict(install_environment, LATTE_TEST_DEBUG_PUBLISH_FAIL="1"),
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    assert failed.returncode == 77, failed
    for path in previous_files:
        assert path.read_text() == f"previous {path.name}", path
    assert purge_config.read_text() == "preserve this configuration"

    subprocess.run(
        ["bash", str(install_source / "uninstall.sh"), "--user"],
        env=install_environment, check=True, stdout=subprocess.DEVNULL,
    )
    assert not debug_prefix.exists()
    assert not debug_wrapper.exists()
    assert not debug_desktop.exists()
    assert not debug_preview.exists()
    assert not debug_environment.exists()
    assert not debug_environment.parent.exists()
    assert autostart.exists()

    # The generated dev-env.sh must not turn an unset XDG_CONFIG_DIRS into the
    # bare "kdedefaults:/etc/xdg" overlay: a dock started from a bare SSH shell
    # with that value made KSycoca clients rewrite the database against each
    # other. Render the heredoc exactly as install.sh writes it, then source it
    # in env -i shells whose first PATH entry is a fake user manager.
    install_lines = (repo / "install.sh").read_text(encoding="utf-8").splitlines()
    heredoc_start = next(index for index, line in enumerate(install_lines)
                         if line.strip() == 'cat > "$env_file" <<ENVEOF')
    heredoc_end = next(index for index in range(heredoc_start + 1, len(install_lines))
                       if install_lines[index] == "ENVEOF")
    dev_env_template = "\n".join(install_lines[heredoc_start + 1:heredoc_end]) + "\n"

    dev_env_root = test_root / "dev-env"
    dev_env_root.mkdir()
    render = dev_env_root / "render.sh"
    render.write_text("install_prefix=/x\nkde_install_qmldir=/x/qml\ncat <<ENVEOF\n" + dev_env_template + "ENVEOF\n", encoding="utf-8")
    dev_env = dev_env_root / "dev-env.sh"
    dev_env.write_text(
        subprocess.run(["bash", str(render)], check=True, capture_output=True, text=True).stdout,
        encoding="utf-8",
    )
    subprocess.run(["bash", "-n", str(dev_env)], check=True)

    dev_env_home = dev_env_root / "home"
    dev_env_home.mkdir()
    fake_bin = dev_env_root / "bin"
    fake_bin.mkdir()
    session_value = "/usr/share/kde-settings/kde-profile/default/xdg"
    defaults_overlay = f"{dev_env_home}/.config/kdedefaults:/etc/xdg"

    def fake_user_manager(lines, status=0):
        body = "".join(f"{line}\n" for line in lines)
        systemctl = fake_bin / "systemctl"
        write_executable(
            systemctl,
            '#!/usr/bin/env bash\n[[ "$*" == "--user show-environment" ]] || exit 2\n'
            f"cat <<'MANAGER'\n{body}MANAGER\nexit {status}\n",
        )

    def sourced_xdg_config_dirs(variables):
        """XDG_CONFIG_DIRS after sourcing dev-env.sh in an env -i shell; None when unset."""
        result = subprocess.run(
            ["env", "-i", f"PATH={fake_bin}{os.pathsep}{os.environ['PATH']}", f"HOME={dev_env_home}", *variables,
             "bash", "-c", 'source "$1"; printf "%s" "${XDG_CONFIG_DIRS-__unset__}"', "bash", str(dev_env)],
            capture_output=True,
            text=True,
            check=True,
        )
        return None if result.stdout == "__unset__" else result.stdout

    # A set value keeps today's overlay in front of it; the user manager is not read.
    fake_user_manager([f"XDG_CONFIG_DIRS={session_value}"])
    value = sourced_xdg_config_dirs(["XDG_CONFIG_DIRS=/custom/config:/etc/alt"])
    assert value == f"{defaults_overlay}:/custom/config:/etc/alt", value

    # Unset: the user manager's value is used exactly as reported.
    fake_user_manager(["PATH=/usr/bin", f"XDG_CONFIG_DIRS={session_value}", "LANG=zh_CN.UTF-8"])
    value = sourced_xdg_config_dirs([])
    assert value == session_value, value
    # An empty value counts as unset (XDG Base Directory specification).
    value = sourced_xdg_config_dirs(["XDG_CONFIG_DIRS="])
    assert value == session_value, value

    # Unset and no value from the user manager, whether it omits the line or
    # fails: the variable stays unset instead of becoming the overlay alone.
    fake_user_manager(["PATH=/usr/bin", "LANG=zh_CN.UTF-8"])
    value = sourced_xdg_config_dirs([])
    assert value is None, value
    value = sourced_xdg_config_dirs(["XDG_CONFIG_DIRS="])
    assert value is None, value
    fake_user_manager([], status=1)
    value = sourced_xdg_config_dirs([])
    assert value is None, value

    # cgroup v2 limits cap host-derived job counts. Exercise the helpers with
    # fixture files so the test does not depend on the runner's cgroup setup.
    cgroup_root = test_root / "cgroup"
    cgroup_root.mkdir()
    (cgroup_root / "memory.max").write_text("4294967296\n")
    (cgroup_root / "memory.current").write_text("1073741824\n")
    (cgroup_root / "cpu.max").write_text("250000 100000\n")
    cgroup_start = next(index for index, line in enumerate(install_lines)
                        if line.startswith("cgroup_memory_available_kb()"))
    cgroup_end = next(index for index, line in enumerate(install_lines)
                      if line.startswith("detect_build_jobs()"))
    cgroup_helpers = test_root / "cgroup-helpers.sh"
    cgroup_helpers.write_text("\n".join(install_lines[cgroup_start:cgroup_end]) + "\n")

    def cgroup_values():
        return subprocess.check_output([
            "bash", "-c",
            'source "$1"; cgroup_memory_available_kb "$2"; cgroup_cpu_limit "$2"',
            "bash", str(cgroup_helpers), str(cgroup_root),
        ], text=True).splitlines()

    assert cgroup_values() == ["3145728", "2"]
    (cgroup_root / "memory.current").write_text("4294967296\n")
    (cgroup_root / "cpu.max").write_text("50000 100000\n")
    assert cgroup_values() == ["0", "1"]
    (cgroup_root / "memory.max").write_text("max\n")
    (cgroup_root / "cpu.max").write_text("max 100000\n")
    assert cgroup_values() == []

    parent = cgroup_root / "user.slice"
    scope = parent / "build:scope"
    scope.mkdir(parents=True)
    (parent / "memory.max").write_text("1073741824\n")
    (parent / "memory.current").write_text("536870912\n")
    (parent / "cpu.max").write_text("100000 100000\n")
    (scope / "memory.max").write_text("max\n")
    (scope / "cpu.max").write_text("400000 100000\n")
    membership = test_root / "cgroup-membership"
    membership.write_text("0::/user.slice/build:scope\n")

    def build_limits():
        return subprocess.check_output([
            "bash", "-c", 'source "$1"; cgroup_build_limits "$2" "$3"',
            "bash", str(cgroup_helpers), str(cgroup_root), str(membership),
        ], text=True).split()

    assert build_limits() == ["524288", "1"]
    (scope / "memory.max").write_text("268435456\n")
    (cgroup_root / "cpu.max").write_text("50000 100000\n")
    assert build_limits() == ["262144", "1"]
    membership.write_text("0::/\n")
    assert build_limits() == ["-", "1"]

    # Use a real CMake build to verify what the installed binary reports
    # after changing the build type and clearing the version override.
    real_source = test_root / "real-cmake-src"
    real_source.mkdir()
    for script in ("install.sh", "uninstall.sh"):
        shutil.copy(repo / script, real_source)
    copy_install_helpers(real_source)
    (real_source / "main.cpp").write_text(
        '#include <cstdio>\nint main() { std::puts(BUILD_TYPE " " BUILD_VERSION); }\n'
    )
    (real_source / "asset").write_text("fixture\n")
    (real_source / "CMakeLists.txt").write_text("""
cmake_minimum_required(VERSION 3.20)
project(InstallFixture LANGUAGES CXX)
if(BUILD_TESTING OR ENABLE_MAKE_UNIQUE OR KDE_L10N_AUTO_TRANSLATIONS OR NOT LATTE_INSTALL_USER_KICKERACTION_EXECUTABLE)
    message(FATAL_ERROR "Unexpected user installation configuration")
endif()
if(NOT DEFINED VERSION)
    set(VERSION 1.2.3)
endif()
add_executable(latte-dock-ng main.cpp)
target_compile_definitions(latte-dock-ng PRIVATE BUILD_TYPE="${CMAKE_BUILD_TYPE}" BUILD_VERSION="${VERSION}")
install(TARGETS latte-dock-ng RUNTIME DESTINATION bin)
install(FILES asset DESTINATION share/applications RENAME org.kde.latte-dock.desktop)
install(FILES asset DESTINATION share/plasma/plasmoids/org.kde.latte.plasmoid RENAME metadata.json)
install(FILES asset DESTINATION share/plasma/plasmoids/org.kde.latte.containment RENAME metadata.json)
install(FILES asset DESTINATION share/plasma/shells/org.kde.latte.shell RENAME metadata.json)
install(FILES asset DESTINATION share/kwin/scripts/lattewindowcolors RENAME metadata.json)
install(FILES asset DESTINATION share/kwin/scripts/latteborderless RENAME metadata.json)
install(FILES asset DESTINATION share/latte/indicators/default RENAME metadata.json)
install(FILES asset DESTINATION "${KDE_INSTALL_QMLDIR}/org/kde/latte/core" RENAME qmldir)
if(DEFINED KDE_INSTALL_QTPLUGINDIR)
    install(FILES asset DESTINATION "${KDE_INSTALL_QTPLUGINDIR}" RENAME fixture-plugin)
else()
    install(FILES asset DESTINATION lib/plugins RENAME fixture-plugin)
endif()
""")
    real_home = test_root / "real-cmake-home"
    real_home.mkdir()
    # Keep the cache refresh stubs while selecting the real CMake executable.
    real_tools = test_root / "real-tools"
    real_tools.mkdir()
    (real_tools / "cmake").symlink_to(shutil.which("cmake"))
    real_environment = dict(
        install_environment, HOME=str(real_home), PATH=f"{real_tools}:{install_environment['PATH']}"
    )
    real_install = [
        "bash", str(real_source / "install.sh"), "--user", "--jobs", "1",
        "--build-dir", str(test_root / "real-cmake-build"),
    ]
    installed = real_home / ".local/bin/latte-dock-ng"
    subprocess.run([*real_install, "Debug"], env=real_environment, check=True, stdout=subprocess.DEVNULL)
    cache = test_root / "real-cmake-build/CMakeCache.txt"
    assert any(line.startswith("KDE_INSTALL_QTPLUGINDIR:") for line in cache.read_text().splitlines())
    subprocess.run(
        [*real_install, "Release"], env=dict(real_environment, LATTE_RELEASE_VERSION="9.8.7"),
        check=True, stdout=subprocess.DEVNULL,
    )
    assert subprocess.check_output([installed], text=True).strip() == "Release 9.8.7"
    assert (real_home / ".local/lib/plugins/fixture-plugin").is_file()
    assert not any(line.startswith("KDE_INSTALL_QTPLUGINDIR:") for line in cache.read_text().splitlines())
    subprocess.run([*real_install, "RelWithDebInfo"], env=real_environment, check=True, stdout=subprocess.DEVNULL)
    assert subprocess.check_output([installed], text=True).strip() == "RelWithDebInfo 1.2.3"
    real_uninstall = ["bash", str(real_source / "uninstall.sh")]
    subprocess.run([*real_uninstall, "--user"], env=real_environment, check=True, stdout=subprocess.DEVNULL)
    assert not (real_home / ".local/opt/latte-dock-ng-dev").exists()
    assert installed.is_file()
    subprocess.run([*real_uninstall, "--legacy-user"], env=real_environment, check=True, stdout=subprocess.DEVNULL)
    assert not installed.exists()

    # validate_user_mode_home blocks root --user installs/uninstalls aimed at
    # another user's home while allowing non-root users and root's own home.
    common_helper = repo / "scripts/install-common.sh"
    for euid, sudo_user, owner_uid, expected_rc in (
        (1000, "", 1000, 0),
        (1000, "alice", 1000, 0),
        (0, "alice", 1000, 1),
        (0, "alice", 0, 1),
        (0, "", 1000, 1),
        (0, "root", 0, 0),
        (0, "", 0, 0),
    ):
        checked = subprocess.run(
            [
                "bash", "-c",
                'source "$1"; validate_user_mode_home "$2" "$3" "$4"',
                "bash", str(common_helper), str(euid), sudo_user, str(owner_uid),
            ],
            capture_output=True, text=True,
        )
        assert checked.returncode == expected_rc, (euid, sudo_user, owner_uid, checked)
        if expected_rc != 0:
            assert "Run without sudo as the target user" in checked.stderr, checked

    # A user HOME that has not been created yet (str_home below, or a fresh
    # account) must still resolve even when running as root in a container.
    fresh_home = test_root / "not-yet-created-home"
    resolved = subprocess.run(
        [
            "bash", "-c",
            'source "$1"; install_mode=user; HOME="$2"; SUDO_USER=""; resolve_install_mode && printf "%s" "$install_prefix"',
            "bash", str(common_helper), str(fresh_home),
        ],
        capture_output=True, text=True,
    )
    assert resolved.returncode == 0, resolved
    assert resolved.stdout == f"{fresh_home}/.local", resolved.stdout

    unset_home_env = {k: v for k, v in install_environment.items() if k != "HOME"}
    unset_home = subprocess.run(
        ["bash", str(install_source / "uninstall.sh"), "--user", "--dry-run"],
        env=unset_home_env, capture_output=True, text=True,
    )
    assert unset_home.returncode != 0 and "HOME must be set" in unset_home.stderr, unset_home

    # Early tool preflight fails before cmake or build dir creation when a
    # required tool (here mktemp) is absent from PATH.
    preflight_bin = test_root / "preflight-bin"
    preflight_bin.mkdir()
    for tool in ("bash", "dirname", "realpath", "stat", "cmake", "flock", "sort", "comm", "awk", "find", "cp", "mv", "rmdir"):
        if tool == "cmake":
            write_executable(preflight_bin / tool, f'#!/usr/bin/env bash\ntouch "{test_root}/preflight-cmake-called"\n')
        else:
            (preflight_bin / tool).symlink_to(shutil.which(tool))
    preflight_build = test_root / "preflight-build"
    preflight = subprocess.run(
        [bash_path, str(install_source / "install.sh"), "--user", "--build-dir", str(preflight_build)],
        env=dict(os.environ, PATH=str(preflight_bin), HOME=str(home), SUDO_USER=""),
        capture_output=True, text=True,
    )
    assert preflight.returncode == 1 and "missing required tools" in preflight.stderr and "mktemp" in preflight.stderr, preflight
    assert not (test_root / "preflight-cmake-called").exists() and not preflight_build.exists()

    # Root/sudo safety and canonical HOME handling for publish and complete
    # manifest uninstall (symlinked HOME and trailing slashes).
    canon_src = test_root / "canon-src"
    (canon_src / "scripts").mkdir(parents=True)
    for script in ("install.sh", "uninstall.sh"):
        shutil.copy(repo / script, canon_src)
    for helper in ("install-common.sh", "publish-shared-install.sh"):
        shutil.copy(repo / f"scripts/{helper}", canon_src / "scripts")
    shutil.copy(install_source / "scripts/check-system-package.sh", canon_src / "scripts")

    real_home = test_root / "canon-real-home"
    real_home.mkdir()
    link_home = test_root / "canon-link-home"
    link_home.symlink_to(real_home)
    canon_install = [
        "bash", str(canon_src / "install.sh"), "--user",
        "--build-dir", str(test_root / "canon-build"), "--jobs", "1",
    ]
    for home_value in (str(link_home), f"{real_home}/"):
        canon_env = dict(install_environment, HOME=home_value)
        installed = subprocess.run(canon_install, env=canon_env, capture_output=True, text=True)
        assert installed.returncode == 0, installed
        assert "escapes the prefix" not in installed.stderr and "outside install prefix" not in installed.stderr, installed
        canon_binary = real_home / ".local/bin/latte-dock-ng"
        canon_manifest = real_home / ".local/share/latte-dock-ng/install-manifest.txt"
        assert canon_binary.is_file() and canon_manifest.is_file()
        assert canon_manifest.read_text().splitlines()[0] == "# latte-dock-ng install-manifest v1"

        removed = subprocess.run(
            ["bash", str(canon_src / "uninstall.sh"), "--user"],
            env=dict(install_environment, HOME=f"{link_home}/"), capture_output=True, text=True,
        )
        assert removed.returncode == 0, removed
        assert "outside install prefix" not in removed.stderr and "outside install prefix" not in removed.stdout, removed
        assert not canon_binary.exists() and not canon_manifest.exists(), (removed, canon_binary, canon_manifest)

    # Relative TMPDIR must not break publish after cd into the prefix, and clean
    # installs must still remove obsolete manifest entries.
    tmp_home = test_root / "relative-tmp-home"
    tmp_home.mkdir()
    tmp_install = [
        "bash", str(install_source / "install.sh"), "--user", "--clean",
        "--build-dir", str(test_root / "relative-tmp-build"), "--jobs", "1",
    ]
    subprocess.run(tmp_install, env=dict(install_environment, HOME=str(tmp_home)), check=True, stdout=subprocess.DEVNULL)
    tmp_manifest = tmp_home / ".local/share/latte-dock-ng/install-manifest.txt"
    tmp_obsolete = tmp_home / ".local/share/relative-tmp-obsolete"
    tmp_obsolete.write_text("old")
    with tmp_manifest.open("a") as handle:
        handle.write(f"{tmp_obsolete}\n")
    rel_tmp = subprocess.run(
        tmp_install, env=dict(install_environment, HOME=str(tmp_home), TMPDIR="."),
        capture_output=True, text=True,
    )
    assert rel_tmp.returncode == 0 and "escapes the prefix" not in rel_tmp.stderr, rel_tmp
    assert (tmp_home / ".local/bin/latte-dock-ng").is_file() and not tmp_obsolete.exists()

    # Manifest header rule: legacy manifests without the v1 header still remove
    # via legacy cleanup, and directory entries never abort on rm -f or recurse.
    header_home = test_root / "manifest-home"
    legacy_bin = header_home / ".local/bin/latte-dock-ng"
    legacy_bin.parent.mkdir(parents=True)
    legacy_bin.write_text("legacy binary")
    legacy_manifest = header_home / ".local/share/latte-dock-ng/install-manifest.txt"
    legacy_manifest.parent.mkdir(parents=True)
    legacy_manifest.write_text(f"{legacy_bin}\n{legacy_manifest}\n")
    legacy_run = subprocess.run(
        ["bash", str(install_source / "uninstall.sh"), "--user"],
        env=dict(install_environment, HOME=str(header_home)), capture_output=True, text=True,
    )
    assert legacy_run.returncode == 0 and not legacy_bin.exists() and not legacy_manifest.exists(), legacy_run

    custom_dir = header_home / ".local/share/custom-dir"
    (custom_dir / "sub").mkdir(parents=True)
    (custom_dir / "sub/keep.txt").write_text("keep")
    listed_file = header_home / ".local/share/listed-file"
    listed_file.write_text("remove")
    outside_dir = test_root / "outside-dir"
    outside_dir.mkdir()
    (outside_dir / "keep.txt").write_text("keep")
    external_manifest = test_root / "external-dir-manifest.txt"
    external_manifest.write_text(f"{custom_dir}\n{listed_file}\n{outside_dir}\n")
    dir_manifest_run = subprocess.run(
        ["bash", str(install_source / "uninstall.sh"), "--user", "--manifest", str(external_manifest)],
        env=dict(install_environment, HOME=str(header_home)), capture_output=True, text=True,
    )
    assert dir_manifest_run.returncode == 0, dir_manifest_run
    assert not listed_file.exists()
    assert (custom_dir / "sub/keep.txt").is_file()
    assert (outside_dir / "keep.txt").is_file()

    # Debug-first uninstall cleans shared user compat artifacts, preserves the
    # regular Release install, and prints the --legacy-user follow-up command.
    ux_home = test_root / "ux-home"
    ux_home.mkdir()
    ux_release = [
        "bash", str(install_source / "install.sh"), "--user",
        "--build-dir", str(test_root / "ux-release-build"), "--jobs", "1",
    ]
    ux_debug = [
        "bash", str(install_source / "install.sh"), "--user", "Debug",
        "--build-dir", str(test_root / "ux-debug-build"), "--jobs", "1",
    ]
    subprocess.run(ux_release, env=dict(install_environment, HOME=str(ux_home)), check=True, stdout=subprocess.DEVNULL)
    subprocess.run(ux_debug, env=dict(install_environment, HOME=str(ux_home)), check=True, stdout=subprocess.DEVNULL)
    ux_prefix = ux_home / ".local"
    compat_tree = ux_prefix / "share/latte-dock-ng/qml-kns-compat"
    compat_tree.mkdir(parents=True)
    (compat_tree / "qmldir").write_text("fixture")
    (ux_prefix / "share/latte-dock-ng/kns-compat.stamp").write_text("fixture")
    stale_launcher = ux_prefix / "bin/latte-dock-ng.stale.1234"
    stale_launcher.write_text("stale")
    ux_uninstall = subprocess.run(
        ["bash", str(install_source / "uninstall.sh"), "--user"],
        env=dict(install_environment, HOME=str(ux_home)), capture_output=True, text=True,
    )
    assert ux_uninstall.returncode == 0, ux_uninstall
    assert not (ux_prefix / "opt/latte-dock-ng-dev").exists()
    assert not (ux_prefix / "bin/latte-dock-ng-dev").exists()
    assert not compat_tree.exists()
    assert not (ux_prefix / "share/latte-dock-ng/kns-compat.stamp").exists()
    assert not stale_launcher.exists()
    assert (ux_prefix / "bin/latte-dock-ng").is_file()
    assert (ux_prefix / "share/latte-dock-ng/install-manifest.txt").is_file()
    assert "bash uninstall.sh --user --legacy-user" in ux_uninstall.stdout, ux_uninstall.stdout
    assert not (ux_home / ".config/latte-dock-ng/dev-env.sh").exists()

    # An empty stray Debug directory alone does not hijack Release uninstall.
    str_home = test_root / "stray-debug-home"
    subprocess.run(
        ux_release, env=dict(install_environment, HOME=str(str_home)),
        check=True, stdout=subprocess.DEVNULL,
    )
    (str_home / ".local/opt/latte-dock-ng-dev").mkdir(parents=True)
    str_run = subprocess.run(
        ["bash", str(install_source / "uninstall.sh"), "--user"],
        env=dict(install_environment, HOME=str(str_home)), capture_output=True, text=True,
    )
    assert str_run.returncode == 0 and not (str_home / ".local/bin/latte-dock-ng").exists(), str_run

    # Multiarch aarch64 glass lookup and manifestless QML/plugin cleanup.
    multi_tools = test_root / "multi-tools"
    multi_tools.mkdir()
    write_executable(
        multi_tools / "qtpaths6",
        '#!/usr/bin/env bash\n'
        'case "${2:-}" in\n'
        '  QT_INSTALL_PLUGINS) echo /usr/lib/aarch64-linux-gnu/qt6/plugins ;;\n'
        '  QT_INSTALL_QML) echo /usr/lib/aarch64-linux-gnu/qt6/qml ;;\n'
        'esac\nexit 0\n',
    )
    multi_env = dict(install_environment, PATH=f"{multi_tools}:{install_environment['PATH']}")
    multi_home = test_root / "multiarch-home"
    multi_build = test_root / "multiarch-build"
    multi_glass_info = subprocess.run(
        ["bash", str(install_source / "install.sh"), "--user", "Debug",
         "--build-dir", str(multi_build), "--jobs", "1"],
        env=dict(multi_env, HOME=str(multi_home), LATTE_TEST_WITH_KWIN_PLUGIN="1"),
        check=True, capture_output=True, text=True,
    ).stdout
    assert "outside KWin system plugin search paths" in multi_glass_info, multi_glass_info
    assert "sudo install -Dm755" in multi_glass_info, multi_glass_info
    assert "lib/aarch64-linux-gnu/qt6/plugins" in multi_glass_info, multi_glass_info

    # --install-kwin-glass must refuse package-owned target even when absent on disk.
    absent_glass_dir = test_root / "absent-glass-sys"
    absent_glass = absent_glass_dir / "latteliquidglass.so"
    absent_blocked = subprocess.run(
        ["bash", str(install_source / "install.sh"), "--user", "Debug",
         "--build-dir", str(multi_build), "--jobs", "1", "--install-kwin-glass"],
        env=dict(
            multi_env, HOME=str(multi_home), LATTE_TEST_WITH_KWIN_PLUGIN="1",
            LATTE_KWIN_SYSTEM_PLUGINS_DIR=str(absent_glass_dir),
            LATTE_TEST_OWNED_PATH=str(absent_glass), LATTE_TEST_PATH_MANAGER="dpkg-query",
        ),
        capture_output=True, text=True,
    )
    assert absent_blocked.returncode != 0 and "managed by a system package" in absent_blocked.stderr, absent_blocked
    assert not absent_glass.exists()

    # Uninstall --remove-kwin-glass fails closed when rpm or dpkg listing fails.
    for tool_name, fail_flag in (("rpm", "-qal"), ("dpkg-query", "-S")):
        glass_sys = test_root / f"glass-fail-{tool_name}"
        glass_sys.mkdir()
        glass_bin = glass_sys / "latteliquidglass.so"
        glass_bin.write_text("glass binary")
        fail_bin = test_root / f"fail-bin-{tool_name}"
        fail_bin.mkdir()
        write_executable(
            fail_bin / tool_name,
            f'#!/usr/bin/env bash\n[[ "$1" == "{fail_flag}" ]] && exit 9\nexit 1\n',
        )
        glass_tmp = test_root / f"glass-tmp-{tool_name}"
        glass_tmp.mkdir()
        glass_fail_run = subprocess.run(
            ["bash", str(install_source / "uninstall.sh"), "--user", "--remove-kwin-glass"],
            env=dict(
                install_environment,
                PATH=f"{fail_bin}:{install_environment['PATH']}",
                TMPDIR=str(glass_tmp),
                LATTE_KWIN_SYSTEM_PLUGINS_DIR=str(glass_sys),
            ),
            capture_output=True, text=True,
        )
        assert glass_fail_run.returncode != 0, glass_fail_run
        assert "could not check package ownership" in glass_fail_run.stderr, glass_fail_run
        assert glass_bin.read_text() == "glass binary"
        assert list(glass_tmp.iterdir()) == [], list(glass_tmp.iterdir())

    # Manifestless user fallback on an aarch64 multiarch layout (with and
    # without qtpaths6 mapping available).
    arm_src = test_root / "arm-src"
    (arm_src / "scripts").mkdir(parents=True)
    shutil.copy(repo / "uninstall.sh", arm_src)
    shutil.copy(repo / "scripts/install-common.sh", arm_src / "scripts")
    shutil.copy(install_source / "scripts/check-system-package.sh", arm_src / "scripts")
    for label, path_env in (("qtpaths", f"{multi_tools}:{install_environment['PATH']}"), ("glob", install_environment["PATH"])):
        arm_home = test_root / f"arm-home-{label}"
        qml_base = arm_home / ".local/lib/aarch64-linux-gnu/qt6/qml/org/kde/latte"
        for module in ("core", "components"):
            (qml_base / module).mkdir(parents=True)
            (qml_base / module / "qmldir").write_text("fixture")
        arm_plugins = arm_home / ".local/lib/aarch64-linux-gnu/qt6/plugins"
        for rel in ("kf6/packagestructure/latte_indicator.so", "plasma/containmentactions/org.kde.latte.contextmenu.so"):
            (arm_plugins / rel).parent.mkdir(parents=True, exist_ok=True)
            (arm_plugins / rel).write_text("fixture")
        other_qml = arm_home / ".local/lib/aarch64-linux-gnu/qt6/qml/org/kde/othermodule"
        other_qml.mkdir(parents=True)
        (other_qml / "qmldir").write_text("keep")
        arm_run = subprocess.run(
            ["bash", str(arm_src / "uninstall.sh"), "--user"],
            env=dict(install_environment, PATH=path_env, HOME=str(arm_home)),
            capture_output=True, text=True,
        )
        assert arm_run.returncode == 0, arm_run
        assert not (qml_base / "core/qmldir").exists() and not (qml_base / "components").exists()
        assert not (arm_plugins / "kf6/packagestructure/latte_indicator.so").exists()
        assert not (arm_plugins / "plasma/containmentactions/org.kde.latte.contextmenu.so").exists()
        assert (other_qml / "qmldir").is_file()

    if os.geteuid() != 0:
        # Non-root --system install and uninstall check sudo usability early.
        bad_sudo_bin = test_root / "bad-sudo-bin"
        bad_sudo_bin.mkdir()
        write_executable(bad_sudo_bin / "sudo", '#!/usr/bin/env bash\necho "sudo called" >&2\nexit 1\n')
        sudo_fail_install = subprocess.run(
            ["bash", str(install_source / "install.sh"), "--system",
             "--build-dir", str(test_root / "sudo-fail-build"), "--jobs", "1"],
            env=dict(install_environment, PATH=f"{bad_sudo_bin}:{install_environment['PATH']}"),
            capture_output=True, text=True,
        )
        assert sudo_fail_install.returncode != 0 and "working sudo privileges" in sudo_fail_install.stderr, sudo_fail_install
        assert not (test_root / "sudo-fail-build").exists()

        # System uninstall executes removals in one batched root invocation after
        # the full package-ownership check, deduplicating repeated paths.
        batch_src = test_root / "batch-src"
        (batch_src / "scripts").mkdir(parents=True)
        for script in ("install.sh", "uninstall.sh"):
            text = (repo / script).read_text()
            text = text.replace('"/usr/local', f'"{test_root}/batch-legacy')
            text = text.replace('"/usr/lib', f'"{test_root}/batch-prefix/lib')
            text = text.replace("cleanup_prefix_assets /usr/local", f'cleanup_prefix_assets "{test_root}/batch-legacy"')
            (batch_src / script).write_text(text)
        batch_prefix = test_root / "batch-prefix"
        batch_prefix.mkdir()
        batch_common = (repo / "scripts/install-common.sh").read_text().replace(
            'install_prefix="/usr"', f'install_prefix="{batch_prefix}"',
        )
        (batch_src / "scripts/install-common.sh").write_text(batch_common)
        shutil.copy(repo / "scripts/publish-shared-install.sh", batch_src / "scripts")
        shutil.copy(install_source / "scripts/check-system-package.sh", batch_src / "scripts")

        batch_sudo_bin = test_root / "batch-sudo-bin"
        batch_sudo_bin.mkdir()
        sudo_log = test_root / "batch-sudo.log"
        write_executable(
            batch_sudo_bin / "sudo",
            f'#!/usr/bin/env bash\nprintf "%s\\n" "$*" >> "{sudo_log}"\nexec "$@"\n',
        )
        batch_env = dict(
            install_environment,
            PATH=f"{batch_sudo_bin}:{install_environment['PATH']}",
        )
        batch_install = [
            "bash", str(batch_src / "install.sh"), "--system",
            "--build-dir", str(test_root / "batch-build"), "--jobs", "1",
        ]
        subprocess.run(batch_install, env=batch_env, check=True, stdout=subprocess.DEVNULL)

        batch_uninstall = [
            "bash", str(batch_src / "uninstall.sh"), "--system", "--no-purge-user-data",
        ]
        for cycle in range(2):
            many_files = []
            for index in range(250):
                path = batch_prefix / f"share/latte-dock-ng/batch-many/file-{index}.txt"
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("many")
                many_files.append(path)
            with (batch_prefix / "share/latte-dock-ng/install-manifest.txt").open("a") as handle:
                for path in many_files:
                    handle.write(f"{path}\n")
                    handle.write(f"{path}\n")  # duplicates in plan must deduplicate

            if cycle == 0:
                owned_one = many_files[7]
                failed_plan = subprocess.run(
                    batch_uninstall,
                    env=dict(batch_env, LATTE_TEST_OWNED_PATH=str(owned_one), LATTE_TEST_PATH_MANAGER="dpkg-query"),
                    capture_output=True, text=True,
                )
                assert failed_plan.returncode == 1 and str(owned_one) in failed_plan.stderr, failed_plan
                assert all(p.exists() for p in many_files)
                assert (batch_prefix / "bin/latte-dock-ng").is_file()

            sudo_log.write_text("")
            removed_batch = subprocess.run(batch_uninstall, env=batch_env, capture_output=True, text=True)
            assert removed_batch.returncode == 0, removed_batch
            sudo_calls = sudo_log.read_text().splitlines()
            assert 0 < len(sudo_calls) <= 6, (len(sudo_calls), sudo_calls[:20])
            assert all(not p.exists() for p in many_files)
            assert not (batch_prefix / "bin/latte-dock-ng").exists()
            assert not (batch_prefix / "share/latte-dock-ng/install-manifest.txt").exists()
            if cycle == 0:
                subprocess.run(batch_install, env=batch_env, check=True, stdout=subprocess.DEVNULL)

        # Uninstall --system with broken sudo fails before root removals.
        subprocess.run(batch_install, env=batch_env, check=True, stdout=subprocess.DEVNULL)
        sudo_fail_uninstall = subprocess.run(
            batch_uninstall,
            env=dict(install_environment, PATH=f"{bad_sudo_bin}:{install_environment['PATH']}"),
            capture_output=True, text=True,
        )
        assert sudo_fail_uninstall.returncode != 0 and "working sudo privileges" in sudo_fail_uninstall.stderr, sudo_fail_uninstall
        assert (batch_prefix / "bin/latte-dock-ng").is_file()
        subprocess.run(batch_uninstall, env=batch_env, check=True, stdout=subprocess.DEVNULL)

    # list_system_package_paths propagates non-zero under pipefail with LC_ALL=C.
    lc_check = subprocess.run(
        [
            "bash", "-o", "pipefail", "-c",
            'export PATH="$1:$PATH"; source "$2"; LC_ALL=zh_CN.UTF-8 list_system_package_paths >/dev/null',
            "bash", str(test_root / "fail-bin-rpm"), str(repo / "scripts/check-system-package.sh"),
        ],
        capture_output=True, text=True,
    )
    assert lc_check.returncode == 9, lc_check

print(
    "PASS: manifestless cleanup, config/shared-module preservation, "
    "persisted manifest, escaping-path rejection, failed publication and purge protection, "
    "downloaded-indicator preservation, Debug registration rollback, reused CMake paths, "
    "build-type/version switches, dev-env XDG_CONFIG_DIRS handling, "
    "and KWin glass effect cleanup/unload/install guidance"
)
