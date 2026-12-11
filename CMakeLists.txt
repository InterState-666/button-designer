cmake_minimum_required(VERSION 3.21)
project(ButtonDesigner VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Svg)

# Rendering engine, shared by the app and the command-line tool.
add_library(bdcore STATIC
    src/core/ButtonStyle.h      src/core/ButtonStyle.cpp
    src/core/ButtonRenderer.h   src/core/ButtonRenderer.cpp
    src/core/ImageEffects.h     src/core/ImageEffects.cpp
    src/core/SpriteSheet.h      src/core/SpriteSheet.cpp
    src/core/Design.h           src/core/Design.cpp
    src/core/Controls.h         src/core/Controls.cpp
    src/core/Art.h              src/core/Art.cpp
    src/core/Filmstrip.h        src/core/Filmstrip.cpp
    src/core/SvgPath.h          src/core/SvgPath.cpp
    src/core/Selection.h        src/core/Selection.cpp
    src/core/VectorCanvas.h     src/core/VectorCanvas.cpp
    src/core/SvgExport.h        src/core/SvgExport.cpp
    src/core/OptionStrip.h      src/core/OptionStrip.cpp
    src/core/Trace.h            src/core/Trace.cpp
)
target_include_directories(bdcore PUBLIC src)
target_link_libraries(bdcore PUBLIC Qt6::Core Qt6::Gui Qt6::Svg)

# Bundled icons (Lucide, ISC licence) and sample presets.
file(GLOB BD_ICONS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} resources/icons/lucide/*.svg)
file(GLOB BD_PRESETS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} presets/*.json)
qt_add_resources(bdcore "bd_icons"
    PREFIX "/icons/lucide" BASE resources/icons/lucide FILES ${BD_ICONS})
qt_add_resources(bdcore "bd_icon_tags"
    PREFIX "/icons" BASE resources/icons FILES resources/icons/lucide-tags.json)
qt_add_resources(bdcore "bd_presets"
    PREFIX "/presets" BASE presets FILES ${BD_PRESETS})

# App icon: regenerate with scripts/make-icon.sh after editing ButtonDesigner.svg.
set(BD_APP_ICON ${CMAKE_CURRENT_SOURCE_DIR}/resources/app-icon/ButtonDesigner.icns)
set_source_files_properties(${BD_APP_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

qt_add_executable(ButtonDesigner MACOSX_BUNDLE
    ${BD_APP_ICON}
    src/app/main.cpp
    src/app/MainWindow.h          src/app/MainWindow.cpp
    src/app/BoundPanel.h          src/app/BoundPanel.cpp
    src/app/StylePanel.h          src/app/StylePanel.cpp
    src/app/ControlPanel.h        src/app/ControlPanel.cpp
    src/app/ArtPanel.h            src/app/ArtPanel.cpp
    src/app/FilmStrip.h         src/app/FilmStrip.cpp
    src/app/TickColorsDialog.h  src/app/TickColorsDialog.cpp
    src/app/BigIndicatorStyle.h
    src/app/Section.h           src/app/Section.cpp
    src/app/ExtractDialog.h       src/app/ExtractDialog.cpp
    src/app/ToolDialogs.h         src/app/ToolDialogs.cpp
    src/app/PreviewWidget.h       src/app/PreviewWidget.cpp
    src/app/ColorButton.h         src/app/ColorButton.cpp
    src/app/IconPicker.h          src/app/IconPicker.cpp
    src/app/BatchExportDialog.h   src/app/BatchExportDialog.cpp
    src/app/ExportDialog.h        src/app/ExportDialog.cpp
    src/app/ExportWriter.h        src/app/ExportWriter.cpp
    src/app/SheetOptionsWidget.h  src/app/SheetOptionsWidget.cpp
)
target_link_libraries(ButtonDesigner PRIVATE bdcore Qt6::Widgets)
set_target_properties(ButtonDesigner PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Button Designer"
    MACOSX_BUNDLE_GUI_IDENTIFIER "local.buttondesigner"
    MACOSX_BUNDLE_ICON_FILE ButtonDesigner.icns
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)

add_executable(bd-render tools/bd_render.cpp)
target_link_libraries(bd-render PRIVATE bdcore)

add_executable(bd-tests tests/core_tests.cpp)
target_link_libraries(bd-tests PRIVATE bdcore)
