add_library(bluecurve MODULE
  bits.c
  bluecurve_rc_style.c
  bluecurve_rc_style.h
  bluecurve_style.c
  bluecurve_style.h
  bluecurve_theme_main.c
  extract-alpha.c
)

# Ignore warnings in the original GTK 2 engine code
target_compile_options(bluecurve PRIVATE -w)
target_link_libraries(bluecurve PRIVATE PkgConfig::GTK2)

install(TARGETS bluecurve LIBRARY DESTINATION "${GTK2_LIBDIR}/gtk-2.0/${GTK2_BINARY_VERSION}/engines")
