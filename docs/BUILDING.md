# Building

## Native

### Dependencies for building the native package or AppImage

Arch Linux: `sudo pacman -S git ninja libpipewire base-devel extra-cmake-modules cmake kirigami kirigami-addons ki18n kcoreaddons kconfig breeze kiconthemes qt6-base qt6-declarative qqc2-desktop-style`

For other distributions, just look up how the packages are called in your distro: https://pkgs.org

### Native (for users)

1. Clone repository: `git clone https://github.com/Berny23/virtual-surround-manager.git`
2. Change directory: `cd virtual-surround-manager`
3. Prepare Build directory: `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release`
4. Build the project: `cmake --build build`
5. Install the project: `sudo cmake --install build`

### Native (for developers)

1. Clone repository: `git clone https://github.com/Berny23/virtual-surround-manager.git`
2. Change directory: `cd virtual-surround-manager`
3. Prepare Build directory and set local install path: `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug --install-prefix ~/.local`
4. Build the project: `cmake --build build`
5. Install the project: `cmake --install build`

## Flatpak

1. Clone repository: `git clone https://github.com/Berny23/virtual-surround-manager.git`
2. Change directory: `cd virtual-surround-manager`
3. Build the flatpak: `flatpak-builder --force-clean --user --install-deps-from=flathub --repo=repo --install flatpak_build ./dist/flatpak/de.berny23.virtual_surround_manager.Devel.json`
4. Run the program: `flatpak run de.berny23.virtual_surround_manager.Devel`

## AppImage

1. Clone repository: `git clone https://github.com/Berny23/virtual-surround-manager.git`
2. Change directory: `cd virtual-surround-manager`
3. Build the AppImage: `./dist/appimage/build_virtual_surround_manager.sh`
4. Make executable: `chmod +x ./build_appimage/virtual-surround-manager-unknown-x86_64.AppImage`
5. Run the program: `./build_appimage/virtual-surround-manager-unknown-x86_64.AppImage`

## Translations

Translations are stored as gettext files in `po/<language>/virtual-surround-manager.po`.

1. Copy an existing file, e.g. `po/de/virtual-surround-manager.po`, to `po/<language>/virtual-surround-manager.po` (`<language>` being the language code, like `es` or `pt_BR`)
2. Update the `Language` and `Last-Translator` headers and replace every `msgstr` with your translation, e.g. using [Lokalize](https://apps.kde.org/lokalize/) or [Poedit](https://poedit.net/)
3. Open a pull request
