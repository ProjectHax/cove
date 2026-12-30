# Integration Tests
# These tests require external services (SFTP server, FTP server, etc.)

# SFTP connection test
add_executable(test_sftp_connection
    TestSftpConnection.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/FileItem.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/Connection.cpp
    ${CMAKE_SOURCE_DIR}/src/core/S3Acl.cpp
    ${CMAKE_SOURCE_DIR}/src/protocol/IProtocolHandler.cpp
    ${CMAKE_SOURCE_DIR}/src/protocol/ssh/SshSession.cpp
    ${CMAKE_SOURCE_DIR}/src/protocol/ssh/SshChannel.cpp
    ${CMAKE_SOURCE_DIR}/src/protocol/ssh/SshKeyAuth.cpp
    ${CMAKE_SOURCE_DIR}/src/protocol/handlers/SftpHandler.cpp
)

target_link_libraries(test_sftp_connection
    PRIVATE
        cove_test_utils
        Qt6::Core
        Qt6::Test
        LibSSH2::LibSSH2
        OpenSSL::SSL
        OpenSSL::Crypto
        $<$<PLATFORM_ID:Windows>:ws2_32>
)

target_include_directories(test_sftp_connection
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME SftpConnection COMMAND test_sftp_connection)

# FTP connection test
add_executable(test_ftp_connection
    TestFtpConnection.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/FileItem.cpp
    ${CMAKE_SOURCE_DIR}/src/core/models/Connection.cpp
    ${CMAKE_SOURCE_DIR}/src/core/S3Acl.cpp
    ${CMAKE_SOURCE_DIR}/src/protocol/IProtocolHandler.cpp
    ${CMAKE_SOURCE_DIR}/src/protocol/handlers/CurlInit.cpp
    ${CMAKE_SOURCE_DIR}/src/protocol/handlers/FtpHandler.cpp
)

target_link_libraries(test_ftp_connection
    PRIVATE
        cove_test_utils
        Qt6::Core
        Qt6::Test
        CURL::libcurl
)

target_include_directories(test_ftp_connection
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
)

add_test(NAME FtpConnection COMMAND test_ftp_connection)
