cmake_minimum_required (VERSION 2.6)
project(test)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g")

set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS} -O0 -ggdb -Wall")
set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS} -O2 -DNDEBUG -Wall")

set(
    COMMON_SOURCES
    "my_tools.c"
)

if (WIN32)
	set(COMMON_SOURCES ${COMMON_SOURCES} getopt.c)
	MESSAGE( STATUS "COMMON_SOURCES = ${COMMON_SOURCES}\n")
endif()

include_directories(../user/nd_core)

if (BPF_INC_PATH)
   include_directories(${BPF_INC_PATH})
   MESSAGE( STATUS "test: BPF_INC_PATH = ${BPF_INC_PATH}\n")
endif()

if (BPF_LIB_PATH)
   link_directories(${BPF_LIB_PATH})
   MESSAGE( STATUS "test: BPF_LIB_PATH = ${BPF_LIB_PATH}\n")
endif()

add_executable(test_xdp_c test_xdp_c.c my_xdp_framework.c ${COMMON_SOURCES})
add_executable(test_xdp_s test_xdp_s.c my_xdp_framework.c ${COMMON_SOURCES})
add_executable(test_udp_c test_udp_c.c ${COMMON_SOURCES})
add_executable(test_udp_s test_udp_s.c ${COMMON_SOURCES})

target_link_libraries(test_xdp_c pthread gd_xdp)
target_link_libraries(test_xdp_s pthread gd_xdp)
target_link_libraries(test_udp_c pthread gd_xdp)
target_link_libraries(test_udp_s pthread gd_xdp)
#target_link_libraries(gd_xdp pthread libbpf "-ldl" -lm)

set (EXECUTABLE_OUTPUT_PATH ${CMAKE_BINARY_DIR}/bin)
