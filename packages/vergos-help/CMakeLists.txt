cmake_minimum_required(VERSION 3.25)
project(vergos-help VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus)
qt_standard_project_setup(REQUIRES 6.8)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SECCOMP REQUIRED IMPORTED_TARGET libseccomp)

# The guides as they come from the vergos-help repo, unpacked by debian/rules,
# and Settings' list of pages, copied here by build/build.sh.
set(VERGOS_HELP_GUIDES ${CMAKE_CURRENT_SOURCE_DIR}/build-guides/src/content/docs CACHE PATH "The help centre's articles")
set(VERGOS_HELP_PAGES ${CMAKE_CURRENT_SOURCE_DIR}/settings/Pages.js CACHE FILEPATH "Settings' list of pages")
set(VERGOS_HELP_MODEL ${CMAKE_CURRENT_SOURCE_DIR}/model CACHE PATH "Folder with model_quantized.onnx and vocab.txt")
set(VERGOS_HELP_DATA ${CMAKE_INSTALL_PREFIX}/share/vergos-help)

include(CTest)
add_subdirectory(search)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/app/CMakeLists.txt)
    add_subdirectory(app)
endif()
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
