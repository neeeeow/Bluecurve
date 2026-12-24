pkg_check_modules(GTK2 gtk+-2.0)
if (NOT GTK2_FOUND)
  message(FATAL_ERROR "GTK 2 development libraries were not found.")
endif()
pkg_get_variable(GTK2_BINARY_VERSION gtk+-2.0 gtk_binary_version)
pkg_get_variable(GTK2_LIBDIR gtk+-2.0 libdir)

include_directories(${GTK2_INCLUDE_DIRS})
add_compile_options(${GTK2_CFLAGS_OTHER})

# Ignore warnings in the original GTK 2 engine code
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -w")

add_library(bluecurve MODULE
  bits.c
  bluecurve_rc_style.c
  bluecurve_rc_style.h
  bluecurve_style.c
  bluecurve_style.h
  bluecurve_theme_main.c
  extract-alpha.c
)
target_link_libraries(bluecurve ${GTK2_LIBRARIES})

install(TARGETS bluecurve LIBRARY DESTINATION ${GTK2_LIBDIR}/gtk-2.0/${GTK2_BINARY_VERSION}/engines)
