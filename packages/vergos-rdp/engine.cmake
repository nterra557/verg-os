# The Remote Desktop engine, shared by Windows mode's window client
# (vergos-rdp) and the Remote app (vergos-remote): the FreeRDP connection
# and its graphics pipeline, clipboard, sound and drives, reconnecting,
# keyboard layout and input, and the whole-desktop session.
#
# include() it from either package; it adds the static library
# vergos-rdp-engine, with its headers on the include path.

set(VERGOS_RDP_ENGINE_DIR ${CMAKE_CURRENT_LIST_DIR})

find_package(Qt6 6.8 REQUIRED COMPONENTS Core DBus Gui Network)
find_package(PkgConfig REQUIRED)
# 3.32 is the first FreeRDP that drew RemoteApp windows properly on VERGOS
# hardware; 3.15 drew only the first frame of each window.
pkg_check_modules(FREERDP REQUIRED IMPORTED_TARGET freerdp3>=3.32 freerdp-client3>=3.32 winpr3>=3.32)

add_library(vergos-rdp-engine STATIC
    ${VERGOS_RDP_ENGINE_DIR}/src/certificate.cpp ${VERGOS_RDP_ENGINE_DIR}/src/certificate.h
    ${VERGOS_RDP_ENGINE_DIR}/src/client.cpp ${VERGOS_RDP_ENGINE_DIR}/src/client.h
    ${VERGOS_RDP_ENGINE_DIR}/src/clipboard.cpp ${VERGOS_RDP_ENGINE_DIR}/src/clipboard.h
    ${VERGOS_RDP_ENGINE_DIR}/src/keymap.cpp ${VERGOS_RDP_ENGINE_DIR}/src/keymap.h
    ${VERGOS_RDP_ENGINE_DIR}/src/input.cpp ${VERGOS_RDP_ENGINE_DIR}/src/input.h
    ${VERGOS_RDP_ENGINE_DIR}/src/desktop.cpp ${VERGOS_RDP_ENGINE_DIR}/src/desktop.h
    ${VERGOS_RDP_ENGINE_DIR}/src/monitors.cpp ${VERGOS_RDP_ENGINE_DIR}/src/monitors.h
)
set_target_properties(vergos-rdp-engine PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
target_include_directories(vergos-rdp-engine PUBLIC ${VERGOS_RDP_ENGINE_DIR}/src)
# Nothing here may lean on API FreeRDP has already marked for removal.
target_compile_definitions(vergos-rdp-engine PUBLIC WITHOUT_FREERDP_3x_DEPRECATED)
target_link_libraries(vergos-rdp-engine PUBLIC Qt6::DBus Qt6::Gui Qt6::Network PkgConfig::FREERDP)
