# SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
# SPDX-License-Identifier: GPL-3.0-or-later

# SPDX-License-Identifier: GPL-2.0-or-later

# generate git/build information
include(GetSCMRev)

function(get_timestamp _var)
    string(TIMESTAMP timestamp UTC)
    set(${_var} "${timestamp}" PARENT_SCOPE)
endfunction()

get_timestamp(BUILD_DATE)

if ("${VESHIRU_BUILD_TAG}" STREQUAL "" AND GIT_TAG MATCHES "^(build-[0-9]+|v[0-9]+\\.[0-9]+\\.[0-9]+)$")
    set(VESHIRU_BUILD_TAG "${GIT_TAG}")
endif()

if (VESHIRU_BUILD_TAG MATCHES "^(build-[0-9]+|v[0-9]+\\.[0-9]+\\.[0-9]+)$")
    set(BUILD_VERSION "${VESHIRU_BUILD_TAG}")
    set(IS_DEV_BUILD false)
elseif (DEFINED GIT_RELEASE)
    set(BUILD_VERSION "${GIT_TAG}")
    set(GIT_REFSPEC "${GIT_RELEASE}")
    set(IS_DEV_BUILD false)
else()
    string(SUBSTRING ${GIT_COMMIT} 0 10 BUILD_VERSION)
    set(BUILD_VERSION "${BUILD_VERSION}-${GIT_REFSPEC}")
    set(IS_DEV_BUILD true)
endif()

if (NIGHTLY_BUILD)
    set(IS_NIGHTLY_BUILD true)
else()
    set(IS_NIGHTLY_BUILD false)
endif()

set(GIT_DESC ${BUILD_VERSION})

# Generate cpp with Git revision from template

set(BUILD_AUTO_UPDATE_STABLE_REPO "2archiver/Veshiru")
set(BUILD_AUTO_UPDATE_STABLE_API "api.github.com")
set(BUILD_AUTO_UPDATE_API_PATH "/repos/2archiver/Veshiru/releases?per_page=100")
set(BUILD_AUTO_UPDATE_WEBSITE "https://github.com")
set(BUILD_AUTO_UPDATE_REPO "2archiver/Veshiru")
if (NIGHTLY_BUILD)
    set(REPO_NAME "Veshiru Nightly")
else()
    set(REPO_NAME "Veshiru")
endif()

# A build that uses a PGO profile names itself veshiru-pgo, so the window title and the About
# dialog show which of the two release builds is running. AUTO reads it from the release platform,
# from VESHIRU_PGO_USE, or from -fprofile-use in the compiler flags; CI passes ON for the profile
# build.
set(IS_PGO_BUILD false)
if (VESHIRU_PGO_BUILD STREQUAL "AUTO" OR VESHIRU_PGO_BUILD STREQUAL "")
    set(_veshiru_profile_flags
        "${CMAKE_C_FLAGS} ${CMAKE_CXX_FLAGS} ${CMAKE_C_FLAGS_RELEASE} ${CMAKE_CXX_FLAGS_RELEASE} ${CMAKE_C_FLAGS_RELWITHDEBINFO} ${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
    if (VESHIRU_BUILD_PLATFORM MATCHES "-pgo$" OR _veshiru_profile_flags MATCHES "-fprofile-use"
        OR VESHIRU_PGO_USE)
        set(IS_PGO_BUILD true)
    endif()
elseif (VESHIRU_PGO_BUILD)
    set(IS_PGO_BUILD true)
endif()

if (IS_PGO_BUILD)
    set(REPO_NAME "veshiru-pgo")
endif()

set(BUILD_ID ${GIT_REFSPEC})
set(BUILD_FULLNAME "${REPO_NAME} ${BUILD_VERSION} ")
set(CXX_COMPILER "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")

configure_file(scm_rev.cpp.in scm_rev.cpp @ONLY)
