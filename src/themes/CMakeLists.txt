set(GTK_THEMES
  Bluecurve
  Bluecurve-BerriesAndCream
  Bluecurve-Gnome
  Bluecurve-Grape
  Bluecurve-Lime
  Bluecurve-Slate
  Bluecurve-Strawberry
  Bluecurve-Tangerine
)

set(SHARED_CSS_FILES applications.css mate.css shade.css xfce.css)
set(BLUECURVE_GTK3_DIR "${THEMES_BUILD_DIR}/Bluecurve/gtk-3.0")
set(GTK_THEMES_OUTPUTS "")

foreach(THEME IN LISTS GTK_THEMES)
  set(THEME_SRC "${CMAKE_CURRENT_SOURCE_DIR}/${THEME}")
  set(THEME_DST "${THEMES_BUILD_DIR}/${THEME}")

  bluecurve_copy_file("${THEME_SRC}/index.theme" "${THEME_DST}/index.theme" GTK_THEMES_OUTPUTS)
  bluecurve_copy_file("${THEME_SRC}/gtkrc" "${THEME_DST}/gtk-2.0/gtkrc" GTK_THEMES_OUTPUTS)
  bluecurve_copy_file("${THEME_SRC}/gtk.css" "${THEME_DST}/gtk-3.0/gtk.css" GTK_THEMES_OUTPUTS)
  bluecurve_create_symlink(
    "../gtk-3.0/gtk.css"
    "${THEME_DST}/gtk-4.0/gtk.css"
    GTK_THEMES_OUTPUTS
    DEPENDS "${THEME_DST}/gtk-3.0/gtk.css"
  )

  # Color variants symlink their shared stylesheets & images to Bluecurve
  if (NOT THEME STREQUAL "Bluecurve")
    foreach(CSS_FILE IN LISTS SHARED_CSS_FILES)
      bluecurve_create_symlink(
        "../../Bluecurve/gtk-3.0/${CSS_FILE}"
        "${THEME_DST}/gtk-3.0/${CSS_FILE}"
        GTK_THEMES_OUTPUTS
      )
      bluecurve_create_symlink(
        "../../Bluecurve/gtk-4.0/${CSS_FILE}"
        "${THEME_DST}/gtk-4.0/${CSS_FILE}"
        GTK_THEMES_OUTPUTS
      )
    endforeach()

    bluecurve_create_symlink(
      "../../Bluecurve/gtk-3.0/gtk-style.css"
      "${THEME_DST}/gtk-3.0/gtk-style.css"
      GTK_THEMES_OUTPUTS
    )
    bluecurve_create_symlink(
      "../../Bluecurve/gtk-4.0/gtk-style.css"
      "${THEME_DST}/gtk-4.0/gtk-style.css"
      GTK_THEMES_OUTPUTS
    )
    bluecurve_create_symlink(
      "../../Bluecurve/gtk-3.0/img"
      "${THEME_DST}/gtk-3.0/img"
      GTK_THEMES_OUTPUTS
      ENSURE_DIR "${BLUECURVE_GTK3_DIR}/img"
    )
    bluecurve_create_symlink(
      "../gtk-3.0/img"
      "${THEME_DST}/gtk-4.0/img"
      GTK_THEMES_OUTPUTS
      ENSURE_DIR "${BLUECURVE_GTK3_DIR}/img"
    )
  endif()

  install(FILES "${THEME_DST}/index.theme" DESTINATION "${GTK3_PREFIX}/share/themes/${THEME}")
  install(
    DIRECTORY "${THEME_DST}/gtk-2.0" "${THEME_DST}/gtk-3.0" "${THEME_DST}/gtk-4.0"
    DESTINATION "${GTK3_PREFIX}/share/themes/${THEME}"
  )
endforeach()

add_custom_target(bluecurve_gtk_themes ALL DEPENDS ${GTK_THEMES_OUTPUTS})
add_dependencies(bluecurve_gtk_themes bluecurve_gtk_css)
