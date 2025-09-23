cmake_minimum_required (VERSION 2.6)
project(gd_xquic)


if(NOT GD_XDP_PROJECT_PATH)
    message(FATAL_ERROR "GD_XDP_PROJECT_PATH undef")
endif()

MESSAGE(STATUS "gd_xquic: GD_XDP_PROJECT_PATH = ${GD_XDP_PROJECT_PATH}\n")

if(NOT XQUIC_LIB_PATH)
    set(XQUIC_LIB_PATH ${GD_XDP_PROJECT_PATH}/gd_xquic/xquic/build)
endif()

if(NOT GD_XDP_LIB_PATH)
    set(GD_XDP_LIB_PATH ${GD_XDP_PROJECT_PATH}/build/bin)
endif()

if(NOT GD_XDP_INC_PATH)
    set(GD_XDP_INC_PATH ${GD_XDP_PROJECT_PATH}/gd_xdp/user)
endif()

if (BUILD_TCP_TEST)
    if (NOT GD_LIBEVENT_INC_PATH)
        set(
            GD_LIBEVENT_INC_PATH 
            ${GD_XDP_PROJECT_PATH}/libevent/include
            ${GD_XDP_PROJECT_PATH}/libevent/build/include
            )
    endif()

    if (NOT GD_LIBEVENT_LIB_PATH)
        set(GD_LIBEVENT_LIB_PATH ${GD_XDP_PROJECT_PATH}/libevent/build/lib)
    endif()
endif()

MESSAGE(STATUS "gd_xquic: GD_LIBEVENT_INC_PATH = ${GD_LIBEVENT_INC_PATH}\n")
MESSAGE(STATUS "gd_xquic: GD_LIBEVENT_LIB_PATH = ${GD_LIBEVENT_LIB_PATH}\n")


add_subdirectory (gdxq)
add_subdirectory (test)


install (FILES ${GD_XDP_LIB_PATH}/libgd_xdp.so DESTINATION ${CMAKE_BINARY_DIR}/bin)
install (FILES ${XQUIC_LIB_PATH}/libxquic.so DESTINATION ${CMAKE_BINARY_DIR}/bin)
install (FILES ${GD_XDP_PROJECT_PATH}/gd_xdp/kern/gd_xdp_kern.o DESTINATION ${CMAKE_BINARY_DIR}/bin)

install (FILES ${GD_XDP_PROJECT_PATH}/gd_xquic/gdxq/gdxq_api.h DESTINATION ${CMAKE_BINARY_DIR}/bin/include)
install (FILES ${GD_XDP_PROJECT_PATH}/gd_xquic/gdxq/gdxq_api_def.h DESTINATION ${CMAKE_BINARY_DIR}/bin/include)

install (DIRECTORY ./test/config DESTINATION ${CMAKE_BINARY_DIR}/bin)



