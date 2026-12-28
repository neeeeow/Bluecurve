cmake_minimum_required(VERSION 3.16)

project(bluecurve LANGUAGES C CXX)

# Toggle GTK 2/Qt 5 compilation if your distro lacks these legacy toolkits
option(COMPILE_GTK2_ENGINE "Compile and install the GTK 2 engine" ON)
option(COMPILE_QT5_STYLE "Compile and install the Qt 5 style" ON)

# Required tools and libraries
find_package(PkgConfig REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(SASSC_EXECUTABLE sassc REQUIRED)
find_program(GTK_UPDATE_ICON_CACHE gtk-update-icon-cache REQUIRED)

# Find GTK 2 (optional)
if (COMPILE_GTK2_ENGINE)
  pkg_check_modules(GTK2 REQUIRED IMPORTED_TARGET gtk+-2.0)
  pkg_get_variable(GTK2_BINARY_VERSION gtk+-2.0 gtk_binary_version)
  pkg_get_variable(GTK2_LIBDIR gtk+-2.0 libdir)
endif()

# Find GTK 3 / GModule
pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
pkg_get_variable(GTK3_PREFIX gtk+-3.0 prefix)
pkg_get_variable(GTK3_LIBDIR gtk+-3.0 libdir)
pkg_check_modules(GMODULE REQUIRED IMPORTED_TARGET gmodule-2.0)

set(QT_NO_CREATE_VERSIONLESS_TARGETS ON)
set(QT_NO_PRIVATE_MODULE_WARNING ON) # QCommonStylePrivate is required for style animations

# Find Qt 5 (optional!)
if (COMPILE_QT5_STYLE)
  find_package(Qt5 5.15 REQUIRED COMPONENTS Core Widgets)
  get_target_property(QT5_QMAKE_EXECUTABLE Qt5::qmake IMPORTED_LOCATION)
  execute_process(
    COMMAND "${QT5_QMAKE_EXECUTABLE}" -query QT_INSTALL_PLUGINS
    OUTPUT_VARIABLE QT5_PLUGINS_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
  )
endif()

# Find Qt 6
find_package(Qt6 6.0 REQUIRED COMPONENTS Core Widgets WidgetsPrivate)
if (IS_ABSOLUTE "${QT6_INSTALL_PLUGINS}")
  set(QT6_PLUGINS_DIR "${QT6_INSTALL_PLUGINS}")
else()
  set(QT6_PLUGINS_DIR "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}")
endif()

add_subdirectory(src)
