cmake_minimum_required(VERSION 3.16)
if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/riscv-gcc.cmake")
endif()
project(ch32v203f6p6 LANGUAGES C ASM)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE MinSizeRel CACHE STRING "Build type" FORCE)
endif()

set(BOARD ai_v1 CACHE STRING "Directory under boards/")
set(BOARD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/boards/${BOARD}")
set(MCU_DIR "${CMAKE_CURRENT_SOURCE_DIR}/platform/ch32v203")
set(WCH "${CMAKE_CURRENT_SOURCE_DIR}/vendor/wch")
set(TUSB "${CMAKE_CURRENT_SOURCE_DIR}/vendor/tinyusb/src")
option(USB_HSE "Use an external 8 MHz crystal on a generic board" OFF)
if(BOARD STREQUAL "ai_v1")
    set(USB_HSE ON)
    set(HID_UPDATER ON)
endif()
set(LINKER_SCRIPT "${MCU_DIR}/ch32v203f6p6.ld")
set(BOARD_SRC "${CMAKE_CURRENT_SOURCE_DIR}/boards/board.c")
if(EXISTS "${BOARD_DIR}/board.c")
    set(BOARD_SRC "${BOARD_DIR}/board.c")
endif()
if(NOT EXISTS "${BOARD_DIR}/board_config.h")
    message(FATAL_ERROR "Unknown board '${BOARD}': missing boards/${BOARD}/board_config.h")
endif()

# Keep the linker on rv32imac for libgcc multilib selection. New assemblers
# require an explicit Zicsr extension; older ones include it in the base ISA.
execute_process(COMMAND "${CMAKE_C_COMPILER}" -march=rv32imac_zicsr -mabi=ilp32
                -x assembler -c "${WCH}/Startup/startup_ch32v20x_D6.S"
                -o "${CMAKE_CURRENT_BINARY_DIR}/csr-probe.o"
                RESULT_VARIABLE CSR_RESULT ERROR_QUIET)
if(CSR_RESULT EQUAL 0)
    add_compile_options(-march=rv32imac_zicsr)
endif()
add_compile_options(-ffreestanding -ffunction-sections -fdata-sections -g)
add_compile_options($<$<CONFIG:Debug>:-Og> $<$<CONFIG:Release>:-Os>)
add_compile_definitions(CH32V20x_D6)
include_directories("${MCU_DIR}" "${WCH}/Core" "${WCH}/System" "${WCH}/Peripheral/inc")
include_directories(usb "${BOARD_DIR}")
include_directories(SYSTEM "${TUSB}")
# Ubuntu focal's bare-metal GCC ships compiler headers but no libc headers.
if(EXISTS "/usr/include/newlib/string.h")
    add_compile_options(-idirafter /usr/include/newlib)
endif()

add_library(wch STATIC
    vendor/wch/Core/core_riscv.c
    vendor/wch/System/system_ch32v20x.c
    vendor/wch/Peripheral/src/ch32v20x_gpio.c
    vendor/wch/Peripheral/src/ch32v20x_rcc.c
    vendor/wch/Peripheral/src/ch32v20x_usart.c)
if(USB_HSE)
    target_compile_definitions(wch PRIVATE SYSCLK_FREQ_48MHz_HSE=48000000)
else()
    target_compile_definitions(wch PRIVATE SYSCLK_FREQ_48MHz_HSI=48000000)
endif()
set(USB_CORE
    "${TUSB}/tusb.c"
    "${TUSB}/common/tusb_fifo.c"
    "${TUSB}/device/usbd.c"
    "${TUSB}/class/hid/hid_device.c"
    "${TUSB}/portable/st/stm32_fsdev/fsdev_common.c"
    "${TUSB}/portable/st/stm32_fsdev/dcd_stm32_fsdev.c")
add_library(tinyusb OBJECT ${USB_CORE} "${TUSB}/class/cdc/cdc_device.c")
# The unoptimized stack alone exceeds F6 flash; keep symbols in debug builds.
target_compile_options(tinyusb PRIVATE -Os)
add_executable(firmware
    app/main.c
    app/power_protocol.c
    usb/descriptors.c
    usb/composite.c
    platform/ch32v203/interrupts.S
    platform/ch32v203/memory.c
    "${BOARD_SRC}"
    vendor/wch/Startup/startup_ch32v20x_D6.S)
set_target_properties(firmware PROPERTIES SUFFIX ".elf" LINK_DEPENDS "${LINKER_SCRIPT}")
target_include_directories(firmware PRIVATE app "${BOARD_DIR}")
target_compile_features(firmware PRIVATE c_std_11)
target_compile_options(firmware PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra>)
target_link_options(firmware PRIVATE -nostdlib "-T${LINKER_SCRIPT}"
    -Wl,--gc-sections,--print-memory-usage,-Map=firmware.map)
target_link_libraries(firmware PRIVATE tinyusb wch gcc)

if(HID_UPDATER)
    target_link_options(firmware PRIVATE -Wl,--defsym=__app_slot=1)
    target_sources(firmware PRIVATE boot/request.c)
    target_compile_options(firmware PRIVATE -Os)
endif()
get_filename_component(TOOL_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
get_filename_component(GCC_NAME "${CMAKE_C_COMPILER}" NAME)
string(REGEX REPLACE "gcc(\\.exe)?$" "" PREFIX "${GCC_NAME}")
find_program(OBJCOPY "${PREFIX}objcopy" HINTS "${TOOL_DIR}")
find_program(SIZE_TOOL "${PREFIX}size" HINTS "${TOOL_DIR}")
if(NOT OBJCOPY OR NOT SIZE_TOOL)
    message(FATAL_ERROR "Install matching RISC-V binutils (objcopy, size)")
endif()
add_custom_command(OUTPUT firmware.bin firmware.hex
    COMMAND "${OBJCOPY}" -O binary $<TARGET_FILE:firmware> firmware.bin
    COMMAND "${OBJCOPY}" -O ihex $<TARGET_FILE:firmware> firmware.hex
    COMMAND "${SIZE_TOOL}" $<TARGET_FILE:firmware>
    DEPENDS firmware VERBATIM)
if(HID_UPDATER)
    include(cmake/updater.cmake)
else()
    add_custom_target(images ALL DEPENDS firmware.bin firmware.hex)
endif()
message(STATUS "CH32V203F6P6 board: ${BOARD}, compiler: ${CMAKE_C_COMPILER}")
