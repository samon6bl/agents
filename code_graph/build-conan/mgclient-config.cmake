########## MACROS ###########################################################################
#############################################################################################

# Requires CMake > 3.15
if(${CMAKE_VERSION} VERSION_LESS "3.15")
    message(FATAL_ERROR "The 'CMakeDeps' generator only works with CMake >= 3.15")
endif()

if(mgclient_FIND_QUIETLY)
    set(mgclient_MESSAGE_MODE VERBOSE)
else()
    set(mgclient_MESSAGE_MODE STATUS)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/cmakedeps_macros.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/mgclientTargets.cmake)
include(CMakeFindDependencyMacro)

check_build_type_defined()

foreach(_DEPENDENCY ${mgclient_FIND_DEPENDENCY_NAMES} )
    # Check that we have not already called a find_package with the transitive dependency
    if(NOT ${_DEPENDENCY}_FOUND)
        find_dependency(${_DEPENDENCY} REQUIRED ${${_DEPENDENCY}_FIND_MODE})
    endif()
endforeach()

set(mgclient_VERSION_STRING "1.5.0")
set(mgclient_INCLUDE_DIRS ${mgclient_INCLUDE_DIRS_RELEASE} )
set(mgclient_INCLUDE_DIR ${mgclient_INCLUDE_DIRS_RELEASE} )
set(mgclient_LIBRARIES ${mgclient_LIBRARIES_RELEASE} )
set(mgclient_DEFINITIONS ${mgclient_DEFINITIONS_RELEASE} )


# Definition of extra CMake variables from cmake_extra_variables


# Only the last installed configuration BUILD_MODULES are included to avoid the collision
foreach(_BUILD_MODULE ${mgclient_BUILD_MODULES_PATHS_RELEASE} )
    message(${mgclient_MESSAGE_MODE} "Conan: Including build module from '${_BUILD_MODULE}'")
    include(${_BUILD_MODULE})
endforeach()


