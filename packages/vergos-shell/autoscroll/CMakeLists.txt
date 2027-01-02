# Pressing the mouse wheel down scrolls as the mouse moves, as on Windows.
find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ECM_FIND_MODULE_DIR})
find_package(Qt6 6.8 REQUIRED COMPONENTS DBus Gui Quick Widgets)
find_package(KWin 6.3 REQUIRED)

add_library(vergos_autoscroll MODULE main.cpp autoscroll.cpp autoscroll.h middleclicks.cpp middleclicks.h)
set_target_properties(vergos_autoscroll PROPERTIES AUTOMOC ON PREFIX "")
target_link_libraries(vergos_autoscroll PRIVATE KWin::kwin Qt6::Core Qt6::Gui Qt6::DBus)

install(TARGETS vergos_autoscroll LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/kwin/plugins)
