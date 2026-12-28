# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.16)
file(STRINGS VERSION LE_VERSION LIMIT_COUNT 1)
project(luvarek-editor VERSION ${LE_VERSION} LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
# Match both the compiler and the installed runtime to the selected Qt.
# An explicitly empty LUVAREK_QT_PREFIX selects the distribution's Qt.
set(_default_qt_prefix "")
if(IS_DIRECTORY "/opt/essora/qt6")
    set(_default_qt_prefix "/opt/essora/qt6")
endif()
set(LUVAREK_QT_PREFIX "${_default_qt_prefix}" CACHE PATH "Custom Qt6 installation (empty: system Qt)")
if(LUVAREK_QT_PREFIX)
    find_package(Qt6 REQUIRED COMPONENTS Widgets PATHS "${LUVAREK_QT_PREFIX}" NO_DEFAULT_PATH)
else()
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
endif()
include(GNUInstallDirs)

file(WRITE ${CMAKE_BINARY_DIR}/prelude.qrc.in
    "<RCC><qresource prefix=\"/\"><file alias=\"prelude.lua\">@CMAKE_SOURCE_DIR@/src/prelude.lua</file></qresource></RCC>\n")
configure_file(${CMAKE_BINARY_DIR}/prelude.qrc.in ${CMAKE_BINARY_DIR}/prelude.qrc @ONLY)

add_executable(luvarek-editor
    src/main.cpp src/identity.cpp src/sessionappearance.cpp src/searchdialog.cpp src/mainwindow.cpp src/editorview.cpp src/nvimclient.cpp src/msgpack.cpp
    ${CMAKE_BINARY_DIR}/prelude.qrc data/resources.qrc data/i18n.qrc)
target_compile_definitions(luvarek-editor PRIVATE LUVAREK_EDITOR_VERSION="${PROJECT_VERSION}")
target_compile_options(luvarek-editor PRIVATE -Wall -Wextra)
target_link_libraries(luvarek-editor PRIVATE Qt6::Widgets)
if(LUVAREK_QT_PREFIX)
    # CMAKE_PREFIX_PATH only controls configuration. CMake otherwise drops
    # the build-tree RPATH on installation, which can load incompatible Qt
    # libraries from /lib when launching the installed application.
    set_target_properties(luvarek-editor PROPERTIES
        INSTALL_RPATH "$<TARGET_FILE_DIR:Qt6::Core>;$<TARGET_FILE_DIR:Qt6::Gui>;$<TARGET_FILE_DIR:Qt6::Widgets>")
endif()
install(TARGETS luvarek-editor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/luvarek-editor.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/icons/luvarek-editor.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(size 16 22 24 32 48 64 96 128 256)
    install(FILES data/icons/${size}x${size}/luvarek-editor.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps)
endforeach()

enable_testing()
add_executable(test-msgpack tests/msgpack_test.cpp src/msgpack.cpp)
target_include_directories(test-msgpack PRIVATE src)
target_link_libraries(test-msgpack PRIVATE Qt6::Core)
add_test(NAME msgpack COMMAND test-msgpack)
add_test(NAME x11-smoke COMMAND ${CMAKE_SOURCE_DIR}/tests/x11-smoke.sh $<TARGET_FILE:luvarek-editor>)
set_tests_properties(x11-smoke PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)

add_executable(test-assets tests/assets_test.cpp src/identity.cpp data/resources.qrc data/i18n.qrc)
target_include_directories(test-assets PRIVATE src)
target_link_libraries(test-assets PRIVATE Qt6::Widgets)
add_test(NAME assets COMMAND test-assets)
set_tests_properties(assets PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_test(NAME nvim-core COMMAND ${CMAKE_SOURCE_DIR}/tests/nvim-core.sh)
set_tests_properties(nvim-core PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
