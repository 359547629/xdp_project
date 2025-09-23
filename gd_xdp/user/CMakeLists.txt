cmake_minimum_required (VERSION 2.6)
project(gd_xdp)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g")

set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS} -O0 -g -ggdb -Wall")
set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS} -O2 -DNDEBUG -g -ggdb -Wall")

aux_source_directory(./nd_core ND_CORE_SRC)
aux_source_directory(. XDP_SRC)

set(
    ALL_XDP_SRC
    ${ND_CORE_SRC}
    ${XDP_SRC}
)

set(LIBBPF_DIR ${BPF_PATH})

include_directories(./nd_core)
include_directories(./common)

if (BPF_INC_PATH)
   include_directories(${BPF_INC_PATH})
   MESSAGE( STATUS "user: BPF_INC_PATH = ${BPF_INC_PATH}\n")
endif()

if (BPF_LIB_PATH)
   link_directories(${BPF_LIB_PATH})
   MESSAGE( STATUS "user: BPF_LIB_PATH = ${BPF_LIB_PATH}\n")
endif()


add_library(gd_xdp SHARED ${ALL_XDP_SRC})

MESSAGE( STATUS "user---: OBJECT_LIBBPF = ${OBJECT_LIBBPF}\n")

if (OBJECT_LIBBPF)
    MESSAGE( STATUS "user: OBJECT_LIBBPF = ${OBJECT_LIBBPF}\n")
    target_link_libraries(gd_xdp pthread ${OBJECT_LIBBPF} "-ldl" -lm)
else()
    target_link_libraries(gd_xdp pthread bpf)
endif()


set (LIBRARY_OUTPUT_PATH ${CMAKE_BINARY_DIR}/bin)
