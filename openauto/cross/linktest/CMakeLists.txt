# aasdk link test for the unit: cmake -B build -DCMAKE_TOOLCHAIN_FILE=../toolchain.cmake (see ../build-aasdk.sh)
cmake_minimum_required(VERSION 3.16)
project(linktest CXX)
set(CMAKE_CXX_STANDARD 17)
set(B ${CMAKE_CURRENT_LIST_DIR}/../build-aasdk)
set(A ${CMAKE_CURRENT_LIST_DIR}/../../../aasdk)
set(P ${CMAKE_CURRENT_LIST_DIR}/../prefix)
add_executable(linktest linktest.cpp)
target_include_directories(linktest PRIVATE ${A}/include ${B}/protobuf ${B} ${P}/include ${P}/include/libusb-1.0)
target_link_libraries(linktest PRIVATE ${B}/lib/libaasdk.a ${B}/lib/libaap_protobuf.a ${P}/lib/libprotobuf.a
    ${P}/lib/libboost_log_setup.a ${P}/lib/libboost_log.a ${P}/lib/libboost_thread.a ${P}/lib/libboost_filesystem.a
    ${P}/lib/libboost_regex.a ${P}/lib/libboost_date_time.a ${P}/lib/libboost_chrono.a ${P}/lib/libboost_atomic.a
    ${P}/lib/libboost_system.a ${P}/lib/libusb-1.0.a ${P}/lib/libssl.a ${P}/lib/libcrypto.a)
