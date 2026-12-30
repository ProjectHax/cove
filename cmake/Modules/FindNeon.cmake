#[=======================================================================[.rst:
FindNeon
--------

Find the neon WebDAV client library.

Imported Targets
^^^^^^^^^^^^^^^^

This module defines the following :prop_tgt:`IMPORTED` targets:

``Neon::Neon``
  The neon library, if found.

Result Variables
^^^^^^^^^^^^^^^^

This module will set the following variables:

``NEON_FOUND``
  True if neon was found.
``NEON_INCLUDE_DIRS``
  Include directories for neon.
``NEON_LIBRARIES``
  Libraries to link against for neon.
``NEON_VERSION``
  Version of neon.

#]=======================================================================]

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PC_NEON QUIET neon)
endif()

find_path(NEON_INCLUDE_DIR
    NAMES neon/ne_session.h
    HINTS
        ${PC_NEON_INCLUDEDIR}
        ${PC_NEON_INCLUDE_DIRS}
    PATH_SUFFIXES include
)

find_library(NEON_LIBRARY
    NAMES neon libneon
    HINTS
        ${PC_NEON_LIBDIR}
        ${PC_NEON_LIBRARY_DIRS}
    PATH_SUFFIXES lib lib64
)

if(PC_NEON_VERSION)
    set(NEON_VERSION ${PC_NEON_VERSION})
elseif(NEON_INCLUDE_DIR AND EXISTS "${NEON_INCLUDE_DIR}/neon/ne_utils.h")
    file(STRINGS "${NEON_INCLUDE_DIR}/neon/ne_utils.h" _neon_version_str
        REGEX "^#define[\t ]+NE_VERSION_STRING[\t ]+\"[^\"]*\"")
    if(_neon_version_str)
        string(REGEX REPLACE "^#define[\t ]+NE_VERSION_STRING[\t ]+\"([^\"]*)\".*" "\\1"
            NEON_VERSION "${_neon_version_str}")
    endif()
    unset(_neon_version_str)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Neon
    REQUIRED_VARS
        NEON_LIBRARY
        NEON_INCLUDE_DIR
    VERSION_VAR
        NEON_VERSION
)

if(NEON_FOUND)
    set(NEON_INCLUDE_DIRS ${NEON_INCLUDE_DIR})
    set(NEON_LIBRARIES ${NEON_LIBRARY})

    if(NOT TARGET Neon::Neon)
        add_library(Neon::Neon UNKNOWN IMPORTED)
        set_target_properties(Neon::Neon PROPERTIES
            IMPORTED_LOCATION "${NEON_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${NEON_INCLUDE_DIR}"
        )
    endif()
endif()

mark_as_advanced(NEON_INCLUDE_DIR NEON_LIBRARY)
