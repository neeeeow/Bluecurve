## Contributing guidelines
Contributors are more than welcome. However to ensure cohesion throughout the project, contributors are asked to follow the guidelines laid out below.

### Guidelines for submitting bug reports
- If you have found a bug, first ensure that you are using the most recent commit of the theme before [opening a new issue](https://github.com/neeeeow/Bluecurve/issues/new) on GitHub. Also ensure that the issue has not already been reported.
- Ensure that you report the issue with adqeuate detail and include any steps you have taken to try to mitigate the problem.
- If possible, include a screenshot. This makes it much easier to pinpoint the cause of the problem.
### Guidelines for contributing code
If you have found a bug and have been able to fix it yourself or wish to implement a new feature, great! Before opening a pull request, please ensure that your patch adheres to the guidelines below:
- Ideally, tabs should be used for indentation in any CSS/SCSS code
- Ensure that your patch keeps the theme's appearance consistent with the GTK+2.0 theme in Fedora Core 3.
  - Installing Fedora Core 3 in a virtual machine is recommended for this. Fedora Core 3 ISO files can be found [here](https://archives.fedoraproject.org/pub/archive/fedora/linux/core/3/i386/iso/).
- Changes to the appearance of widgets should go in `src/gtk/css/_gtk-style.scss` (with reusable graphic helpers in `src/gtk/css/_drawing.scss` and `src/gtk/css/_functions.scss`).
- Changes to MATE and Xfce elements should go in `src/gtk/css/mate.scss` and `src/gtk/css/xfce.scss` respectively.
- Other application-specific changes should go in `src/gtk/css/applications.scss`.
- Do not add any additional color definitions to `src/themes/*/gtk.css`. Only add additional color definitions to `src/gtk/css/shade.css` (and bind them in `src/gtk/css/_colors.scss`) if absolutely necessary.
  - Color definitions that are in `shade.css` generally should be shades of the colors defined in `gtk.css`.
    - The shade values should come from the Bluecurve GTK+2.0 engine source code
### Guidelines for contributing icons
- New icons should be drawn in Adobe Illustrator and included in the sprite sheets (stored as `.ai` files).
- Icon names & symlinks should be defined in the corresponding .icontheme files.
- The use of AI-generated icons is **strictly prohibited**.
