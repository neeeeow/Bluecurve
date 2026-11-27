find_program(PYTHON3_EXECUTABLE python3 REQUIRED)
find_program(GTK_UPDATE_ICON_CACHE gtk-update-icon-cache REQUIRED)

set(BLUECURVE_ICON_DIR "${CMAKE_CURRENT_BINARY_DIR}/Bluecurve")
set(BLUECURVE_ICON_CACHE "${BLUECURVE_ICON_DIR}/icon-theme.cache")
set(ICONTHEME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/icontheme")
set(ICONTHEME_SCRIPT "${ICONTHEME_DIR}/icontheme_to_svg.py")
set(ICON_INDEX_THEME "${CMAKE_CURRENT_SOURCE_DIR}/index.theme")
set(ICON_CURSORS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/cursors")

file(GLOB ICONTHEME_FILES CONFIGURE_DEPENDS "${ICONTHEME_DIR}/*.icontheme")
list(SORT ICONTHEME_FILES)
file(GLOB ICONTHEME_AI_FILES CONFIGURE_DEPENDS "${ICONTHEME_DIR}/*.ai")
file(GLOB_RECURSE CURSOR_FILES CONFIGURE_DEPENDS "${ICON_CURSORS_DIR}/*")

# Build the ordered list of commands to construct ${BLUECURVE_ICON_DIR}
set(ICON_BUILD_COMMANDS
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${BLUECURVE_ICON_DIR}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BLUECURVE_ICON_DIR}"
  COMMAND ${CMAKE_COMMAND} -E copy "${ICON_INDEX_THEME}" "${BLUECURVE_ICON_DIR}/index.theme"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${ICON_CURSORS_DIR}" "${BLUECURVE_ICON_DIR}/cursors"
)

foreach(ICONTHEME_FILE IN LISTS ICONTHEME_FILES)
  list(APPEND ICON_BUILD_COMMANDS
    COMMAND "${PYTHON3_EXECUTABLE}" -B "${ICONTHEME_SCRIPT}" "${ICONTHEME_FILE}" "${BLUECURVE_ICON_DIR}"
  )
endforeach()

list(APPEND ICON_BUILD_COMMANDS
  COMMAND "${PYTHON3_EXECUTABLE}" -B -c
    "list(__import__('os').symlink(d.name, d.parent / (d.name + '@2x')) for d in sorted(__import__('pathlib').Path(__import__('sys').argv[1]).iterdir()) if d.is_dir() and not d.is_symlink() and d.name != 'cursors')"
    "${BLUECURVE_ICON_DIR}"
  COMMAND "${GTK_UPDATE_ICON_CACHE}" -f "${BLUECURVE_ICON_DIR}"
)

add_custom_command(
  OUTPUT "${BLUECURVE_ICON_CACHE}"
  ${ICON_BUILD_COMMANDS}
  DEPENDS
    "${ICONTHEME_SCRIPT}"
    "${ICON_INDEX_THEME}"
    ${ICONTHEME_FILES}
    ${ICONTHEME_AI_FILES}
    ${CURSOR_FILES}
  COMMENT "Building Bluecurve SVG icon theme in ${BLUECURVE_ICON_DIR}"
  VERBATIM
)

add_custom_target(bluecurve_icons ALL DEPENDS "${BLUECURVE_ICON_CACHE}")

install(DIRECTORY "${BLUECURVE_ICON_DIR}" DESTINATION "${GTK3_PREFIX}/share/icons")
