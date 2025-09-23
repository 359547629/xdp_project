cmake_minimum_required (VERSION 2.6)
project(gdxq_test)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g")

set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS} -O0 -ggdb -Wall")
set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS} -O2 -DNDEBUG -Wall")

aux_source_directory(${GD_XDP_INC_PATH}/nd_core ND_CORE_SRC)

set(
    COMMON_SOURCES
    "my_tools.c"
    ${ND_CORE_SRC}
)

if (WIN32)
	set(COMMON_SOURCES ${COMMON_SOURCES} getopt.c)
	MESSAGE( STATUS "COMMON_SOURCES = ${COMMON_SOURCES}\n")
endif()

include_directories(${GD_XDP_INC_PATH})

link_directories(${GD_XDP_LIB_PATH})
link_directories(${XQUIC_LIB_PATH})
link_directories(${GD_XDP_PROJECT_PATH}/gd_xquic/build/bin)



if (BUILD_TCP_TEST)
    include_directories(${GD_LIBEVENT_INC_PATH})
    link_directories(${GD_LIBEVENT_LIB_PATH})

    add_executable(test_tcp_c test_tcp_c.c ${COMMON_SOURCES})
    add_executable(test_tcp_s test_tcp_s.c ${COMMON_SOURCES})
    add_executable(test_mysql_tp_s test_mysql_tp_s.c mysql_tp.c ${COMMON_SOURCES})
endif()

if (0)
    add_executable(test_gdxq_c test_gdxq_c.c my_gdxq_framework.c ${COMMON_SOURCES})
    add_executable(test_gdxq_s test_gdxq_s.c my_gdxq_framework.c ${COMMON_SOURCES})
    add_executable(test_rand_gen test_rand_gen.c)

    target_link_libraries(test_gdxq_c pthread gdxq "-ldl" -lm)
    target_link_libraries(test_gdxq_s pthread gdxq "-ldl" -lm)
endif()

add_executable(test_gdxq_mt_c test_gdxq_mt_c.c ${COMMON_SOURCES})
add_executable(test_gdxq_mt_s test_gdxq_mt_s.c ${COMMON_SOURCES})

#target_link_libraries(test_gdxq_mt_c pthread gdxq "-ldl" -lm)
#target_link_libraries(test_gdxq_mt_s pthread gdxq "-ldl" -lm)

target_link_libraries(test_gdxq_mt_c -lpthread "-ldl" ${GD_XDP_PROJECT_PATH}/gd_xquic/build/bin/libgdxq.so "-ldl" -lm)
target_link_libraries(test_gdxq_mt_s -lpthread "-ldl" ${GD_XDP_PROJECT_PATH}/gd_xquic/build/bin/libgdxq.so "-ldl" -lm)


if (BUILD_TCP_TEST)
    target_link_libraries(test_tcp_c pthread event event_pthreads)
    target_link_libraries(test_tcp_s pthread event event_pthreads)
    target_link_libraries(test_mysql_tp_s pthread event event_pthreads)
endif()

set (EXECUTABLE_OUTPUT_PATH ${CMAKE_BINARY_DIR}/bin)
