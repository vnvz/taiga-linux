#!/usr/bin/env bash
# Builds dist/Taiga-<commit>-x86_64.AppImage inside a container.
# Requires podman (or docker, via CONTAINER_ENGINE=docker).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
engine="${CONTAINER_ENGINE:-podman}"
image=taiga-appimage-builder

if git -C "$root" submodule status | grep -q '^-'; then
  echo "Submodules are missing. Run: git submodule update --init" >&2
  exit 1
fi

# Identifies the build in the file name, so that friends can tell versions apart.
build_id="$(git -C "$root" rev-parse --short HEAD)"
if [ -n "$(git -C "$root" status --porcelain --untracked-files=no)" ]; then
  build_id="$build_id-dirty"
fi

"$engine" build -t "$image" -f "$here/Containerfile" "$here"

mkdir -p "$root/dist"
"$engine" run --rm \
  -e TAIGA_BUILD_ID="$build_id" \
  -v "$root:/src:ro" \
  -v "$root/dist:/out" \
  "$image" bash /src/packaging/appimage/build-in-container.sh

echo "Done: $root/dist/Taiga-$build_id-x86_64.AppImage"
