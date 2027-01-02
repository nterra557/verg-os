cmake_minimum_required(VERSION 3.25)
project(vergos-pictures VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets DBus PrintSupport Qml Quick QuickControls2 ShaderTools)
find_package(KF6DBusAddons REQUIRED)
find_package(KF6GuiAddons REQUIRED)
find_package(KF6KIO REQUIRED)
find_package(KF6Purpose REQUIRED)
find_package(KF6Solid REQUIRED)
find_package(KF6WindowSystem REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(EXIV2 REQUIRED IMPORTED_TARGET exiv2>=0.28)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(vergos-pictures src/main.cpp)
target_compile_definitions(vergos-pictures PRIVATE VERGOS_PICTURES_VERSION="${PROJECT_VERSION}" QT_NO_KEYWORDS)

file(GLOB QML_SOURCES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
set_source_files_properties(qml/PicturesIcons.qml qml/Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(file ${QML_SOURCES})
    get_filename_component(name ${file} NAME)
    set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()

set(CORE_SOURCES
    src/imagefile.cpp src/imagefile.h
    src/photosource.cpp src/photosource.h
    src/library.cpp src/library.h
    src/photogrid.cpp src/photogrid.h
    src/editor.cpp src/editor.h
)

qt_add_qml_module(vergos-pictures
    URI Vergos.Pictures
    QML_FILES ${QML_SOURCES}
    RESOURCES data/vergos-pictures.svg
    SOURCES
        ${CORE_SOURCES}
        src/providers.cpp src/providers.h
        src/devices.cpp src/devices.h
        src/importer.cpp src/importer.h
        src/app.cpp src/app.h
        src/printdialog.cpp src/printdialog.h
        src/printpictures.cpp src/printpictures.h
)

qt_add_shaders(vergos-pictures "vergos-pictures-shaders"
    PREFIX /qt/qml/Vergos/Pictures
    GLSL "100es,120,150,300es"
    NOHLSL
    NOMSL
    FILES
        shaders/tile.frag
)

target_include_directories(vergos-pictures PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(vergos-pictures PRIVATE
    Qt6::Widgets Qt6::Gui Qt6::DBus Qt6::PrintSupport Qt6::Qml Qt6::Quick Qt6::QuickControls2
    KF6::DBusAddons KF6::GuiAddons KF6::KIOCore KF6::Purpose KF6::Solid KF6::WindowSystem
    PkgConfig::EXIV2
)

install(TARGETS vergos-pictures RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.vergos.pictures.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.vergos.pictures.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
# Also in the Vergos icon theme (vergos-branding); here too so Pictures has
# its icon under any theme.
install(FILES data/vergos-pictures.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

# Saving, removing a location, turning and the edits themselves, checked on
# real files at every build.
enable_testing()
find_package(Qt6 REQUIRED COMPONENTS Test)
qt_add_executable(picturestest tests/picturestest.cpp ${CORE_SOURCES})
target_compile_definitions(picturestest PRIVATE QT_NO_KEYWORDS)
target_include_directories(picturestest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(picturestest PRIVATE Qt6::Test Qt6::Gui Qt6::Qml Qt6::Quick PkgConfig::EXIV2)
add_test(NAME picturestest COMMAND picturestest)
set_tests_properties(picturestest PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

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
install(FILES ${QM_FILES} DESTINATION ${CMAKE_INSTALL_DATADIR}/vergos/translations)
