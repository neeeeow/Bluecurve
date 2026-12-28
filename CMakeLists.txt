cmake_minimum_required(VERSION 3.12)

project(bluecurve-gtk LANGUAGES C)

# Provide this option since GTK 2 is being removed from some distributions
option(COMPILE_GTK2_ENGINE "Compile and install the GTK 2 engine" ON)

# Required tools and libraries
find_package(PkgConfig REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(SASSC_EXECUTABLE sassc REQUIRED)
find_program(GTK_UPDATE_ICON_CACHE gtk-update-icon-cache REQUIRED)

pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
pkg_get_variable(GTK3_PREFIX gtk+-3.0 prefix)
pkg_get_variable(GTK3_LIBDIR gtk+-3.0 libdir)

pkg_check_modules(GMODULE REQUIRED IMPORTED_TARGET gmodule-2.0)

if (COMPILE_GTK2_ENGINE)
  pkg_check_modules(GTK2 REQUIRED IMPORTED_TARGET gtk+-2.0)
  pkg_get_variable(GTK2_BINARY_VERSION gtk+-2.0 gtk_binary_version)
  pkg_get_variable(GTK2_LIBDIR gtk+-2.0 libdir)
endif()

add_subdirectory(src)
