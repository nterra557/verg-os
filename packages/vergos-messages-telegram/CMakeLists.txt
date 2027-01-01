cmake_minimum_required(VERSION 3.25)
project(vergos-messages-telegram VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui)
qt_standard_project_setup(REQUIRES 6.8)

# Telegram's own client library, built first by debian/rules.
set(TDLIB_PREFIX "" CACHE PATH "Where TDLib is installed")
find_package(Td 1.8.70 REQUIRED PATHS "${TDLIB_PREFIX}" NO_DEFAULT_PATH)

# What tells Telegram which app this is. VERGOS's own are given at build time
# and are never in this repository; without them it says it is unavailable.
set(VERGOS_TELEGRAM_API_ID "$ENV{WILD_CHAT_API_ID}" CACHE STRING "api_id from my.telegram.org")
set(VERGOS_TELEGRAM_API_HASH "$ENV{WILD_CHAT_API_HASH}" CACHE STRING "api_hash from my.telegram.org")
if(NOT VERGOS_TELEGRAM_API_ID)
    set(VERGOS_TELEGRAM_API_ID 0)
endif()

add_library(engine STATIC src/engine.cpp src/engine.h src/td.cpp src/td.h)
target_include_directories(engine PUBLIC src)
target_compile_definitions(engine PUBLIC QT_NO_KEYWORDS
    VERGOS_TELEGRAM_VERSION="${PROJECT_VERSION}"
    VERGOS_TELEGRAM_API_ID=${VERGOS_TELEGRAM_API_ID}
    VERGOS_TELEGRAM_API_HASH="${VERGOS_TELEGRAM_API_HASH}")
target_link_libraries(engine PUBLIC Qt6::Core Qt6::Gui Td::TdJsonStatic)

qt_add_executable(telegram src/main.cpp)
target_link_libraries(telegram PRIVATE engine)
target_link_options(telegram PRIVATE -Wl,--gc-sections -Wl,--as-needed)
# The engine against a made-up library, so its tests need neither the network
# nor an account.
option(VERGOS_TELEGRAM_TESTS "Build the tests" OFF)
if(VERGOS_TELEGRAM_TESTS)
    enable_testing()
    qt_add_executable(telegram-selftest tests/selftest.cpp tests/faketd.cpp src/td.h src/engine.cpp src/engine.h)
    target_include_directories(telegram-selftest PRIVATE src)
    target_compile_definitions(telegram-selftest PRIVATE QT_NO_KEYWORDS VERGOS_TELEGRAM_VERSION="test" VERGOS_TELEGRAM_API_ID=1 VERGOS_TELEGRAM_API_HASH="test")
    target_link_libraries(telegram-selftest PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME telegram-selftest COMMAND telegram-selftest)
endif()

install(TARGETS telegram RUNTIME DESTINATION libexec/vergos-messages)
