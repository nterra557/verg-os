# The screen kept black for people beside the PC while it is used from
# elsewhere, in KWin, which draws it. Built against the exact KWin it runs
# in, like slow keys.
find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ECM_FIND_MODULE_DIR})
find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus)
find_package(KWin 6.3 REQUIRED)
find_package(KF6 6.10 REQUIRED COMPONENTS Config)

add_library(vergos_remoteprivacy MODULE main.cpp remoteprivacy.cpp remoteprivacy.h)
set_target_properties(vergos_remoteprivacy PROPERTIES AUTOMOC ON PREFIX "")
target_link_libraries(vergos_remoteprivacy PRIVATE KWin::kwin KF6::ConfigCore Qt6::Core Qt6::DBus Qt6::Gui)

install(TARGETS vergos_remoteprivacy LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/kwin/plugins)
