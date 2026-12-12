#!/bin/sh

pacman -Syu --noconfirm \
	curl \
	wget \
	xorg-server-xvfb \
	zsync \
	ninja \
	libpipewire \
	base-devel \
	extra-cmake-modules \
	cmake \
	patchelf \
	kirigami \
	kirigami-addons \
	ki18n \
	kcoreaddons \
	kconfig \
	breeze \
	kiconthemes \
	qt6-base \
	qt6-declarative \
	qqc2-desktop-style \
	qt6-wayland \
	wayland \
	qt6ct \
	kvantum \
	lxqt-qtplugin \
	plasma-integration \
	vulkan-headers \
	vulkan-tools \
	appstream-qt \
	pipewire \
	pipewire-audio

# Mesa without LLVM, required by quick-sharun and much smaller
# Pinned commit of pkgforge-dev/Anylinux-AppImages, keep in sync with build_virtual_surround_manager.sh
TOOLS_COMMIT=e6fe781bbd8baf37a4125fc4773232d4aaa47883
wget --retry-connrefused --tries=30 "https://raw.githubusercontent.com/pkgforge-dev/Anylinux-AppImages/$TOOLS_COMMIT/useful-tools/get-debloated-pkgs.sh" -O /tmp/get-debloated-pkgs.sh
sh /tmp/get-debloated-pkgs.sh --add-opengl
