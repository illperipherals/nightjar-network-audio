# The asio that comes with Ableton Link, with Espressif's port of it to the ESP32
set(asio ${CMAKE_CURRENT_LIST_DIR}/../../work/link/modules/asio-standalone)
set(port ${CMAKE_CURRENT_LIST_DIR}/../../work/esp-protocols/components/asio/port)

idf_component_register(SRCS ${asio}/src/asio.cpp ${port}/src/asio_stub.cpp
                       INCLUDE_DIRS ${port}/include ${asio}/include
                       PRIV_REQUIRES lwip sock_utils)

target_compile_definitions(${COMPONENT_LIB} PUBLIC SA_RESTART=0x01 SA_NOCLDSTOP=0x2 SA_NOCLDWAIT=0x4
    ASIO_DISABLE_SERIAL_PORT ASIO_SEPARATE_COMPILATION ASIO_STANDALONE ASIO_HAS_PTHREADS ASIO_NO_TYPEID
    ASIO_DETAIL_IMPL_POSIX_EVENT_IPP)   # the port has its own posix_event
