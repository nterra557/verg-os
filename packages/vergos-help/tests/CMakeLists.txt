find_package(Qt6 6.8 REQUIRED COMPONENTS Test)

qt_add_executable(search-tests search-tests.cpp)
target_link_libraries(search-tests PRIVATE search Qt6::Test)
target_compile_definitions(search-tests PRIVATE
    VOCABULARY="${VERGOS_HELP_MODEL}/vocab.txt"
    REFERENCE="${CMAKE_CURRENT_SOURCE_DIR}/tokenizer-reference.json")
add_test(NAME search COMMAND search-tests)

qt_add_executable(lockdown-test lockdown-test.cpp ../search/lockdown.cpp)
target_include_directories(lockdown-test PRIVATE ../search)
target_link_libraries(lockdown-test PRIVATE Qt6::Core PkgConfig::SECCOMP)
add_test(NAME lockdown COMMAND lockdown-test)

add_test(NAME answers COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/answers-test.py)
add_test(NAME service COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/service-test.py
    $<TARGET_FILE:vergos-search> ${PROJECT_BINARY_DIR}/share)
