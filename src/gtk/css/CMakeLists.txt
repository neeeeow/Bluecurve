find_program(SASSC_EXECUTABLE sassc REQUIRED)

set(BLUECURVE_GTK3_DIR "${THEMES_BUILD_DIR}/Bluecurve/gtk-3.0")
set(BLUECURVE_GTK4_DIR "${THEMES_BUILD_DIR}/Bluecurve/gtk-4.0")

set(GTK_CSS_OUTPUTS "")

function(bluecurve_compile_scss INPUT OUTPUT)
  cmake_parse_arguments(ARG "" "" "DEPENDS" ${ARGN})
  get_filename_component(OUTPUT_DIR "${OUTPUT}" DIRECTORY)
  add_custom_command(
    OUTPUT "${OUTPUT}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${OUTPUT_DIR}"
    COMMAND "${SASSC_EXECUTABLE}" -t compact -I "${CMAKE_CURRENT_SOURCE_DIR}" "${INPUT}" "${OUTPUT}"
    DEPENDS "${INPUT}" ${ARG_DEPENDS}
    COMMENT "Compiling ${OUTPUT}"
    VERBATIM
  )
  set(GTK_CSS_OUTPUTS ${GTK_CSS_OUTPUTS} "${OUTPUT}" PARENT_SCOPE)
endfunction()

set(SCSS_COLORS "${CMAKE_CURRENT_SOURCE_DIR}/_colors.scss")
set(SCSS_FUNCTIONS "${CMAKE_CURRENT_SOURCE_DIR}/_functions.scss")
set(SCSS_DRAWING "${CMAKE_CURRENT_SOURCE_DIR}/_drawing.scss")
set(SCSS_GTK_STYLE "${CMAKE_CURRENT_SOURCE_DIR}/_gtk-style.scss")

bluecurve_compile_scss(
  "${CMAKE_CURRENT_SOURCE_DIR}/gtk-style-3.scss"
  "${BLUECURVE_GTK3_DIR}/gtk-style.css"
  DEPENDS "${SCSS_GTK_STYLE}" "${SCSS_COLORS}" "${SCSS_FUNCTIONS}" "${SCSS_DRAWING}"
)

bluecurve_compile_scss(
  "${CMAKE_CURRENT_SOURCE_DIR}/gtk-style-4.scss"
  "${BLUECURVE_GTK4_DIR}/gtk-style.css"
  DEPENDS "${SCSS_GTK_STYLE}" "${SCSS_COLORS}" "${SCSS_FUNCTIONS}" "${SCSS_DRAWING}"
)

bluecurve_compile_scss(
  "${CMAKE_CURRENT_SOURCE_DIR}/applications.scss"
  "${BLUECURVE_GTK3_DIR}/applications.css"
  DEPENDS "${SCSS_COLORS}" "${SCSS_FUNCTIONS}" "${SCSS_DRAWING}"
)

bluecurve_compile_scss(
  "${CMAKE_CURRENT_SOURCE_DIR}/mate.scss"
  "${BLUECURVE_GTK3_DIR}/mate.css"
  DEPENDS "${SCSS_COLORS}" "${SCSS_FUNCTIONS}" "${SCSS_DRAWING}"
)

bluecurve_compile_scss(
  "${CMAKE_CURRENT_SOURCE_DIR}/xfce.scss"
  "${BLUECURVE_GTK3_DIR}/xfce.css"
  DEPENDS "${SCSS_COLORS}" "${SCSS_FUNCTIONS}"
)

# Copy plain shade.css and image assets
bluecurve_copy_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/shade.css"
  "${BLUECURVE_GTK3_DIR}/shade.css"
  GTK_CSS_OUTPUTS
)

file(GLOB GTK_CSS_IMG_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/img/*")
foreach(IMG_FILE IN LISTS GTK_CSS_IMG_FILES)
  get_filename_component(IMG_NAME "${IMG_FILE}" NAME)
  bluecurve_copy_file("${IMG_FILE}" "${BLUECURVE_GTK3_DIR}/img/${IMG_NAME}" GTK_CSS_OUTPUTS)
endforeach()

# Symlink shared GTK 3 files into Bluecurve/gtk-4.0
set(SHARED_CSS_FILES applications.css mate.css shade.css xfce.css)
foreach(CSS_FILE IN LISTS SHARED_CSS_FILES)
  bluecurve_create_symlink(
    "../gtk-3.0/${CSS_FILE}"
    "${BLUECURVE_GTK4_DIR}/${CSS_FILE}"
    GTK_CSS_OUTPUTS
    DEPENDS "${BLUECURVE_GTK3_DIR}/${CSS_FILE}"
  )
endforeach()

bluecurve_create_symlink(
  "../gtk-3.0/img"
  "${BLUECURVE_GTK4_DIR}/img"
  GTK_CSS_OUTPUTS
  ENSURE_DIR "${BLUECURVE_GTK3_DIR}/img"
)

add_custom_target(bluecurve_gtk_css ALL DEPENDS ${GTK_CSS_OUTPUTS})
