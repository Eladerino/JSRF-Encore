# The embedded shader header must be the one shaders/build.sh made from
# these GLSL sources. A GLSL edit without a regen once shipped a stale
# binary for months (u_wide dead on two vertex paths); this fails the
# configure instead. NV2A_DK_DIR is src/nv2a_dk.
if(NOT DEFINED NV2A_DK_DIR)
    set(NV2A_DK_DIR ${CMAKE_CURRENT_LIST_DIR}/..)
endif()
file(STRINGS ${NV2A_DK_DIR}/shaders/nv2a_dk_shaders.stamp _ws_stamp)
foreach(_line IN LISTS _ws_stamp)
    if(_line STREQUAL "" OR _line MATCHES "^#")
        continue()
    endif()
    string(REGEX MATCH "^([0-9a-f]+)  (.+)$" _m "${_line}")
    if(NOT _m)
        message(FATAL_ERROR "nv2a_dk_shaders.stamp: bad line '${_line}'")
    endif()
    file(SHA256 ${NV2A_DK_DIR}/${CMAKE_MATCH_2} _h)
    if(NOT _h STREQUAL CMAKE_MATCH_1)
        message(FATAL_ERROR
            "shader drift: ${CMAKE_MATCH_2} does not match nv2a_dk_shaders.stamp. "
            "Run src/nv2a_dk/shaders/build.sh to regenerate the header and stamp.")
    endif()
endforeach()
message(STATUS "embedded shaders: header matches GLSL stamp")
