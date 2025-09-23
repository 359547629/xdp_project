cmake_minimum_required (VERSION 2.6)
project(gd_xdp_project)

#if(NOT BPF_INC_PATH)
#    set(BPF_INC_PATH /usr/include)
#    set(BPF_INC_PATH /usr/src/linux-source-5.13.0/tools/lib)
#endif()

#if(NOT BPF_LIB_PATH)
#    set(BPF_LIB_PATH /usr/lib/x86_64-linux-gnu)
#    set(BPF_LIB_PATH /usr/src/linux-source-5.13.0/tools/lib/bpf)
#endif()

add_subdirectory (user)
add_subdirectory (test)

install (DIRECTORY ./test/config DESTINATION ${CMAKE_BINARY_DIR}/bin)
install (FILES ./kern/gd_xdp_kern.o DESTINATION ${CMAKE_BINARY_DIR}/bin)

if (BPF_LIB_PATH)
   install (FILES ${BPF_LIB_PATH}/libbpf.so DESTINATION ${CMAKE_BINARY_DIR}/bin)
endif()
