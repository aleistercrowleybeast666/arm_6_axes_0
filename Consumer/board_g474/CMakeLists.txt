include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
# Offline builds may pass FETCHCONTENT_SOURCE_DIR_G4_DEVICE and
# FETCHCONTENT_SOURCE_DIR_G4_HAL pointing at these exact ST releases.
FetchContent_Declare(g4_device
    URL https://codeload.github.com/STMicroelectronics/cmsis-device-g4/zip/refs/tags/v1.2.5
    URL_HASH SHA256=d62c8d66d752b5bdac011e1fd733979ad63afdba1302af5cf2e109c10e8e5377)
FetchContent_Declare(g4_hal
    URL https://codeload.github.com/STMicroelectronics/stm32g4xx-hal-driver/zip/refs/tags/v1.2.6
    URL_HASH SHA256=24b2ee7dae5f0f550229566cfad502a5c6b063975879126d57a3b5a49547c35f)
FetchContent_MakeAvailable(g4_device g4_hal)

add_library(g474_hal STATIC
    ${g4_device_SOURCE_DIR}/Source/Templates/system_stm32g4xx.c
    ${g4_hal_SOURCE_DIR}/Src/stm32g4xx_hal.c
    ${g4_hal_SOURCE_DIR}/Src/stm32g4xx_hal_cortex.c
    ${g4_hal_SOURCE_DIR}/Src/stm32g4xx_hal_fdcan.c
    ${g4_hal_SOURCE_DIR}/Src/stm32g4xx_hal_gpio.c
    ${g4_hal_SOURCE_DIR}/Src/stm32g4xx_hal_pwr_ex.c
    ${g4_hal_SOURCE_DIR}/Src/stm32g4xx_hal_rcc.c)
target_compile_definitions(g474_hal PUBLIC STM32G474xx USE_HAL_DRIVER)
target_include_directories(g474_hal PUBLIC . ${g4_hal_SOURCE_DIR}/Inc ${g4_device_SOURCE_DIR}/Include
    ${PROJECT_SOURCE_DIR}/Drivers/CMSIS/Include)
target_compile_options(g474_hal PRIVATE -ffunction-sections -fdata-sections)

function(consumer_add_g474 target has_j3)
    add_executable(${target}
        ${g4_device_SOURCE_DIR}/Source/Templates/gcc/startup_stm32g474xx.s
        consumer_board.c moteus_bus.c moteus_protocol.c
        ../../BSP/syscall_stubs.c
        ../consumer_link.c ../motion_program.c
        ../../Track/track_format.c ../../Track/track_player.c
        ../../RobotMath/robot_geometry.c ../../RobotMath/robot_limits.c ../../RobotMath/robot_math_types.c
        ../../RobotMotion/robot_trajectory.c)
    target_compile_definitions(${target} PRIVATE MOTEUS_BUS_HAS_J3=${has_j3})
    target_include_directories(${target} PRIVATE .. ../../Track ../../RobotMath ../../RobotMotion ../../App)
    target_link_libraries(${target} PRIVATE g474_hal m)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -ffunction-sections -fdata-sections)
    set(linker_script "${CMAKE_CURRENT_SOURCE_DIR}/stm32g474re.ld")
    set_target_properties(${target} PROPERTIES SUFFIX .elf LINK_DEPENDS "${linker_script}"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    target_link_options(${target} PRIVATE -T${linker_script} --specs=nano.specs --specs=nosys.specs
        -Wl,--gc-sections,-Map=${CMAKE_BINARY_DIR}/${target}.map -Wl,--print-memory-usage)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}> ${CMAKE_BINARY_DIR}/${target}.bin
        COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${target}> ${CMAKE_BINARY_DIR}/${target}.hex)
endfunction()

consumer_add_g474(consumer_g474 1)
consumer_add_g474(consumer_g474_no_j3 0)
set_target_properties(consumer_g474_no_j3 PROPERTIES EXCLUDE_FROM_ALL TRUE)
