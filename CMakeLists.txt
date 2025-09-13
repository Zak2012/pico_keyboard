cmake_minimum_required(VERSION 3.12)

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

get_filename_component(ProjectId ${CMAKE_CURRENT_LIST_DIR} NAME)
string(REPLACE " " "_" ProjectId ${ProjectId})

project(${ProjectId} C CXX ASM)
set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 20)

pico_sdk_init()

add_executable(${PROJECT_NAME}
        Application.c
        usb_descriptors.c
)

# Make sure TinyUSB can find tusb_config.h
target_include_directories(${PROJECT_NAME}  PRIVATE
    .
)


# pull in common dependencies
target_link_libraries(${PROJECT_NAME} 
        pico_stdlib
        pico_stdio_usb
        hardware_pio
        hardware_dma
        pico_unique_id
        tinyusb_device
        tinyusb_board
)


pico_enable_stdio_usb(${PROJECT_NAME} 1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)

pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR}/key.pio)
pico_generate_pio_header(${PROJECT_NAME} ${CMAKE_CURRENT_LIST_DIR}/rgb.pio)
        
# create map/bin/hex file etc.
pico_add_extra_outputs(${PROJECT_NAME})