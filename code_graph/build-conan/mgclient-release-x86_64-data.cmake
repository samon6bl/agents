########### AGGREGATED COMPONENTS AND DEPENDENCIES FOR THE MULTI CONFIG #####################
#############################################################################################

set(mgclient_COMPONENT_NAMES "")
if(DEFINED mgclient_FIND_DEPENDENCY_NAMES)
  list(APPEND mgclient_FIND_DEPENDENCY_NAMES OpenSSL)
  list(REMOVE_DUPLICATES mgclient_FIND_DEPENDENCY_NAMES)
else()
  set(mgclient_FIND_DEPENDENCY_NAMES OpenSSL)
endif()
set(OpenSSL_FIND_MODE "NO_MODULE")

########### VARIABLES #######################################################################
#############################################################################################
set(mgclient_PACKAGE_FOLDER_RELEASE "/home/sam/C_projects/code_graph/.conan2/p/mgcli1c6bc55526db9/p")
set(mgclient_BUILD_MODULES_PATHS_RELEASE )


set(mgclient_INCLUDE_DIRS_RELEASE "${mgclient_PACKAGE_FOLDER_RELEASE}/include")
set(mgclient_RES_DIRS_RELEASE )
set(mgclient_DEFINITIONS_RELEASE )
set(mgclient_SHARED_LINK_FLAGS_RELEASE )
set(mgclient_EXE_LINK_FLAGS_RELEASE )
set(mgclient_OBJECTS_RELEASE )
set(mgclient_COMPILE_DEFINITIONS_RELEASE )
set(mgclient_COMPILE_OPTIONS_C_RELEASE )
set(mgclient_COMPILE_OPTIONS_CXX_RELEASE )
set(mgclient_LIB_DIRS_RELEASE "${mgclient_PACKAGE_FOLDER_RELEASE}/lib")
set(mgclient_BIN_DIRS_RELEASE )
set(mgclient_LIBRARY_TYPE_RELEASE STATIC)
set(mgclient_IS_HOST_WINDOWS_RELEASE 0)
set(mgclient_LIBS_RELEASE mgclient)
set(mgclient_SYSTEM_LIBS_RELEASE )
set(mgclient_FRAMEWORK_DIRS_RELEASE )
set(mgclient_FRAMEWORKS_RELEASE )
set(mgclient_BUILD_DIRS_RELEASE )
set(mgclient_NO_SONAME_MODE_RELEASE FALSE)


# COMPOUND VARIABLES
set(mgclient_COMPILE_OPTIONS_RELEASE
    "$<$<COMPILE_LANGUAGE:CXX>:${mgclient_COMPILE_OPTIONS_CXX_RELEASE}>"
    "$<$<COMPILE_LANGUAGE:C>:${mgclient_COMPILE_OPTIONS_C_RELEASE}>")
set(mgclient_LINKER_FLAGS_RELEASE
    "$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,SHARED_LIBRARY>:${mgclient_SHARED_LINK_FLAGS_RELEASE}>"
    "$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,MODULE_LIBRARY>:${mgclient_SHARED_LINK_FLAGS_RELEASE}>"
    "$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:${mgclient_EXE_LINK_FLAGS_RELEASE}>")


set(mgclient_COMPONENTS_RELEASE )