#[=======================================================================[.rst:
FindQtKeychain
--------------

Find the QtKeychain library for secure credential storage.

Imported Targets
^^^^^^^^^^^^^^^^

This module defines the following :prop_tgt:`IMPORTED` targets:

``QtKeychain::QtKeychain``
  The QtKeychain library, if found.

Result Variables
^^^^^^^^^^^^^^^^

This module will set the following variables:

``QTKEYCHAIN_FOUND``
  True if QtKeychain was found.
``QTKEYCHAIN_INCLUDE_DIRS``
  Include directories for QtKeychain.
``QTKEYCHAIN_LIBRARIES``
  Libraries to link against for QtKeychain.
``QTKEYCHAIN_VERSION``
  Version of QtKeychain.

#]=======================================================================]

# Try to find Qt6Keychain first (preferred)
find_package(Qt6Keychain QUIET CONFIG)
if(Qt6Keychain_FOUND)
    set(QTKEYCHAIN_FOUND TRUE)
    set(QTKEYCHAIN_LIBRARIES Qt6Keychain::Qt6Keychain)
    get_target_property(QTKEYCHAIN_INCLUDE_DIRS Qt6Keychain::Qt6Keychain INTERFACE_INCLUDE_DIRECTORIES)
    message(STATUS "Found Qt6Keychain via CMake config")
    return()
endif()

# Fallback to pkg-config
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PC_QTKEYCHAIN QUIET qt6keychain)
    if(NOT PC_QTKEYCHAIN_FOUND)
        pkg_check_modules(PC_QTKEYCHAIN QUIET qtkeychain-qt6)
    endif()
endif()

find_path(QTKEYCHAIN_INCLUDE_DIR
    NAMES qt6keychain/keychain.h keychain.h
    HINTS
        ${PC_QTKEYCHAIN_INCLUDEDIR}
        ${PC_QTKEYCHAIN_INCLUDE_DIRS}
    PATH_SUFFIXES include qt6keychain
)

find_library(QTKEYCHAIN_LIBRARY
    NAMES qt6keychain qtkeychain-qt6
    HINTS
        ${PC_QTKEYCHAIN_LIBDIR}
        ${PC_QTKEYCHAIN_LIBRARY_DIRS}
    PATH_SUFFIXES lib lib64
)

if(PC_QTKEYCHAIN_VERSION)
    set(QTKEYCHAIN_VERSION ${PC_QTKEYCHAIN_VERSION})
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(QtKeychain
    REQUIRED_VARS
        QTKEYCHAIN_LIBRARY
        QTKEYCHAIN_INCLUDE_DIR
    VERSION_VAR
        QTKEYCHAIN_VERSION
)

if(QTKEYCHAIN_FOUND)
    set(QTKEYCHAIN_INCLUDE_DIRS ${QTKEYCHAIN_INCLUDE_DIR})
    set(QTKEYCHAIN_LIBRARIES ${QTKEYCHAIN_LIBRARY})

    if(NOT TARGET QtKeychain::QtKeychain)
        add_library(QtKeychain::QtKeychain UNKNOWN IMPORTED)
        set_target_properties(QtKeychain::QtKeychain PROPERTIES
            IMPORTED_LOCATION "${QTKEYCHAIN_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${QTKEYCHAIN_INCLUDE_DIR}"
        )
    endif()
endif()

mark_as_advanced(QTKEYCHAIN_INCLUDE_DIR QTKEYCHAIN_LIBRARY)
