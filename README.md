<p align="center">
  <img src="bluecurve-splash.png" alt="Bluecurve logo">
</p>

# Bluecurve GTK 3/4 + Qt 6
Red Hat Bluecurve theme ported over to GTK 3/4 and Qt 6. Designed for the MATE, Xfce and [Klassik](https://github.com/neeeeow/Klassik) desktop environments.

### Screenshot
![Desktop screenshot](screenshots/desktop.png)
### Screenshots (Widget preview, click to enlarge)
[<img alt="Default color scheme" src="screenshots/Bluecurve_awf.png?raw=true" width="200" />](screenshots/Bluecurve_awf.png?raw=true)
[<img alt="BerriesAndCream color scheme" src="screenshots/BerriesAndCream_awf.png?raw=true" width="200" />](screenshots/BerriesAndCream_awf.png?raw=true)
[<img alt="GNOME 2 color scheme" src="screenshots/Gnome_awf.png?raw=true" width="200" />](screenshots/Gnome_awf.png?raw=true)
[<img alt="Grape color scheme" src="screenshots/Grape_awf.png?raw=true" width="200" />](screenshots/Grape_awf.png?raw=true)\
[<img alt="Lime color scheme" src="screenshots/Lime_awf.png?raw=true" width="200" />](screenshots/Lime_awf.png?raw=true)
[<img alt="Slate color scheme" src="screenshots/Slate_awf.png?raw=true" width="200" />](screenshots/Slate_awf.png?raw=true)
[<img alt="Strawberry color scheme" src="screenshots/Strawberry_awf.png?raw=true" width="200" />](screenshots/Strawberry_awf.png?raw=true)
[<img alt="Tangerine color scheme" src="screenshots/Tangerine_awf.png?raw=true" width="200" />](screenshots/Tangerine_awf.png?raw=true)

## Contents
- GTK 2 engine and theme.
- GTK 3/4 theme, with support for dynamic color theming.
  - In KDE, selecting "Bluecurve-KDE" uses the active KDE color scheme.
- Custom GTK 3 module:
  - The module works alongside the GTK 3 theme to replicate GTK 2's behavior, and is loaded automatically.
    - *Note: the module is only activated if the selected GTK 3 theme begins with `Bluecurve`.*
  - Includes:
    - The option to disable client-side decorations (by setting the environment variable `GTK_CSD=0`).
    - Disabled icons have the classic pixelated effect seen on older GTK 2 themes (including Bluecurve) and hovered icons have the GTK 2 prelight saturation boost.
    - Icons re-added to stock buttons & menu items, and button icons are resized to 20px (as they were in GTK 2).
    - Functional resize grips added to status bars.
    - Mnemonics are always displayed, mimicking GTK 2 and Qt's behavior.
    - GTK 2-style tree views, with striped rows.
    - GTK 2-style scrollbar and scrolled window behavior.
    - GTK 2-style message dialogs, with dialog icons, left-aligned text, and correct button spacing/alignment.
- Qt 6 style, with fractional scaling support.
  - *Note: a Qt 5 style is also included as a fallback for older applications; however, it is deprecated and not actively supported!*
- Original Bluecurve Metacity themes, updated to support newer versions of MATE.
- Original Bluecurve XFWM4 theme, with additional color schemes.
- Bluecurve icons in scalable SVG format, built from the original Adobe Illustrator source.
- Bluecurve cursors.
- Luxi font family (fonts used originally in Red Hat 8-9 and early versions of Fedora and RHEL).
- Wallpapers that shipped with Red Hat 8-9 and early versions of Fedora, some of which were updated to widescreen by me.

## Installation

### Requirements
For compilation, the following are required:
- CMake 3.16+.
- GTK 3 development libraries, and optionally GTK 2.
- Qt 6.0+ development libraries (including `WidgetsPrivate`), and optionally Qt 5.15+.
- `pkg-config`.
- `gtk-update-icon-cache`.
- `sassc`.
- Python 3 (with `pycairo`, `numpy`, and `Pillow`).

### 1. Download the theme
Either [download the latest release](https://github.com/neeeeow/Bluecurve/releases) or clone the git repository:
```bash
git clone https://github.com/neeeeow/Bluecurve.git
cd Bluecurve
```

> [!CAUTION]
> You must either download the latest release or clone the git repository. Simply downloading the repository as a .zip file breaks symlinks and permissions!

### 2. Compile & install

> [!IMPORTANT]
> GTK 2 is no longer included on some distributions, including RHEL 10 and Debian 14. If your distribution does not include GTK 2, add the `-DCOMPILE_GTK2_ENGINE=OFF` flag to `cmake -B build` to disable GTK 2 engine compilation. Similarly, Qt 5 style compilation can be disabled (if your distribution does not include Qt 5) by adding the `-DCOMPILE_QT5_STYLE=OFF` flag.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build
```

Finally, log out and log back in to ensure the GTK 3 module gets loaded.

### (Optional) 3. Install Luxi fonts
> [!WARNING]
> Only do this step if your distribution doesn't include the Luxi font family.

First, ensure `~/.local/share/fonts` exists:
```bash
mkdir -p ~/.local/share/fonts
```
Next, copy the fonts to the directory:
```bash
cp fonts/*.ttf ~/.local/share/fonts
```

## Hints
### Enable Bluecurve Qt 5/6 style in MATE/Xfce
The Qt style can be enabled either by setting the environment variable `QT_STYLE_OVERRIDE=Bluecurve` or via `qt5ct`/`qt6ct`.

### Permanently disable client-side decorations
If your distribution uses systemd, client-side decorations can be disabled by running the commands:
```bash
mkdir -p ~/.config/environment.d
echo "GTK_CSD=0" > ~/.config/environment.d/gtk-csd.conf
```
For non-systemd distributions, add `export GTK_CSD=0` to `~/.profile`.
Afterwards, log out and log back in for the changes to take effect.
> [!NOTE]
> The disabling of client-side decorations is handled by the GTK 3 module, so `GTK_CSD=0` only applies when a `Bluecurve*` theme is active.

### Use Red Hat icon in MATE menu bar
Execute the following command:
```bash
gsettings set org.mate.panel.menubar icon-name 'redhat-icon-panel-menu'
```

## Contributing
Contributors are more than welcome! If you would like to contribute, first read the [contributing guidelines](CONTRIBUTING.md).

## Donate
Donations can be made through the [GitHub Sponsors](https://github.com/sponsors/neeeeow) page, and are greatly appreciated!
