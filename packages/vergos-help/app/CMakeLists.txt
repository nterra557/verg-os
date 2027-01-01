cmake_minimum_required(VERSION 3.25)
project(vergos-help-app VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

option(VERGOS_HELP_TESTS "Build the guide, text and window tests" OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui DBus Qml Quick QuickControls2 Svg)
find_package(KF6DBusAddons REQUIRED)
find_package(KF6WindowSystem REQUIRED)
find_package(KF6Config REQUIRED)

qt_standard_project_setup(REQUIRES 6.8)

file(GLOB QML_SOURCES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
set_source_files_properties(qml/HelpStyle.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(file ${QML_SOURCES})
    get_filename_component(name ${file} NAME)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()

# A library, so the tests drive the same window the app shows.
qt_add_library(helpcore STATIC)
target_compile_definitions(helpcore PRIVATE QT_NO_KEYWORDS)
qt_add_qml_module(helpcore
    URI Vergos.Help
    QML_FILES ${QML_SOURCES}
    RESOURCES data/org.vergos.help.svg
    SOURCES
        src/markdown.cpp src/markdown.h
        src/guides.cpp src/guides.h
        src/guidetext.cpp src/guidetext.h
        src/wordsearch.cpp src/wordsearch.h
        src/search.cpp src/search.h
        src/setupstate.cpp src/setupstate.h
        src/launcher.cpp src/launcher.h
)
target_include_directories(helpcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(helpcore PUBLIC
    Qt6::Gui Qt6::DBus Qt6::Qml Qt6::Quick Qt6::QuickControls2
    KF6::WindowSystem KF6::ConfigCore
)

qt_add_executable(vergos-help src/main.cpp)
target_compile_definitions(vergos-help PRIVATE VERGOS_HELP_VERSION="${PROJECT_VERSION}" QT_NO_KEYWORDS)
target_link_libraries(vergos-help PRIVATE helpcore helpcoreplugin KF6::DBusAddons)

if(VERGOS_HELP_TESTS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()

    qt_add_executable(guides-test tests/guides_test.cpp)
    target_link_libraries(guides-test PRIVATE helpcore Qt6::Test)

    qt_add_executable(search-stand-in tests/search_stand_in.cpp)
    target_link_libraries(search-stand-in PRIVATE helpcore)

    qt_add_executable(window-test tests/window_test.cpp)
    target_link_libraries(window-test PRIVATE helpcore helpcoreplugin Qt6::Test)
endif()

install(TARGETS vergos-help RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.vergos.help.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.vergos.help.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES data/org.vergos.help.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

# Translations: ../i18n/<package>_<lang>.ts, where the repo's tools keep them,
# compiled to .qm and loaded by Vergos.UI for the language chosen in Settings.
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
file(GLOB TS_FILES ${CMAKE_CURRENT_SOURCE_DIR}/../i18n/*.ts)
set(QM_FILES)
foreach(ts ${TS_FILES})
    get_filename_component(name ${ts} NAME_WE)
    set(qm ${CMAKE_CURRENT_BINARY_DIR}/i18n/${name}.qm)
    add_custom_command(OUTPUT ${qm}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/i18n
        COMMAND Qt6::lrelease -silent ${ts} -qm ${qm}
        DEPENDS ${ts} VERBATIM)
    list(APPEND QM_FILES ${qm})
endforeach()
add_custom_target(translations ALL DEPENDS ${QM_FILES})
install(FILES ${QM_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/vergos/translations)
