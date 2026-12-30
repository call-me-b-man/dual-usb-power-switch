cmake_minimum_required(VERSION 3.16)
project(usb_sim C)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(TUSB "${ROOT}/vendor/tinyusb/src")
add_executable(usb-sim usb_sim.c
    "${ROOT}/app/power_protocol.c" "${ROOT}/usb/descriptors.c" "${ROOT}/usb/composite.c"
    "${TUSB}/tusb.c" "${TUSB}/common/tusb_fifo.c" "${TUSB}/device/usbd.c"
    "${TUSB}/class/cdc/cdc_device.c" "${TUSB}/class/hid/hid_device.c")
target_include_directories(usb-sim PRIVATE "${ROOT}/app" "${ROOT}/usb"
    "${ROOT}/boards/ai_v1" "${TUSB}")
target_compile_options(usb-sim PRIVATE -Wall -Wextra -Wno-unused-parameter)

add_executable(update-sim update_sim.c "${ROOT}/boot/update.c")
target_include_directories(update-sim PRIVATE "${ROOT}/boot")
target_compile_options(update-sim PRIVATE -Wall -Wextra)
target_link_libraries(update-sim PRIVATE z)
