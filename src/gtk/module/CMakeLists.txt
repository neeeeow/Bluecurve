pkg_get_variable(GTK3_LIBDIR gtk+-3.0 libdir)
pkg_check_modules(GMODULE REQUIRED gmodule-2.0)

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

target_include_directories(bluecurve-gtk-module PRIVATE ${GTK3_INCLUDE_DIRS} ${GMODULE_INCLUDE_DIRS})
target_compile_options(bluecurve-gtk-module PRIVATE ${GTK3_CFLAGS_OTHER} ${GMODULE_CFLAGS_OTHER} -fvisibility=hidden)
target_link_libraries(bluecurve-gtk-module PRIVATE ${GTK3_LIBRARIES} ${GMODULE_LIBRARIES})

install(TARGETS bluecurve-gtk-module LIBRARY DESTINATION ${GTK3_LIBDIR}/gtk-3.0/modules)

if (IS_DIRECTORY "/usr/lib/environment.d")
  install(FILES 90-bluecurve-gtk-module.conf DESTINATION ${GTK3_PREFIX}/lib/environment.d)
endif()

if (IS_DIRECTORY "/etc/profile.d")
  install(FILES bluecurve-gtk-module.sh DESTINATION /etc/profile.d)
endif()
