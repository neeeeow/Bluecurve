set(METACITY_THEMES
  Bluecurve
  Bluecurve-Classic-RH8
  Bluecurve-Classic-RH9
)

set(METACITY_OUTPUTS "")

foreach(THEME IN LISTS METACITY_THEMES)
  file(GLOB METACITY_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${THEME}/*")
  foreach(MC_FILE IN LISTS METACITY_FILES)
    get_filename_component(MC_NAME "${MC_FILE}" NAME)
    bluecurve_copy_file("${MC_FILE}" "${THEMES_BUILD_DIR}/${THEME}/metacity-1/${MC_NAME}" METACITY_OUTPUTS)
  endforeach()

  install(
    DIRECTORY "${THEMES_BUILD_DIR}/${THEME}/metacity-1"
    DESTINATION "${GTK3_PREFIX}/share/themes/${THEME}"
  )
endforeach()

add_custom_target(bluecurve_metacity ALL DEPENDS ${METACITY_OUTPUTS})
