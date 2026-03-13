# Load the debug and release variables
file(GLOB DATA_FILES "${CMAKE_CURRENT_LIST_DIR}/mgclient-*-data.cmake")

foreach(f ${DATA_FILES})
    include(${f})
endforeach()

# Create the targets for all the components
foreach(_COMPONENT ${mgclient_COMPONENT_NAMES} )
    if(NOT TARGET ${_COMPONENT})
        add_library(${_COMPONENT} INTERFACE IMPORTED)
        message(${mgclient_MESSAGE_MODE} "Conan: Component target declared '${_COMPONENT}'")
    endif()
endforeach()

if(NOT TARGET mgclient::mgclient)
    add_library(mgclient::mgclient INTERFACE IMPORTED)
    message(${mgclient_MESSAGE_MODE} "Conan: Target declared 'mgclient::mgclient'")
endif()
# Load the debug and release library finders
file(GLOB CONFIG_FILES "${CMAKE_CURRENT_LIST_DIR}/mgclient-Target-*.cmake")

foreach(f ${CONFIG_FILES})
    include(${f})
endforeach()