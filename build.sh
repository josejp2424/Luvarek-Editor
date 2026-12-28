#!/bin/sh
# Builds luvarek-editor and dist/luvarek-editor_VERSION_ARCH.deb.
# Uses /opt/essora/qt6 when present; override with QT_PREFIX=/path (QT_PREFIX= for system Qt).
set -e
cd "$(dirname "$0")"
V=$(cat VERSION); ARCH=$(dpkg --print-architecture)
QT_PREFIX=${QT_PREFIX-$([ -d /opt/essora/qt6 ] && echo /opt/essora/qt6 || true)}
# Clear cached Qt package locations if the user switches SDKs.
cmake -S . -B build -U 'Qt6*' -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DCMAKE_PREFIX_PATH="$QT_PREFIX" -DLUVAREK_QT_PREFIX="$QT_PREFIX"
cmake --build build -j"$(nproc)"
S=build/pkg; rm -rf "$S"; DESTDIR="$PWD/$S" cmake --install build --strip
# Validate the staged executable, not the build-tree binary: only the former
# has the final install RUNPATH. Do not generate a known-broken package.
if [ -n "$QT_PREFIX" ]; then
    sh scripts/check-qt-runtime.sh "$PWD/$S/usr/bin/luvarek-editor" "$QT_PREFIX"
fi
mkdir -p "$S/DEBIAN" "$S/usr/share/doc/luvarek-editor" dist
cp README.md CHANGELOG.md "$S/usr/share/doc/luvarek-editor/"
if [ -n "$QT_PREFIX" ]; then DEPS="neovim (>= 0.9)"
else DEPS="neovim (>= 0.9), libqt6widgets6 | libqt6widgets6t64, qt6-qpa-plugins"; fi
cat > "$S/DEBIAN/control" <<EOF
Package: luvarek-editor
Version: $V
Section: editors
Priority: optional
Architecture: $ARCH
Depends: $DEPS
Recommends: qt6-wayland
Maintainer: Essora Project <puppylinuxjosejp2424@gmail.com>
Description: Luvarek text editor powered by Neovim
EOF
dpkg-deb --root-owner-group --build "$S" "dist/luvarek-editor_${V}_${ARCH}.deb"
