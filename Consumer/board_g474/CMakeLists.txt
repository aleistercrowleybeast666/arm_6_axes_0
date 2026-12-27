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

# Resident bootloader (0x08000000..0x08007FFF): flash once via SWD, enables offline wireless app updates.
add_executable(consumer_g474_bootloader
    ${g4_device_SOURCE_DIR}/Source/Templates/gcc/startup_stm32g474xx.s
    bootloader_main.c flash_ota.c
    ../../BSP/syscall_stubs.c
    ../../Track/track_format.c
    ../../RobotMath/robot_geometry.c ../../RobotMath/robot_math_types.c)
target_include_directories(consumer_g474_bootloader PRIVATE .. ../../Track ../../RobotMath ../../RobotMotion ../../App)
target_link_libraries(consumer_g474_bootloader PRIVATE g474_hal m)
target_compile_options(consumer_g474_bootloader PRIVATE -Wall -Wextra -Werror -ffunction-sections -fdata-sections)
set(boot_linker_script "${CMAKE_CURRENT_SOURCE_DIR}/stm32g474re_boot.ld")
set_target_properties(consumer_g474_bootloader PROPERTIES SUFFIX .elf LINK_DEPENDS "${boot_linker_script}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_link_options(consumer_g474_bootloader PRIVATE -T${boot_linker_script} --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections,-Map=${CMAKE_BINARY_DIR}/consumer_g474_bootloader.map -Wl,--print-memory-usage)
add_custom_command(TARGET consumer_g474_bootloader POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:consumer_g474_bootloader> ${CMAKE_BINARY_DIR}/consumer_g474_bootloader.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:consumer_g474_bootloader> ${CMAKE_BINARY_DIR}/consumer_g474_bootloader.hex)

function(consumer_add_g474 target permit_mode)
    add_executable(${target}
        ${g4_device_SOURCE_DIR}/Source/Templates/gcc/startup_stm32g474xx.s
        consumer_board.c arm_r9f_bus.c
        unitree_protocol.c rs485_bus.c flash_ota.c
        ../../Drivers/CyberGear/cybergear_protocol.c
        ../../BSP/syscall_stubs.c
        ../consumer_link.c ../motion_program.c
        ../../Track/track_format.c ../../Track/track_player.c
        ../../RobotMath/robot_geometry.c ../../RobotMath/robot_fk.c
        ../../RobotMath/robot_dynamics.c ../../RobotMath/robot_limits.c ../../RobotMath/robot_math_types.c
        ../../RobotMotion/robot_trajectory.c)
    target_compile_definitions(${target} PRIVATE ARM_BUS_PERMIT_MODE=${permit_mode})
    target_include_directories(${target} PRIVATE .. ../../Track ../../RobotMath ../../RobotMotion ../../App
        ../../BSP ../../Drivers/CyberGear)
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

# Default application (0x08008000): Arm-R9F Classic CAN CyberGear + RS-485 GO-M8010-6.
consumer_add_g474(consumer_g474 1)
target_compile_definitions(consumer_g474 PRIVATE ARM_BUS_POINT_HOLD=1)
# Explicit opt-in only. Evaluate the 10% point trajectory velocity on a supported rig.
consumer_add_g474(consumer_g474_velocity 1)
target_compile_definitions(consumer_g474_velocity PRIVATE ARM_BUS_POINT_HOLD=1 ARM_BUS_VELOCITY_FF=1)
set_target_properties(consumer_g474_velocity PROPERTIES EXCLUDE_FROM_ALL TRUE)
# Read-only bringup application (0x08008000): polls all 6 motors without actuation.
consumer_add_g474(consumer_g474_no_j3 0)
set_target_properties(consumer_g474_no_j3 PROPERTIES EXCLUDE_FROM_ALL TRUE)

# Safe full-pin solder-bridge diagnostic application (0x08008000): flashable wirelessly via OTA.
add_executable(consumer_g474_pindiag
    ${g4_device_SOURCE_DIR}/Source/Templates/gcc/startup_stm32g474xx.s
    pindiag_main.c flash_ota.c
    ../../BSP/syscall_stubs.c
    ../../Track/track_format.c
    ../../RobotMath/robot_geometry.c ../../RobotMath/robot_math_types.c)
target_include_directories(consumer_g474_pindiag PRIVATE .. ../../Track ../../RobotMath ../../RobotMotion ../../App)
target_link_libraries(consumer_g474_pindiag PRIVATE g474_hal m)
target_compile_options(consumer_g474_pindiag PRIVATE -Wall -Wextra -Werror -ffunction-sections -fdata-sections)
set(pindiag_linker_script "${CMAKE_CURRENT_SOURCE_DIR}/stm32g474re.ld")
set_target_properties(consumer_g474_pindiag PROPERTIES SUFFIX .elf LINK_DEPENDS "${pindiag_linker_script}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}" EXCLUDE_FROM_ALL TRUE)
target_link_options(consumer_g474_pindiag PRIVATE -T${pindiag_linker_script} --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections,-Map=${CMAKE_BINARY_DIR}/consumer_g474_pindiag.map -Wl,--print-memory-usage)
add_custom_command(TARGET consumer_g474_pindiag POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:consumer_g474_pindiag> ${CMAKE_BINARY_DIR}/consumer_g474_pindiag.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:consumer_g474_pindiag> ${CMAKE_BINARY_DIR}/consumer_g474_pindiag.hex)

# Stage-1 strictly read-only dual-bus motor scanner (CAN CyberGear + RS-485 GO-M8010-6).
add_executable(consumer_g474_motor_scan
    ${g4_device_SOURCE_DIR}/Source/Templates/gcc/startup_stm32g474xx.s
    motor_scan_main.c unitree_protocol.c flash_ota.c
    ../../BSP/syscall_stubs.c
    ../../Track/track_format.c
    ../../RobotMath/robot_geometry.c ../../RobotMath/robot_math_types.c)
target_include_directories(consumer_g474_motor_scan PRIVATE .. ../../Track ../../RobotMath ../../RobotMotion ../../App)
target_link_libraries(consumer_g474_motor_scan PRIVATE g474_hal m)
target_compile_options(consumer_g474_motor_scan PRIVATE -Wall -Wextra -Werror -ffunction-sections -fdata-sections)
set(mscan_linker_script "${CMAKE_CURRENT_SOURCE_DIR}/stm32g474re.ld")
set_target_properties(consumer_g474_motor_scan PROPERTIES SUFFIX .elf LINK_DEPENDS "${mscan_linker_script}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}" EXCLUDE_FROM_ALL TRUE)
target_link_options(consumer_g474_motor_scan PRIVATE -T${mscan_linker_script} --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections,-Map=${CMAKE_BINARY_DIR}/consumer_g474_motor_scan.map -Wl,--print-memory-usage)
add_custom_command(TARGET consumer_g474_motor_scan POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:consumer_g474_motor_scan> ${CMAKE_BINARY_DIR}/consumer_g474_motor_scan.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:consumer_g474_motor_scan> ${CMAKE_BINARY_DIR}/consumer_g474_motor_scan.hex)

# 1 kHz real-time identification & PID tuning bench for Unitree GO-M8010-6.
add_executable(consumer_g474_unitree_bench
    ${g4_device_SOURCE_DIR}/Source/Templates/gcc/startup_stm32g474xx.s
    unitree_bench_main.c unitree_protocol.c flash_ota.c
    ../../BSP/syscall_stubs.c
    ../../Track/track_format.c
    ../../RobotMath/robot_geometry.c ../../RobotMath/robot_math_types.c)
target_include_directories(consumer_g474_unitree_bench PRIVATE .. ../../Track ../../RobotMath ../../RobotMotion ../../App)
target_link_libraries(consumer_g474_unitree_bench PRIVATE g474_hal m)
target_compile_options(consumer_g474_unitree_bench PRIVATE -Wall -Wextra -Werror -ffunction-sections -fdata-sections)
set(ubench_linker_script "${CMAKE_CURRENT_SOURCE_DIR}/stm32g474re.ld")
set_target_properties(consumer_g474_unitree_bench PROPERTIES SUFFIX .elf LINK_DEPENDS "${ubench_linker_script}"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}" EXCLUDE_FROM_ALL TRUE)
target_link_options(consumer_g474_unitree_bench PRIVATE -T${ubench_linker_script} --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections,-Map=${CMAKE_BINARY_DIR}/consumer_g474_unitree_bench.map -Wl,--print-memory-usage)
add_custom_command(TARGET consumer_g474_unitree_bench POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:consumer_g474_unitree_bench> ${CMAKE_BINARY_DIR}/consumer_g474_unitree_bench.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:consumer_g474_unitree_bench> ${CMAKE_BINARY_DIR}/consumer_g474_unitree_bench.hex)
