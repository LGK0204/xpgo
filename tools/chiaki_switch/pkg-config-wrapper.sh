#!/bin/sh
set -eu

# Resolve the real pkg-config without ever selecting this wrapper again.
self_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
self_path="$self_dir/$(basename -- "$0")"
host_pkg_config="${XPGO_HOST_PKG_CONFIG:-${PKG_CONFIG:-pkg-config}}"
host_pkg_config="$(command -v "$host_pkg_config" 2>/dev/null || true)"
if [ -z "$host_pkg_config" ] || [ "$host_pkg_config" = "$self_path" ]; then
    echo "pkg-config wrapper would recurse into itself; set XPGO_HOST_PKG_CONFIG to the real host pkg-config" >&2
    exit 127
fi

case "$*" in
    *libcurl*)
        export PKG_CONFIG_DIR=
        export PKG_CONFIG_PATH=
        export PKG_CONFIG_SYSROOT_DIR=
        export PKG_CONFIG_LIBDIR="${LUNARNX_PROJECT_ROOT:?}/tools/pkgconfig"
        exec "$host_pkg_config" "$@"
        ;;
    *)
        export PKG_CONFIG_DIR=
        export PKG_CONFIG_PATH=
        export PKG_CONFIG_SYSROOT_DIR=
        export PKG_CONFIG_LIBDIR="${DEVKITPRO:?}/portlibs/switch/lib/pkgconfig"
        if [ "${1:-}" = "--version" ]; then
            exec "$host_pkg_config" --version
        fi
        exec "$host_pkg_config" --define-prefix --static "$@"
        ;;
esac
