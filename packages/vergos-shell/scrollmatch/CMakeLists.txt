# Two fingers on the touchpad scroll about as far in every app.
find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ECM_FIND_MODULE_DIR})
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick Widgets)
find_package(KWin 6.3 REQUIRED)
find_package(KF6 6.0 REQUIRED COMPONENTS Config)

add_library(vergos_scrollmatch MODULE main.cpp scrollmatch.cpp scrollmatch.h toolkit.cpp toolkit.h)
set_target_properties(vergos_scrollmatch PROPERTIES AUTOMOC ON PREFIX "")
target_link_libraries(vergos_scrollmatch PRIVATE KWin::kwin Qt6::Core KF6::ConfigCore)

install(TARGETS vergos_scrollmatch LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/kwin/plugins)
