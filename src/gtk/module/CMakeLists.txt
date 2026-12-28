add_library(bluecurve-gtk-module MODULE
  main.c
  window_tweaks.c
  image_tweaks.c
  button_tweaks.c
  menu_item_tweaks.c
  scrolled_window_tweaks.c
  tree_view_tweaks.c
  statusbar_tweaks.c
  message_dialog_tweaks.c
)

target_compile_options(bluecurve-gtk-module PRIVATE -fvisibility=hidden)
target_link_libraries(bluecurve-gtk-module PRIVATE PkgConfig::GTK3 PkgConfig::GMODULE)

install(TARGETS bluecurve-gtk-module LIBRARY DESTINATION "${GTK3_LIBDIR}/gtk-3.0/modules")

# Automatically set environment variables to load the module
if (IS_DIRECTORY "${GTK3_PREFIX}/lib/environment.d")
  install(FILES 90-bluecurve-gtk-module.conf DESTINATION "${GTK3_PREFIX}/lib/environment.d")
endif()
if (IS_DIRECTORY "/etc/profile.d")
  install(FILES bluecurve-gtk-module.sh DESTINATION /etc/profile.d)
endif()
