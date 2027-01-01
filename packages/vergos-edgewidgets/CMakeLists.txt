cmake_minimum_required(VERSION 3.25)
project(vergos-edgewidgets VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

find_package(ECM REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui DBus Network Qml Quick QuickControls2)
find_package(KF6Config REQUIRED)
find_package(LayerShellQt REQUIRED)

qt_standard_project_setup(REQUIRES 6.8)

# A library holding the QML module org.vergos.edgewidgets: the core
# (stacks, edit mode, config, layer shell) and every widget with its
# backend. vergos-session loads it as a part beside the other helpers, so
# they share one Qt Quick engine and its memory; vergos-edgewidgets runs it
# on its own. The target keeps the old name so the widget folders'
# build.cmake files link their libraries to it unchanged.
qt_add_library(vergos-edgewidgets SHARED)
set_target_properties(vergos-edgewidgets PROPERTIES OUTPUT_NAME vergos-edgewidgets-core)

file(GLOB CORE_QML RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/core/*.qml)
set_source_files_properties(qml/core/EdgeMetrics.qml qml/core/EdgeLocale.qml qml/widgets/notifications/NotificationFeed.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# Each widget folder holds a Widget.qml, so the files are compiled into the
# module but kept out of its qmldir, where the names would clash. The core
# loads them by path from qml/widgets/registry.js.
file(GLOB_RECURSE WIDGET_QML RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/widgets/*.qml qml/widgets/*.js)
# Only the Widget.qml files clash; a widget's helpers (ClockCityPicker,
# WeatherData...) have names of their own and must stay types its
# Widget.qml can use.
file(GLOB_RECURSE WIDGET_ROOTS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/widgets/*/Widget.qml)
set_source_files_properties(${WIDGET_ROOTS} qml/widgets/registry.js PROPERTIES QT_QML_SKIP_QMLDIR_ENTRY TRUE)
file(GLOB_RECURSE WIDGET_ASSETS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    qml/widgets/*.svg qml/widgets/*.png qml/widgets/*.jpg qml/widgets/*.webp qml/widgets/*.json)

# The widgets' C++ (readings, app data), each side in its own folder.
file(GLOB_RECURSE WIDGET_SOURCES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}
    src/system/*.cpp src/system/*.h src/apps/*.cpp src/apps/*.h)

qt_add_qml_module(vergos-edgewidgets
    URI org.vergos.edgewidgets
    VERSION 1.0
    NO_PLUGIN
    QML_FILES ${CORE_QML} ${WIDGET_QML}
    RESOURCES ${WIDGET_ASSETS}
    SOURCES
        src/core/edgeapp.cpp src/core/edgeapp.h
        src/core/edgeconfig.cpp src/core/edgeconfig.h
        src/core/stacksurface.cpp src/core/stacksurface.h
        src/core/edgecore.cpp src/core/edgecore.h
        src/core/edgeink.cpp src/core/edgeink.h
        ${WIDGET_SOURCES}
)
target_include_directories(vergos-edgewidgets PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src/system
    ${CMAKE_CURRENT_SOURCE_DIR}/src/apps
)
target_link_libraries(vergos-edgewidgets PRIVATE
    Qt6::Gui Qt6::DBus Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2
    KF6::ConfigCore
    LayerShellQt::Interface
)

# Libraries the widgets need beyond these: each side adds its own
# find_package and target_link_libraries(vergos-edgewidgets ...) here.
include(src/system/build.cmake OPTIONAL)
include(src/apps/build.cmake OPTIONAL)

install(TARGETS vergos-edgewidgets LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/vergos NAMELINK_SKIP)

qt_add_executable(vergos-edgewidgets-app src/core/main.cpp)
target_link_libraries(vergos-edgewidgets-app PRIVATE vergos-edgewidgets Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 KF6::ConfigCore)
target_include_directories(vergos-edgewidgets-app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/core)
set_target_properties(vergos-edgewidgets-app PROPERTIES
    OUTPUT_NAME vergos-edgewidgets
    INSTALL_RPATH ${CMAKE_INSTALL_FULL_LIBDIR}/vergos)
install(TARGETS vergos-edgewidgets-app RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

add_library(vergos-session-edgewidgets MODULE src/core/part.cpp)
target_link_libraries(vergos-session-edgewidgets PRIVATE vergos-edgewidgets Qt6::Qml KF6::ConfigCore)
target_include_directories(vergos-session-edgewidgets PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/core)
set_target_properties(vergos-session-edgewidgets PROPERTIES
    OUTPUT_NAME edgewidgets PREFIX ""
    INSTALL_RPATH ${CMAKE_INSTALL_FULL_LIBDIR}/vergos)
install(TARGETS vergos-session-edgewidgets LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/vergos-session)

# The Calendar widget's reader of a day's events, also as a QML plugin of
# its own (org.vergos.calendarevents) for the taskbar clock's calendar in
# plasmashell, which can't load the core library's module.
find_package(PkgConfig REQUIRED)
pkg_check_modules(EVENTS_ECAL REQUIRED IMPORTED_TARGET libecal-2.0)
pkg_check_modules(EVENTS_EDS REQUIRED IMPORTED_TARGET libedataserver-1.2)
qt_add_qml_module(vergos-calendarevents
    URI org.vergos.calendarevents
    VERSION 1.0
    PLUGIN_TARGET vergos-calendarevents
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/org/vergos/calendarevents
    SOURCES src/apps/todayevents.cpp src/apps/todayevents.h
)
target_include_directories(vergos-calendarevents PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/apps)
target_link_libraries(vergos-calendarevents PRIVATE Qt6::Core Qt6::Qml PkgConfig::EVENTS_ECAL PkgConfig::EVENTS_EDS)
set(EVENTS_QML_DIR ${QT6_INSTALL_QML}/org/vergos/calendarevents)
install(TARGETS vergos-calendarevents LIBRARY DESTINATION ${EVENTS_QML_DIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org/vergos/calendarevents/qmldir DESTINATION ${EVENTS_QML_DIR})

# cmake -DVERGOS_EDGEWIDGETS_TESTS=ON, then ctest. Needs an installed
# vergos-ui.
option(VERGOS_EDGEWIDGETS_TESTS "Build the tests" OFF)
if(VERGOS_EDGEWIDGETS_TESTS)
    enable_testing()
    add_test(NAME qml COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/qml/run.sh)
endif()

# Settings starts and stops this unit when widgets are switched, and the
# D-Bus activation file names it; both now ask vergos-session's part.
# Under /usr/lib whatever the library layout: systemd only looks there.
install(FILES data/vergos-edgewidgets.service DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user)
install(FILES data/org.vergos.EdgeWidgets.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)

# Translations: i18n/<package>_<lang>.ts, compiled to .qm and loaded by
# Vergos.UI for the language chosen in Settings.
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
file(GLOB TS_FILES ${CMAKE_CURRENT_SOURCE_DIR}/i18n/*.ts)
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
if(QM_FILES)
    install(FILES ${QM_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/vergos/translations)
endif()
