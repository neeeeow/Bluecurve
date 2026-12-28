function(bluecurve_add_qt_style QT_VER PLUGINS_DIR)
  set(TARGET_NAME bluecurve-style-qt${QT_VER})

  add_library(${TARGET_NAME} MODULE
    bluecurvestyle.cpp
    bluecurvestyleplugin.cpp
  )

  set_target_properties(${TARGET_NAME} PROPERTIES
    OUTPUT_NAME bluecurve
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qt${QT_VER}"
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
  )

  target_link_libraries(${TARGET_NAME} PRIVATE
    Qt${QT_VER}::Core
    Qt${QT_VER}::Widgets
    Qt${QT_VER}::WidgetsPrivate
  )

  install(TARGETS ${TARGET_NAME} LIBRARY DESTINATION "${PLUGINS_DIR}/styles")
endfunction()

if (COMPILE_QT5_STYLE)
  bluecurve_add_qt_style(5 "${QT5_PLUGINS_DIR}")
endif()
bluecurve_add_qt_style(6 "${QT6_PLUGINS_DIR}")
