#!/bin/sh
set -eu

host_pkg_config="${PKG_CONFIG:-pkg-config}"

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
