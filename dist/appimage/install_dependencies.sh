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
