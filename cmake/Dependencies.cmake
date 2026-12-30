# Find Qt6
find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network Concurrent Svg)
if(NOT APPLE AND NOT WIN32)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
endif()

# Find CURL
find_package(CURL REQUIRED)

# Find OpenSSL
find_package(OpenSSL REQUIRED)

# Find libssh2
find_package(LibSSH2 REQUIRED)

# Find Neon (WebDAV) - optional, not available on all platforms
find_package(Neon QUIET)
if(NEON_FOUND)
    message(STATUS "Neon found: WebDAV support enabled")
else()
    message(STATUS "Neon not found: WebDAV support disabled")
endif()

# Find QtKeychain
find_package(QtKeychain REQUIRED)

# Find or fetch nlohmann/json
find_package(nlohmann_json 3.11 QUIET)
if(NOT nlohmann_json_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.11.3
    )
    FetchContent_MakeAvailable(nlohmann_json)
endif()

# Print found library information
message(STATUS "Qt6 version: ${Qt6_VERSION}")
message(STATUS "CURL version: ${CURL_VERSION_STRING}")
message(STATUS "OpenSSL version: ${OPENSSL_VERSION}")
