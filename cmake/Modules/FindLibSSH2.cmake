#[=======================================================================[.rst:
FindLibSSH2
-----------

Find the libssh2 library.

Imported Targets
^^^^^^^^^^^^^^^^

This module defines the following :prop_tgt:`IMPORTED` targets:

``LibSSH2::LibSSH2``
  The libssh2 library, if found.

Result Variables
^^^^^^^^^^^^^^^^

This module will set the following variables:

``LIBSSH2_FOUND``
  True if libssh2 was found.
``LIBSSH2_INCLUDE_DIRS``
  Include directories for libssh2.
``LIBSSH2_LIBRARIES``
  Libraries to link against for libssh2.
``LIBSSH2_VERSION``
  Version of libssh2.

#]=======================================================================]

# Try CMake config mode first (vcpkg provides this)
find_package(libssh2 QUIET CONFIG)
if(libssh2_FOUND OR Libssh2_FOUND)
    set(LIBSSH2_FOUND TRUE)
    if(NOT TARGET LibSSH2::LibSSH2)
        if(TARGET libssh2::libssh2)
            add_library(LibSSH2::LibSSH2 INTERFACE IMPORTED)
            target_link_libraries(LibSSH2::LibSSH2 INTERFACE libssh2::libssh2)
        elseif(TARGET Libssh2::libssh2)
            add_library(LibSSH2::LibSSH2 INTERFACE IMPORTED)
            target_link_libraries(LibSSH2::LibSSH2 INTERFACE Libssh2::libssh2)
        endif()
    endif()
    message(STATUS "Found LibSSH2 via CMake config")
    return()
endif()

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PC_LIBSSH2 QUIET libssh2)
endif()

find_path(LIBSSH2_INCLUDE_DIR
    NAMES libssh2.h
    HINTS
        ${PC_LIBSSH2_INCLUDEDIR}
        ${PC_LIBSSH2_INCLUDE_DIRS}
    PATH_SUFFIXES include
)

find_library(LIBSSH2_LIBRARY
    NAMES ssh2 libssh2
    HINTS
        ${PC_LIBSSH2_LIBDIR}
        ${PC_LIBSSH2_LIBRARY_DIRS}
    PATH_SUFFIXES lib lib64
)

if(LIBSSH2_INCLUDE_DIR AND EXISTS "${LIBSSH2_INCLUDE_DIR}/libssh2.h")
    file(STRINGS "${LIBSSH2_INCLUDE_DIR}/libssh2.h" _libssh2_version_str
        REGEX "^#define[\t ]+LIBSSH2_VERSION[\t ]+\"[^\"]*\"")
    if(_libssh2_version_str)
        string(REGEX REPLACE "^#define[\t ]+LIBSSH2_VERSION[\t ]+\"([^\"]*)\".*" "\\1"
            LIBSSH2_VERSION "${_libssh2_version_str}")
    endif()
    unset(_libssh2_version_str)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(LibSSH2
    REQUIRED_VARS
        LIBSSH2_LIBRARY
        LIBSSH2_INCLUDE_DIR
    VERSION_VAR
        LIBSSH2_VERSION
)

if(LIBSSH2_FOUND)
    set(LIBSSH2_INCLUDE_DIRS ${LIBSSH2_INCLUDE_DIR})
    set(LIBSSH2_LIBRARIES ${LIBSSH2_LIBRARY})

    if(NOT TARGET LibSSH2::LibSSH2)
        add_library(LibSSH2::LibSSH2 UNKNOWN IMPORTED)
        set_target_properties(LibSSH2::LibSSH2 PROPERTIES
            IMPORTED_LOCATION "${LIBSSH2_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${LIBSSH2_INCLUDE_DIR}"
        )
    endif()
endif()

mark_as_advanced(LIBSSH2_INCLUDE_DIR LIBSSH2_LIBRARY)
