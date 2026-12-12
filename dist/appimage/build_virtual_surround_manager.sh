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
# Only bundle the QML modules the app imports, not all of /usr/lib/qt6/qml (Plasma, KWin, FFmpeg...).
# The org.kde.desktop style is chosen at runtime, so scan it as well.
QML_DIR=/usr/lib/qt6/qml
ADD_DIR=$(
	for root in ./src/qml "$QML_DIR"/org/kde/desktop; do
		/usr/lib/qt6/qmlimportscanner -rootPath "$root" -importPath "$QML_DIR"
	done | sed -n 's/^ *"path": "\(.*\)",*$/\1/p' | sort -u
)
export ADD_DIR
export DEPLOY_QML=0

# The filter-chain module runs inside the app and needs its graph plugins and the mixer, quick-sharun only bundles client modules
./quick-sharun.sh ./build_install/bin/virtual-surround-manager \
	/usr/lib/pipewire-0.3/libpipewire-module-filter-chain.so \
	/usr/lib/spa-0.2/audiomixer/libspa-audiomixer.so \
	/usr/lib/spa-0.2/filter-graph/libspa-filter-graph.so \
	/usr/lib/spa-0.2/filter-graph/libspa-filter-graph-plugin-builtin.so

# Copy files that are not auto-detected
cp -r ./build_install/share/virtual-surround-manager ./AppDir/share/
cp -r ./build_install/share/locale                   ./AppDir/share/

# Translations of the KDE libraries (About page, Kirigami controls), removed by DEBLOAT_LOCALE
for f in libkirigami6_qt.qm kirigami-addons6.mo qqc2desktopstyle_qt.qm ki18n6.mo kcoreaddons6_qt.qm kconfig6_qt.qm kiconthemes6.mo; do
	for src in /usr/share/locale/*/LC_MESSAGES/"$f"; do
		[ -f "$src" ] || continue
		dst=./AppDir/share/locale/${src#/usr/share/locale/}
		mkdir -p "${dst%/*}"
		cp "$src" "$dst"
	done
done

./quick-sharun.sh --make-appimage
