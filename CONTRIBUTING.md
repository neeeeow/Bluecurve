# Contributing guidelines
Contributors are more than welcome. However, to ensure cohesion throughout the project, contributors are asked to follow the guidelines laid out below:

### Guidelines for submitting bug reports
- If you have found a bug, first ensure that you are using the most recent commit of the theme before [opening a new issue](https://github.com/neeeeow/Bluecurve/issues/new) on GitHub. Also ensure that the issue has not already been reported.
- Ensure that you report the issue with adequate detail and include any steps you have taken to try to mitigate the problem.
- If possible, include a screenshot. This makes it much easier to pinpoint the cause of the problem.

### Guidelines for contributing GTK code
- Ideally, tabs should be used for indentation in any CSS/SCSS/C code.
- Changes to the appearance of widgets should go in `src/gtk/css/_gtk-style.scss` (with reusable graphic helpers in `src/gtk/css/_drawing.scss` and `src/gtk/css/_functions.scss`).
- Changes to MATE and Xfce elements should go in `src/gtk/css/mate.scss` and `src/gtk/css/xfce.scss` respectively.
- Other application-specific changes should go in `src/gtk/css/applications.scss`.
- Do not add any additional color definitions to `src/themes/*/gtk.css`. Only add additional color definitions to `src/gtk/css/shade.css` (and bind them in `src/gtk/css/_colors.scss`) if absolutely necessary.
  - Color definitions that are in `shade.css` generally should be shades of the colors defined in `gtk.css`.
    - The shade values should come from the Bluecurve GTK+2.0 engine source code.
- Additional GTK 3 tweaks for the module should be placed in `src/gtk/module`. Each GTK 3 class that is modified gets its own file (and ensure you add the new file to `src/gtk/module/CMakeLists.txt`).

### Guidelines for contributing Qt code
- Visually, ensure that the Qt style is consistent with the GTK 2 theme.
- Use tabs for indentation in `.cpp`/`.h` files, and follow the existing section heading style.
- Keep the style strictly pure Qt. Do not introduce ECM, KDE Frameworks, or other KDE dependencies.
- Guard version-specific Qt code with `#if QT_VERSION >= QT_VERSION_CHECK(...)`, so both Qt 5 and Qt 6 styles build without error.
  - *Note: The Qt 5 style is deprecated, so test primarily on Qt 6 while ensuring that the Qt 5 style still compiles.*
- Do not hardcode color values; derive them from `QPalette` using the existing `BluecurveColorData` / `shade()` helpers.
- Use `scalePainter()` to ensure pixel-perfect drawing when fractional scaling is used.
- Write the style implementation in `src/qt/bluecurvestyle.cpp`.

### Guidelines for contributing icons
- New icons should be drawn in Adobe Illustrator and included in the sprite sheets (stored as `.ai` files).
- Icon names & symlinks should be defined in the corresponding `.icontheme` files.
- The use of AI-generated icons is **strictly prohibited**.
