#!/bin/sh
# Kinext Debian paketi olusturucu
# Kullanim: packaging/linux/make_deb.sh <derleme klasoru> <surum>
# Derleme klasorunde kinext_dashboard, assets/, models/ ve lib/libonnxruntime.so* bulunmali.
set -eu
BUILD="$1"
VERSION="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
PKG="$(mktemp -d)/kinext_${VERSION}_amd64"

mkdir -p "$PKG/DEBIAN" "$PKG/opt/kinext/lib" "$PKG/usr/bin" "$PKG/usr/share/applications" \
         "$PKG/usr/share/icons/hicolor/256x256/apps" "$PKG/usr/share/doc/kinext"

install -m 755 "$BUILD/kinext_dashboard" "$PKG/opt/kinext/kinext_dashboard"
strip --strip-unneeded "$PKG/opt/kinext/kinext_dashboard" || true
cp -r "$ROOT/assets" "$PKG/opt/kinext/assets"
mkdir -p "$PKG/opt/kinext/models"
cp "$ROOT"/models/*.onnx "$PKG/opt/kinext/models/"
cp -P "$BUILD"/lib/libonnxruntime.so* "$PKG/opt/kinext/lib/"
install -m 755 "$HERE/kinext.sh" "$PKG/usr/bin/kinext"
install -m 644 "$HERE/kinext.desktop" "$PKG/usr/share/applications/kinext.desktop"
install -m 644 "$ROOT/assets/kinext_icon.png" "$PKG/usr/share/icons/hicolor/256x256/apps/kinext.png"
install -m 644 "$ROOT/installer/THIRD_PARTY_NOTICES.txt" "$PKG/usr/share/doc/kinext/THIRD_PARTY_NOTICES.txt"
install -m 644 "$ROOT/assets/models3d/CREDITS.txt" "$PKG/usr/share/doc/kinext/CREDITS.txt"

SIZE=$(du -sk "$PKG" | cut -f1)
cat > "$PKG/DEBIAN/control" <<CTRL
Package: kinext
Version: ${VERSION}
Section: games
Priority: optional
Architecture: amd64
Installed-Size: ${SIZE}
Depends: libc6 (>= 2.36), libstdc++6 (>= 12), libgcc-s1, libgl1, libx11-6, libxrandr2, libxinerama1, libxcursor1, libxi6
Recommends: v4l-utils
Maintainer: shast76 <shast76@users.noreply.github.com>
Homepage: https://github.com/shast76/Ataby-Kinext
Description: Kinect Sports-style motion games with an ordinary webcam
 Kinext tracks your body with a webcam and turns it into a Kinect-style
 skeleton. Play Bowling, Table Tennis, Balloon Pop and Dodge in 3D,
 alone or with two players. No Kinect required.
CTRL

dpkg-deb --root-owner-group --build "$PKG" "$ROOT/kinext_${VERSION}_amd64.deb"
echo "OK: $ROOT/kinext_${VERSION}_amd64.deb"
