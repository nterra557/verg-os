# Keeps the list of apps to open again at sign-in current. It runs inside
# KWin because only KWin sees every window open and close.
find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ECM_FIND_MODULE_DIR})
find_package(Qt6 6.8 REQUIRED COMPONENTS DBus Widgets)
find_package(KWin 6.3 REQUIRED)
find_package(KF6 6.10 REQUIRED COMPONENTS Config)

add_library(vergos_restoreapps MODULE main.cpp restoreapps.cpp restoreapps.h)
set_target_properties(vergos_restoreapps PROPERTIES AUTOMOC ON PREFIX "")
# Plasma installs its helpers in the library folder's libexec on Debian.
target_compile_definitions(vergos_restoreapps PRIVATE
    FALLBACK_SESSION_SAVE="${CMAKE_INSTALL_FULL_LIBDIR}/libexec/plasma-fallback-session-save")
target_link_libraries(vergos_restoreapps PRIVATE KWin::kwin KF6::ConfigCore Qt6::Core Qt6::DBus)

install(TARGETS vergos_restoreapps LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/kwin/plugins)
