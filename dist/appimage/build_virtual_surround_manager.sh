#!/bin/sh

set -eu

ARCH=$(uname -m)
VERSION="${VERSION:-unknown}"
# Pinned commit of pkgforge-dev/Anylinux-AppImages, keep in sync with install_dependencies.sh
TOOLS_COMMIT=e6fe781bbd8baf37a4125fc4773232d4aaa47883
SHARUN="https://raw.githubusercontent.com/pkgforge-dev/Anylinux-AppImages/$TOOLS_COMMIT/useful-tools/quick-sharun.sh"

export ARCH
export VERSION
export ICON=./build_install/share/icons/hicolor/scalable/apps/de.berny23.virtual_surround_manager.svg
export DESKTOP=./build_install/share/applications/de.berny23.virtual_surround_manager.desktop
export OUTPATH=./build_appimage
export MAIN_BIN=virtual-surround-manager
export OUTNAME=virtual-surround-manager-"$VERSION"-"$ARCH".AppImage
export DEBLOAT_LOCALE=1

echo "Building Application"
echo "---------------------------------------------------------------"

cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DIS_APPIMAGE=1 --install-prefix "$(pwd)/build_install"
cmake --build build
cmake --install build

echo "Bundling AppImage..."
echo "---------------------------------------------------------------"
wget --retry-connrefused --tries=30 "$SHARUN" -O ./quick-sharun.sh
chmod +x ./quick-sharun.sh
# The filter-chain module runs inside the app and needs its graph plugins and the mixer, quick-sharun only bundles client modules
./quick-sharun.sh ./build_install/bin/virtual-surround-manager \
	/usr/lib/pipewire-0.3/libpipewire-module-filter-chain.so \
	/usr/lib/spa-0.2/audiomixer/libspa-audiomixer.so \
	/usr/lib/spa-0.2/filter-graph/libspa-filter-graph.so \
	/usr/lib/spa-0.2/filter-graph/libspa-filter-graph-plugin-builtin.so

# Copy files that are not auto-detected
cp -r ./build_install/share/virtual-surround-manager ./AppDir/share/
cp -r ./build_install/share/locale                   ./AppDir/share/

./quick-sharun.sh --make-appimage
