#!/usr/bin/env bash
# Runs inside the container built from Containerfile. Use build.sh instead.
set -euo pipefail

source /opt/rh/gcc-toolset-16/enable

work=/tmp/work
rm -rf "$work"
mkdir -p "$work/src"

# Build from a copy: CMake puts binaries into <source>/bin, and the sources are
# mounted read-only.
tar -C /src --exclude=./.git --exclude=./bin --exclude=./build --exclude=./dist -cf - . \
  | tar -C "$work/src" -xf -

cmake -S "$work/src" -B "$work/build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DTAIGA_ENABLE_TESTS=OFF \
  -DCMAKE_PREFIX_PATH="$QT_DIR" \
  -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "$work/build"
DESTDIR="$work/AppDir" cmake --install "$work/build" --strip

# Taiga only uses SQLite. linuxdeploy would try to deploy every SQL driver, and
# fail on the client libraries of the others (Firebird, MySQL, etc.). This only
# affects this throwaway container: Qt's CMake files need them while building.
find "$QT_DIR/plugins/sqldrivers" -type f ! -name libqsqlite.so -delete

export QMAKE="$QT_DIR/bin/qmake"
export LD_LIBRARY_PATH="$QT_DIR/lib"
# Only the X11 (xcb) platform plugin is deployed by default.
export EXTRA_PLATFORM_PLUGINS="libqwayland.so"

# The Wayland platform plugin can't even create a window without its shell
# integration plugins (xdg-shell), which this version of linuxdeploy-plugin-qt
# doesn't deploy. Copy them, and let linuxdeploy deploy their dependencies.
# The other graphics integrations (*-server) are for compositors.
wayland_plugins=(
  wayland-shell-integration
  wayland-decoration-client
  wayland-graphics-integration-client/libqt-plugin-wayland-egl.so
)
deps_only=()
for plugin in "${wayland_plugins[@]}"; do
  mkdir -p "$work/AppDir/usr/plugins/$(dirname "$plugin")"
  cp -r "$QT_DIR/plugins/$plugin" "$work/AppDir/usr/plugins/$plugin"
  deps_only+=(--deploy-deps-only "$work/AppDir/usr/plugins/$plugin")
done
export OUTPUT="/out/Taiga-${TAIGA_BUILD_ID:-local}-x86_64.AppImage"

# Qt loads libssl at runtime, so linuxdeploy doesn't see it, but it bundles
# libcrypto (a dependency of Kerberos). Bundle libssl too, so that they always
# match: the system's libssl may be newer than our libcrypto, or missing
# entirely on systems that only ship OpenSSL 4.
cd "$work"
linuxdeploy-x86_64.AppImage \
  --appdir AppDir \
  --desktop-file AppDir/usr/share/applications/moe.taiga.Taiga.desktop \
  --icon-file AppDir/usr/share/icons/hicolor/256x256/apps/moe.taiga.Taiga.png \
  --library /usr/lib64/libssl.so.3 \
  "${deps_only[@]}" \
  --plugin qt \
  --output appimage
