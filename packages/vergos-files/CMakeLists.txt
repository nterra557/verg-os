cmake_minimum_required(VERSION 3.25)
project(vergos-files VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus)
find_package(KF6KIO REQUIRED)
find_package(KF6Service REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SECCOMP REQUIRED IMPORTED_TARGET libseccomp)

# The Files window is gone. The safe box stays: App Bridge and Advanced
# protection still open a file with vergos-safebox.
add_executable(vergos-safebox src/safebox/main.cpp src/safeboxplan.cpp src/programs.cpp)
target_compile_definitions(vergos-safebox PRIVATE VERGOS_SAFEBOX_BUS="${CMAKE_INSTALL_FULL_DATADIR}/vergos-files/safebox-bus.conf")
target_include_directories(vergos-safebox PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(vergos-safebox PRIVATE Qt6::Core Qt6::DBus KF6::KIOCore KF6::Service PkgConfig::SECCOMP)

install(TARGETS vergos-safebox RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(PROGRAMS data/advanced-protection/safebox DESTINATION lib/vergos/advanced-protection.d)
install(FILES data/safebox-bus.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/vergos-files)
install(PROGRAMS shim/vergos-files DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.vergos.files.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/fm-shim-vergos-files.conf DESTINATION lib/systemd/user/fm-shim.service.d RENAME 50-vergos-files.conf)
