# Avoid multiple calls to find_package to append duplicated properties to the targets
include_guard()########### VARIABLES #######################################################################
#############################################################################################
set(mgclient_FRAMEWORKS_FOUND_RELEASE "") # Will be filled later
conan_find_apple_frameworks(mgclient_FRAMEWORKS_FOUND_RELEASE "${mgclient_FRAMEWORKS_RELEASE}" "${mgclient_FRAMEWORK_DIRS_RELEASE}")

set(mgclient_LIBRARIES_TARGETS "") # Will be filled later


######## Create an interface target to contain all the dependencies (frameworks, system and conan deps)
if(NOT TARGET mgclient_DEPS_TARGET)
    add_library(mgclient_DEPS_TARGET INTERFACE IMPORTED)
endif()

set_property(TARGET mgclient_DEPS_TARGET
             APPEND PROPERTY INTERFACE_LINK_LIBRARIES
             $<$<CONFIG:Release>:${mgclient_FRAMEWORKS_FOUND_RELEASE}>
             $<$<CONFIG:Release>:${mgclient_SYSTEM_LIBS_RELEASE}>
             $<$<CONFIG:Release>:openssl::openssl>)

####### Find the libraries declared in cpp_info.libs, create an IMPORTED target for each one and link the
####### mgclient_DEPS_TARGET to all of them
conan_package_library_targets("${mgclient_LIBS_RELEASE}"    # libraries
                              "${mgclient_LIB_DIRS_RELEASE}" # package_libdir
                              "${mgclient_BIN_DIRS_RELEASE}" # package_bindir
                              "${mgclient_LIBRARY_TYPE_RELEASE}"
                              "${mgclient_IS_HOST_WINDOWS_RELEASE}"
                              mgclient_DEPS_TARGET
                              mgclient_LIBRARIES_TARGETS  # out_libraries_targets
                              "_RELEASE"
                              "mgclient"    # package_name
                              "${mgclient_NO_SONAME_MODE_RELEASE}")  # soname

# FIXME: What is the result of this for multi-config? All configs adding themselves to path?
set(CMAKE_MODULE_PATH ${mgclient_BUILD_DIRS_RELEASE} ${CMAKE_MODULE_PATH})

########## GLOBAL TARGET PROPERTIES Release ########################################
    set_property(TARGET mgclient::mgclient
                 APPEND PROPERTY INTERFACE_LINK_LIBRARIES
                 $<$<CONFIG:Release>:${mgclient_OBJECTS_RELEASE}>
                 $<$<CONFIG:Release>:${mgclient_LIBRARIES_TARGETS}>
                 )

    if("${mgclient_LIBS_RELEASE}" STREQUAL "")
        # If the package is not declaring any "cpp_info.libs" the package deps, system libs,
        # frameworks etc are not linked to the imported targets and we need to do it to the
        # global target
        set_property(TARGET mgclient::mgclient
                     APPEND PROPERTY INTERFACE_LINK_LIBRARIES
                     mgclient_DEPS_TARGET)
    endif()

    set_property(TARGET mgclient::mgclient
                 APPEND PROPERTY INTERFACE_LINK_OPTIONS
                 $<$<CONFIG:Release>:${mgclient_LINKER_FLAGS_RELEASE}>)
    set_property(TARGET mgclient::mgclient
                 APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES
                 $<$<CONFIG:Release>:${mgclient_INCLUDE_DIRS_RELEASE}>)
    # Necessary to find LINK shared libraries in Linux
    set_property(TARGET mgclient::mgclient
                 APPEND PROPERTY INTERFACE_LINK_DIRECTORIES
                 $<$<CONFIG:Release>:${mgclient_LIB_DIRS_RELEASE}>)
    set_property(TARGET mgclient::mgclient
                 APPEND PROPERTY INTERFACE_COMPILE_DEFINITIONS
                 $<$<CONFIG:Release>:${mgclient_COMPILE_DEFINITIONS_RELEASE}>)
    set_property(TARGET mgclient::mgclient
                 APPEND PROPERTY INTERFACE_COMPILE_OPTIONS
                 $<$<CONFIG:Release>:${mgclient_COMPILE_OPTIONS_RELEASE}>)

########## For the modules (FindXXX)
set(mgclient_LIBRARIES_RELEASE mgclient::mgclient)
