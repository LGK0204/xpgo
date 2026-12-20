#!/usr/bin/env python3
"""Guard the chiaki Switch pkg-config helper against self-recursion."""

from pathlib import Path
import os
import shutil
import stat
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
WRAPPER = ROOT / "tools/chiaki_switch/pkg-config-wrapper.sh"
BUILD_SCRIPT = ROOT / "tools/chiaki_switch/build_in_container.sh"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit(f"FAIL: {message}")


def make_executable(path: Path) -> None:
    path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


def main() -> None:
    script = BUILD_SCRIPT.read_text()
    capture = script.find('export XPGO_HOST_PKG_CONFIG=')
    add_tools = script.find('export PATH="$tools_dir:$PATH"')
    require(capture != -1 and add_tools != -1 and capture < add_tools,
            "build script must resolve host pkg-config before adding the helper directory to PATH")
    require('$tools_dir/xpgo-pkg-config' in script and
            '-DPKG_CONFIG_EXECUTABLE="$tools_dir/xpgo-pkg-config"' in script and
            '"$tools_dir/pkg-config"' not in script,
            "the helper must be installed under a name that cannot shadow real pkg-config")

    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        tools = root / "tools"
        host_dir = root / "host"
        project = root / "project"
        devkitpro = root / "devkitpro"
        for directory in (tools, host_dir, project / "tools/pkgconfig",
                          devkitpro / "portlibs/switch/lib/pkgconfig"):
            directory.mkdir(parents=True, exist_ok=True)

        wrapper = tools / "xpgo-pkg-config"
        shutil.copy2(WRAPPER, wrapper)
        make_executable(wrapper)

        host = host_dir / "pkg-config"
        host.write_text(
            "#!/bin/sh\n"
            "printf 'HOST=%s\\n' \"$0\"\n"
            "printf 'LIBDIR=%s\\n' \"${PKG_CONFIG_LIBDIR:-}\"\n"
            "printf 'ARGS=%s\\n' \"$*\"\n",
            encoding="utf-8",
        )
        make_executable(host)

        env = os.environ.copy()
        env["PATH"] = f"{tools}:{host_dir}:/usr/bin:/bin"
        env["LUNARNX_PROJECT_ROOT"] = str(project)
        env["DEVKITPRO"] = str(devkitpro)
        env["XPGO_HOST_PKG_CONFIG"] = str(host)
        env.pop("PKG_CONFIG", None)

        version = subprocess.run(
            [str(wrapper), "--version"], env=env, capture_output=True,
            text=True, timeout=5, check=False,
        )
        require(version.returncode == 0, "wrapper must call the host --version")
        require(f"HOST={host}" in version.stdout and
                "ARGS=--version" in version.stdout and
                f"LIBDIR={devkitpro}/portlibs/switch/lib/pkgconfig" in version.stdout,
                "wrapper must resolve the host pkg-config and the Switch portlibs libdir")

        curl = subprocess.run(
            [str(wrapper), "libcurl", "--cflags"], env=env,
            capture_output=True, text=True, timeout=5, check=False,
        )
        require(curl.returncode == 0 and
                f"LIBDIR={project}/tools/pkgconfig" in curl.stdout and
                "ARGS=libcurl --cflags" in curl.stdout,
                "wrapper must select the project libcurl pkg-config directory")

        self_env = env.copy()
        self_env["XPGO_HOST_PKG_CONFIG"] = str(wrapper)
        guard = subprocess.run(
            [str(wrapper), "--version"], env=self_env, capture_output=True,
            text=True, timeout=5, check=False,
        )
        require(guard.returncode != 0 and "recurse" in guard.stderr.lower(),
                "wrapper must fail fast instead of recursively calling itself")

    print("pkg-config wrapper recursion tests passed")


if __name__ == "__main__":
    main()
