#!/usr/bin/env bash
set -euo pipefail

PACKAGE="antix-sidebar"
VERSION="1.0.3"
ARCHITECTURE="$(dpkg --print-architecture)"
MAINTAINER="Vortix Studio <vortix.studio@ik.me>"
EXECUTABLE="antix-sidebar"

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$ROOT_DIR/build"
PACKAGE_ROOT="$ROOT_DIR/package-root"
OUTPUT_DIR="$ROOT_DIR/dist"
DEBIAN_DIR="$PACKAGE_ROOT/DEBIAN"
DEB_FILE="$OUTPUT_DIR/${PACKAGE}_${VERSION}_${ARCHITECTURE}.deb"

ICON_SOURCE="$ROOT_DIR/assets/antix-sidebar.svg"
ICON_DIR="$PACKAGE_ROOT/usr/share/icons/hicolor/scalable/apps"
APPLICATIONS_DIR="$PACKAGE_ROOT/usr/share/applications"

# Check that the required tools are installed.
for tool in cmake dpkg dpkg-deb; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "Error: required command not found: $tool" >&2
        exit 1
    fi
done

# Check that the icon file exists.
if [[ ! -f "$ICON_SOURCE" ]]; then
    echo "Error: icon file not found: $ICON_SOURCE" >&2
    echo "Place the SVG icon at assets/antix-sidebar.svg or update ICON_SOURCE." >&2
    exit 1
fi

# Remove files from previous builds and packages.
rm -rf "$BUILD_DIR" "$PACKAGE_ROOT"
mkdir -p "$DEBIAN_DIR" "$OUTPUT_DIR"
rm -f "$DEB_FILE"

# Configure and build the application.
cmake -S "$ROOT_DIR" -B "$BUILD_DIR" \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DCMAKE_BUILD_TYPE=Release

cmake --build "$BUILD_DIR" --parallel

# Install the application files into the package directory structure.
DESTDIR="$PACKAGE_ROOT" cmake --install "$BUILD_DIR"

# Install the application icon.
mkdir -p "$ICON_DIR"
install -m 644 "$ICON_SOURCE" "$ICON_DIR/antix-sidebar.svg"

# Install the application launcher.
mkdir -p "$APPLICATIONS_DIR"
cat > "$APPLICATIONS_DIR/antix-sidebar.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=antiX Sidebar
Comment=Sidebar with calendar, weather, news, and audio controls
Exec=$EXECUTABLE
Icon=antix-sidebar
Terminal=false
Categories=Utility;
EOF

# Create the Debian control file.
cat > "$DEBIAN_DIR/control" <<EOF
Package: $PACKAGE
Version: $VERSION
Section: utils
Priority: optional
Architecture: $ARCHITECTURE
Maintainer: $MAINTAINER
Depends: libc6, libgtk-3-0 (>= 3.24), libcairo2 (>= 1.16), libcurl4, libxml2, libx11-6
Recommends: playerctl, icewm (>= 1.7)
Description: sidebar application for antiX
 Application with a calendar, weather, news, and audio controls.
EOF

chmod 755 "$DEBIAN_DIR"
find "$PACKAGE_ROOT" -type d -exec chmod 755 {} +

# Build the Debian package.
dpkg-deb --root-owner-group --build "$PACKAGE_ROOT" "$DEB_FILE"

echo
echo "Package created: $DEB_FILE"
echo
echo "Package contents:"
dpkg-deb --contents "$DEB_FILE"
