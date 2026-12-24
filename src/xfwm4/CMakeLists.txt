set(XFWM4_THEMES
  Bluecurve
  Bluecurve-BerriesAndCream
  Bluecurve-Gnome
  Bluecurve-Grape
  Bluecurve-Lime
  Bluecurve-Slate
  Bluecurve-Strawberry
  Bluecurve-Tangerine
)

set(XFWM4_OUTPUTS "")

foreach(THEME IN LISTS XFWM4_THEMES)
  file(GLOB XFWM4_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${THEME}/*")
  foreach(XF_FILE IN LISTS XFWM4_FILES)
    get_filename_component(XF_NAME "${XF_FILE}" NAME)
    bluecurve_copy_file("${XF_FILE}" "${THEMES_BUILD_DIR}/${THEME}/xfwm4/${XF_NAME}" XFWM4_OUTPUTS)
  endforeach()

  install(
    DIRECTORY "${THEMES_BUILD_DIR}/${THEME}/xfwm4"
    DESTINATION "${GTK3_PREFIX}/share/themes/${THEME}"
  )
endforeach()

add_custom_target(bluecurve_xfwm4 ALL DEPENDS ${XFWM4_OUTPUTS})
