set(THEMES_BUILD_DIR "${CMAKE_BINARY_DIR}/themes")
set(SHARED_CSS_FILES applications.css mate.css shade.css xfce.css)

# Shared build helpers used by theme subdirectories
function(bluecurve_discover_themes OUT_VAR)
  file(GLOB CANDIDATES LIST_DIRECTORIES true CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*")
  set(THEMES "")
  foreach(ITEM IN LISTS CANDIDATES)
    if (IS_DIRECTORY "${ITEM}")
      get_filename_component(THEME_NAME "${ITEM}" NAME)
      list(APPEND THEMES "${THEME_NAME}")
    endif()
  endforeach()
  list(SORT THEMES)
  set(${OUT_VAR} "${THEMES}" PARENT_SCOPE)
endfunction()

function(bluecurve_copy_file SRC DST OUTPUT_LIST_VAR)
  get_filename_component(DST_DIR "${DST}" DIRECTORY)
  add_custom_command(
    OUTPUT "${DST}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${DST_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy "${SRC}" "${DST}"
    DEPENDS "${SRC}"
    VERBATIM
  )
  set(${OUTPUT_LIST_VAR} ${${OUTPUT_LIST_VAR}} "${DST}" PARENT_SCOPE)
endfunction()

function(bluecurve_create_symlink TARGET LINK_PATH OUTPUT_LIST_VAR)
  cmake_parse_arguments(ARG "" "ENSURE_DIR" "DEPENDS" ${ARGN})
  get_filename_component(LINK_DIR "${LINK_PATH}" DIRECTORY)
  set(CMDS
    COMMAND ${CMAKE_COMMAND} -E make_directory "${LINK_DIR}"
  )
  if (ARG_ENSURE_DIR)
    list(APPEND CMDS COMMAND ${CMAKE_COMMAND} -E make_directory "${ARG_ENSURE_DIR}")
  endif()
  list(APPEND CMDS COMMAND ${CMAKE_COMMAND} -E create_symlink "${TARGET}" "${LINK_PATH}")
  add_custom_command(
    OUTPUT "${LINK_PATH}"
    ${CMDS}
    DEPENDS ${ARG_DEPENDS}
    VERBATIM
  )
  set(${OUTPUT_LIST_VAR} ${${OUTPUT_LIST_VAR}} "${LINK_PATH}" PARENT_SCOPE)
endfunction()

function(bluecurve_install_theme_subdir SUBDIR TARGET_NAME)
  bluecurve_discover_themes(THEMES)
  set(OUTPUTS "")

  foreach(THEME IN LISTS THEMES)
    file(GLOB THEME_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${THEME}/*")
    foreach(FILE IN LISTS THEME_FILES)
      get_filename_component(FILE_NAME "${FILE}" NAME)
      bluecurve_copy_file("${FILE}" "${THEMES_BUILD_DIR}/${THEME}/${SUBDIR}/${FILE_NAME}" OUTPUTS)
    endforeach()

    install(
      DIRECTORY "${THEMES_BUILD_DIR}/${THEME}/${SUBDIR}"
      DESTINATION "${GTK3_PREFIX}/share/themes/${THEME}"
    )
  endforeach()

  add_custom_target(${TARGET_NAME} ALL DEPENDS ${OUTPUTS})
endfunction()

add_subdirectory(gtk)
add_subdirectory(qt)
add_subdirectory(themes)
add_subdirectory(metacity)
add_subdirectory(xfwm4)
add_subdirectory(icons)
