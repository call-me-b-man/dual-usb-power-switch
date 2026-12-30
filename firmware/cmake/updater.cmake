# A different TinyUSB configuration is compiled for the HID-only loader.
add_executable(loader boot/loader.c boot/update.c boot/flash.c
    "${BOARD_SRC}" usb/descriptors.c ${USB_CORE}
    platform/ch32v203/interrupts.S platform/ch32v203/memory.c
    vendor/wch/Startup/startup_ch32v20x_D6.S)
set_target_properties(loader PROPERTIES SUFFIX ".elf" LINK_DEPENDS "${LINKER_SCRIPT}")
target_include_directories(loader PRIVATE app)
target_compile_definitions(loader PRIVATE HID_LOADER=1)
target_compile_options(loader PRIVATE -Os -flto -Wall -Wextra -Wno-unused-parameter)
target_link_options(loader PRIVATE -Os -flto -nostdlib -Wl,--defsym=__loader=1,--wrap=SystemInit
    "-T${LINKER_SCRIPT}" -Wl,--gc-sections,--print-memory-usage,-Map=loader.map)
target_link_libraries(loader PRIVATE wch gcc)
find_program(HOST_CC NAMES cc gcc clang NO_CMAKE_FIND_ROOT_PATH)
if(NOT HOST_CC)
    message(FATAL_ERROR "Install a host C compiler for the factory packer (Ubuntu: gcc)")
endif()
add_custom_command(OUTPUT pack-image
    COMMAND "${HOST_CC}" -std=c11 -O2 -Wall -Wextra "${CMAKE_SOURCE_DIR}/boot/pack.c" -o pack-image
    DEPENDS boot/pack.c boot/image.h boot/update.h VERBATIM)
add_custom_command(OUTPUT factory.bin factory.hex application.bin loader.bin
    COMMAND "${OBJCOPY}" -O binary $<TARGET_FILE:loader> loader.bin
    COMMAND "${CMAKE_COMMAND}" -E copy firmware.bin application.bin
    COMMAND ./pack-image loader.bin application.bin factory.bin
    COMMAND "${OBJCOPY}" -I binary -O ihex factory.bin factory.hex
    DEPENDS loader firmware.bin pack-image VERBATIM)
add_custom_target(images ALL DEPENDS factory.bin factory.hex application.bin)
