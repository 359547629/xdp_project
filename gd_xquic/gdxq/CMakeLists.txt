cmake_minimum_required (VERSION 2.6)
project(gdxq)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g")

set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS} -O0 -g -ggdb -Wall")
set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS} -O2 -DNDEBUG -g -ggdb -Wall")

aux_source_directory(. GDXQ_SRC)

set(
    ALL_GDXQ_SRC
    ${GDXQ_SRC}
)

MESSAGE(STATUS "gdxq: GD_XDP_PROJECT_PATH = ${GD_XDP_PROJECT_PATH}\n")

set(SSL_LIB_PATH
    ${GD_XDP_PROJECT_PATH}/gd_xquic/xquic/third_party/boringssl/build/ssl/libssl.a
    ${GD_XDP_PROJECT_PATH}/gd_xquic/xquic/third_party/boringssl/build/crypto/libcrypto.a
    )

include_directories(${GD_XDP_INC_PATH}/nd_core)
include_directories(${GD_XDP_INC_PATH})

link_directories(${XQUIC_LIB_PATH})
link_directories(${GD_XDP_LIB_PATH})

add_library(gdxq SHARED ${ALL_GDXQ_SRC})

#target_link_libraries(gdxq pthread gd_xdp xquic "-ldl" -lm)
target_link_libraries(gdxq "-ldl" ${XQUIC_LIB_PATH}/libxquic-static.a  ${SSL_LIB_PATH} -lpthread gd_xdp )

set (LIBRARY_OUTPUT_PATH ${CMAKE_BINARY_DIR}/bin)
