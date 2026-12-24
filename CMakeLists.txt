cmake_minimum_required(VERSION 3.12)

project(bluecurve-gtk)

# we need to provide this option since GTK 2 is being removed from some distributions
option(COMPILE_GTK2_ENGINE "Compile and install the GTK 2 engine" ON)

find_package(PkgConfig REQUIRED)

# Set up GTK 3 (needed for installation directories)
pkg_check_modules(GTK3 gtk+-3.0)
if (NOT GTK3_FOUND)
  message(FATAL_ERROR "GTK 3 development libraries were not found.")
endif()
pkg_get_variable(GTK3_PREFIX gtk+-3.0 prefix)

set(THEMES_BUILD_DIR "${CMAKE_BINARY_DIR}/themes")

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

add_subdirectory(src)
