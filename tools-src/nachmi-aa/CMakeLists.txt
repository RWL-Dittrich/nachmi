# nachmi-aa for the unit: sh build.sh (cross-builds with openauto/cross/toolchain.cmake against openauto/cross's aasdk)
cmake_minimum_required(VERSION 3.16)
project(nachmi_aa C CXX)
set(CMAKE_CXX_STANDARD 17)
set(X ${CMAKE_CURRENT_LIST_DIR}/../../openauto/cross)
set(A ${CMAKE_CURRENT_LIST_DIR}/../../aasdk)
set(B ${X}/build-aasdk)
set(P ${X}/prefix)
file(GLOB_RECURSE OPENAUTO_SOURCES ${CMAKE_CURRENT_LIST_DIR}/openauto/src/*.cpp)
# libimxvpuapi (VPU decoding, our fork in libimxvpuapi/, a submodule) built in, decoder only, against the unit's libvpu
# as vpu-abi/ declares it (our own declarations, not NXP's headers)
set(V ${CMAKE_CURRENT_LIST_DIR}/../../libimxvpuapi)
add_executable(nachmi-aa src/main.cpp src/VideoDisplay.cpp src/MediaStatus.cpp src/NavStatus.cpp src/ClusterVideo.cpp src/ClusterPipe.cpp src/UsbHub.cpp ${OPENAUTO_SOURCES} ${V}/imxvpuapi/imxvpuapi.c
    ${V}/imxvpuapi/imxvpuapi_parse_jpeg.c ${V}/imxvpuapi/imxvpuapi_vpulib.c)
target_compile_definitions(nachmi-aa PRIVATE IMXVPUAPI_NO_ENCODER)
# compat first: our QRect and Configuration stand-ins
target_include_directories(nachmi-aa PRIVATE compat compat/khronos vpu/include ${V} vpu-abi openauto/include ${A}/include ${A}/include/aasdk ${B}/protobuf ${B}
    ${P}/include ${P}/include/libusb-1.0)
target_link_libraries(nachmi-aa PRIVATE ${B}/lib/libaasdk.a ${B}/lib/libaap_protobuf.a ${P}/lib/libprotobuf.a
    ${P}/lib/libboost_log_setup.a ${P}/lib/libboost_log.a ${P}/lib/libboost_thread.a ${P}/lib/libboost_filesystem.a
    ${P}/lib/libboost_regex.a ${P}/lib/libboost_date_time.a ${P}/lib/libboost_chrono.a ${P}/lib/libboost_atomic.a
    ${P}/lib/libboost_system.a ${P}/lib/libusb-1.0.a ${P}/lib/libssl.a ${P}/lib/libcrypto.a
    # the unit's (plain C; stubs in the open sysroot): VPU, Vivante EGL (with wl_egl_*) and GLES2, Wayland, ALSA
    # (the IVI protocols: tools-src/wl-ivi)
    -l:libvpu.so.4 -l:libEGL.so.1 -l:libGLESv2.so.2 -l:libwayland-client.so.0 -l:libasound.so.2)
set_source_files_properties(${V}/imxvpuapi/imxvpuapi.c ${V}/imxvpuapi/imxvpuapi_parse_jpeg.c
    ${V}/imxvpuapi/imxvpuapi_vpulib.c PROPERTIES COMPILE_OPTIONS "-std=gnu99;-UNDEBUG")  # keep its asserts (index checks)
