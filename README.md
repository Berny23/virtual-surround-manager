<h2 align="center">
  <img src="src/assets/icons/de.berny23.virtual_surround_manager.svg" alt="Virtual Surround icon" width="160" height="160"/>
  <br>
  Virtual Surround
</h2>

<p align="center">
  <strong>3D sound for headphones on Linux</strong>
</p>

<p align="center">
<a href="https://www.buymeacoffee.com/Berny23" title="Donate to this project using Buy Me A Coffee"><img src="https://img.shields.io/badge/buy%20me%20a%20coffee-donate-yellow.svg" alt="Buy Me A Coffee donate button" /></a>
</p>

## Features

- Enable or disable seamlessly, without changing your default device
- Use your own **HRIR files** as virtualization presets, same as **HeSuVi** on Windows
- Run it in the background with a **system tray icon** (see app settings)
- Choose the **output device** and add a **volume boost** in the settings
- Choose which **applications** are virtualized
- Compatible with **EasyEffects** (and most similar apps)
- Uses only the **PipeWire C API**, no config files or service restarts needed
- Modern **Kirigami** user interface

## Screenshot

<img width="552" height="580" alt="Screenshot of this app" src="dist/flatpak/screenshots/main-window-dark.webp" />

## Installation

This app requires the PipeWire audio system, which recent Linux distributions use by default.

### Flatpak (Recommended)

Compatible with any distribution.

<a href='https://flathub.org/en/apps/de.berny23.virtual_surround_manager'><img width='240' alt='Get Virtual Surround on Flathub' src='https://flathub.org/api/badge?svg&locale=en'/></a>

### AppImage

Compatible with any distribution.
Just [download](https://github.com/Berny23/virtual-surround-manager/releases/latest) and run. Use the "x86_64" file if you're unsure.

### AUR

For Arch Linux and derivatives. Install with your AUR manager, like: `yay -S virtual-surround-manager`

### Third-party packages

These packages are maintained and provided by community members.

- [Fedora](https://software.opensuse.org/download/package?package=virtual-surround-manager&project=home%3AAndnoVember%3AFedora) (by AndnoVember)
- [Ubuntu/Debian](https://software.opensuse.org/download.html?package=virtual-surround-manager&project=home%3AAndnoVember%3ADebian) (by AndnoVember)
- [OpenSUSE](https://software.opensuse.org/download/package?package=virtual-surround-manager&project=home%3AAndnoVember%3ALXQt%3AQt6) (by AndnoVember)
- [Arch Linux](https://software.opensuse.org/download/package?package=virtual-surround-manager&project=home%3AAndnoVember%3AArch) (by AndnoVember)

## Usage

Just open the settings of your favorite game or media player and select real 7.1 or 5.1 audio output. Do not use any additional in-game virtualization setting (like a "headphone" or "3D audio" profile).

### Adding profiles

Click "Open folder" and place HRIR WAV files there. To show a description below a profile, add a text file with the same name next to it (e.g. `my_profile.txt` for `my_profile.wav`).

### Usage with EasyEffects and similar apps

In EasyEffects:
- Tick "Enable" for Virtual Surround Manager
- Tick "Exclude" for the actual game/app

Both apps re-route audio, so the 7.1/5.1 game must be excluded in EasyEffects. This way, Virtual Surround processes it first and EasyEffects applies your effects to the stereo result:

Game (7.1/5.1 channels) → Virtual Surround Sink (7.1/5.1 channels) → Virtual Surround Source (2 channels) → Easy Effects Sink (2 channels) → All your EasyEffects plugins → Headphones (2 channels)

To bypass Virtual Surround for a specific app (like a music player or Discord), tick "Enable" for that app in EasyEffects instead.

### Check internal connections

To check if everything is working correctly, this is what audio routing should look like in [coppwr](https://flathub.org/en/apps/io.github.dimtpap.coppwr). If you don't use EasyEffects, the "Virtual Surround Source" should be directly connected to your headphones.
<br>
<img width="3401" height="849" alt="Audio routing in coppwr" src="https://github.com/user-attachments/assets/1bdb0cec-f318-4f50-9469-1ef502a2bc19" />

## Building and contributing

See [docs/BUILDING.md](docs/BUILDING.md) for building from source and adding translations.

## Acknowledgements

- The [EasyEffects](https://github.com/wwmm/easyeffects) project for research on the API, because the PipeWire docs are quite lacking for beginners
- The [HeSuVi](https://hesuvi.net) project for their awesome collection of HRIR WAV files

## License

This project is licensed under the [MIT License](LICENSE).
