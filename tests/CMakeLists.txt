# Cove Tests

enable_testing()

find_package(Qt6 REQUIRED COMPONENTS Test)

# Test helper library
add_library(cove_test_utils STATIC
    TestUtils.hpp
    TestUtils.cpp
)

target_link_libraries(cove_test_utils
    PRIVATE
        Qt6::Core
        Qt6::Test
)

target_include_directories(cove_test_utils
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# Unit tests
add_subdirectory(unit)

# Integration tests (optional, may require external services)
if(COVE_BUILD_INTEGRATION_TESTS)
    add_subdirectory(integration)
endif()
