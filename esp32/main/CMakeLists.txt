idf_component_register(SRCS main.cpp Receiver.cpp AudioOut.cpp Network.cpp
                       INCLUDE_DIRS . ../../plugins/linkreceive ../../plugins/linkshared
                       PRIV_REQUIRES asio console driver esp_driver_i2s esp_driver_gpio esp_driver_usb_serial_jtag esp_eth
                                     esp_netif esp_psram esp_timer esp_wifi nvs_flash)

target_include_directories(${COMPONENT_LIB} PRIVATE ../work/link/include)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_20)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -Wno-multichar)
# 1.3 s of audio at 48 kHz. The plug-in's 10.9 s would not fit.
target_compile_definitions(${COMPONENT_LIB} PRIVATE LINK_ESP_TASK_CORE_ID=0 NIGHTJAR_PLAYOUT_RING=\(1<<16\)
    NIGHTJAR_PLAYOUT_QUEUE=128 NIGHTJAR_PLAYOUT_HOLD=64 NIGHTJAR_SINC_REAL=float)
