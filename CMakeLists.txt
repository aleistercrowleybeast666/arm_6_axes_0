cmake_minimum_required(VERSION 3.20)
project(arm_6_axes_0 VERSION 0.0.2 LANGUAGES C ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(ARM_NO_MOTOR_BRINGUP "UI/storage bringup without CAN or actuation" OFF)
option(ARM_BUILD_FIRMWARE "Build STM32F407 target" OFF)
option(ARM_ENABLE_DGUS_HMI "Enable candidate USART1 DGUSII adapter (wiring confirmation required)" OFF)
option(ARM_DGUS_CRC "Use DGUSII CRC16; screen CFG 0x05.7 must match" ON)
set(APP_DIRS RobotMath RobotMotion Teach Task Motor Safety App BSP Drivers/CyberGear Track Storage Sensors UI Debug Motor/Backends)
set(PORTABLE_SOURCES
    RobotMath/robot_math_types.c RobotMath/robot_geometry.c RobotMath/robot_fk.c
    RobotMath/robot_jacobian.c RobotMath/robot_ik.c RobotMath/robot_limits.c
    RobotMotion/robot_trajectory.c Teach/teach_recorder.c Teach/teach_player.c Task/recipe.c
    Motor/robot_joint_map.c Motor/motor_manager.c Safety/robot_state_machine.c App/robot_control.c
    Drivers/CyberGear/cybergear_protocol.c Drivers/CyberGear/cybergear_motor.c)
file(GLOB BUSINESS_SOURCES CONFIGURE_DEPENDS Track/*.c Sensors/*.c UI/*.c Debug/debug_cli.c)
list(APPEND PORTABLE_SOURCES ${BUSINESS_SOURCES} Motor/Backends/cybergear_backend.c
    App/command_manager.c App/startup_manager.c App/operation_manager.c Storage/storage_service.c
    Task/factory_recipes.c Sensors/Backends/hx711_decode.c Safety/soft_stop.c BSP/text_format.c)
add_library(robot_core STATIC ${PORTABLE_SOURCES})
target_include_directories(robot_core PUBLIC ${APP_DIRS})
target_compile_definitions(robot_core PUBLIC ARM_NO_MOTOR_BRINGUP=$<BOOL:${ARM_NO_MOTOR_BRINGUP}>
    ARM_ENABLE_DGUS_HMI=$<BOOL:${ARM_ENABLE_DGUS_HMI}>
    ARM_DGUS_CRC=$<BOOL:${ARM_DGUS_CRC}>)
target_compile_options(robot_core PRIVATE -Wall -Wextra -Werror -Wdouble-promotion -ffunction-sections -fdata-sections)
if(ARM_BUILD_FIRMWARE)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_custom_target(version_metadata
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/version_header.py
        BYPRODUCTS ${CMAKE_SOURCE_DIR}/build/generated/version_build.h)
    set(HAL_DIR Drivers/STM32F4xx_HAL_Driver)
    set(RTOS_DIR Middlewares/Third_Party/FreeRTOS/Source)
    file(GLOB HAL_SOURCES CONFIGURE_DEPENDS ${HAL_DIR}/Src/*.c)
    list(FILTER HAL_SOURCES EXCLUDE REGEX "stm32f4xx_hal_i2c(_ex)?[.]c$")
    add_library(st_platform STATIC ${HAL_SOURCES}
        ${RTOS_DIR}/tasks.c ${RTOS_DIR}/queue.c ${RTOS_DIR}/list.c
        ${RTOS_DIR}/portable/GCC/ARM_CM4F/port.c
        ${RTOS_DIR}/CMSIS_RTOS/cmsis_os.c
        Middlewares/Third_Party/FatFs/src/ff.c Middlewares/Third_Party/FatFs/src/ff_gen_drv.c
        Middlewares/Third_Party/FatFs/src/diskio.c Middlewares/Third_Party/FatFs/src/option/ccsbcs.c)
    set(PLATFORM_INCLUDES Core/Inc ${HAL_DIR}/Inc ${HAL_DIR}/Inc/Legacy
        Drivers/CMSIS/Include Drivers/CMSIS/Device/ST/STM32F4xx/Include
        ${RTOS_DIR}/include ${RTOS_DIR}/portable/GCC/ARM_CM4F ${RTOS_DIR}/CMSIS_RTOS
        FATFS/Target FATFS/App Middlewares/Third_Party/FatFs/src)
    target_include_directories(st_platform PUBLIC ${PLATFORM_INCLUDES} ${APP_DIRS})
    target_compile_definitions(st_platform PUBLIC USE_HAL_DRIVER STM32F407xx)
    target_compile_options(st_platform PRIVATE -ffunction-sections -fdata-sections)
    add_executable(arm_6_axes_0
        Core/Src/main.c Core/Src/can.c Core/Src/gpio.c Core/Src/freertos.c
        Core/Src/sdio.c Core/Src/dma.c Core/Src/usart.c
        Core/Src/stm32f4xx_it.c Core/Src/stm32f4xx_hal_msp.c Core/Src/stm32f4xx_hal_timebase_tim.c
        Core/Src/system_stm32f4xx.c startup_stm32f407xx.s
        App/app_tasks.c App/service_tasks.c App/version.c BSP/bsp_can.c BSP/can_transport.c BSP/syscall_stubs.c BSP/hmi_uart.c BSP/hmi_entropy.c
        Storage/fatfs_backend.c Storage/storage_disk.c Sensors/Backends/hx711.c
        Debug/debug_uart.c)
    add_dependencies(arm_6_axes_0 version_metadata)
    target_include_directories(arm_6_axes_0 PRIVATE build/generated)
    target_compile_options(arm_6_axes_0 PRIVATE -Wall -Wextra -Werror -ffunction-sections -fdata-sections)
    target_link_libraries(arm_6_axes_0 PRIVATE robot_core st_platform m)
    target_link_options(arm_6_axes_0 PRIVATE -T${CMAKE_SOURCE_DIR}/STM32F407XX_FLASH.ld
        --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections
        -Wl,-Map=${CMAKE_BINARY_DIR}/arm_6_axes_0.map -Wl,--print-memory-usage
        -Wl,--undefined=RobotIK_Solve -Wl,--undefined=RobotFK_Solve -Wl,--undefined=RobotJacobian_Compute -Wl,--undefined=Version_GetInfo)
    set_target_properties(arm_6_axes_0 PROPERTIES SUFFIX .elf)
    find_program(ARM_OBJCOPY arm-none-eabi-objcopy REQUIRED)
    find_program(ARM_SIZE arm-none-eabi-size REQUIRED)
    add_custom_command(TARGET arm_6_axes_0 POST_BUILD
        COMMAND ${ARM_OBJCOPY} -O binary $<TARGET_FILE:arm_6_axes_0> ${CMAKE_BINARY_DIR}/arm_6_axes_0.bin
        COMMAND ${ARM_OBJCOPY} -O ihex $<TARGET_FILE:arm_6_axes_0> ${CMAKE_BINARY_DIR}/arm_6_axes_0.hex
        COMMAND ${ARM_SIZE} $<TARGET_FILE:arm_6_axes_0>)
else()
    enable_testing()
    add_executable(developer_tests tests/host/test_hmi_developer.c tests/host/business_mock.c tests/host/platform_mock.c)
    target_link_libraries(developer_tests PRIVATE robot_core m)
    target_include_directories(developer_tests PRIVATE tests/host)
    target_compile_options(developer_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    add_test(NAME hmi_developer COMMAND developer_tests)
    add_executable(host_tests tests/host/test_main.c tests/host/platform_mock.c)
    target_link_libraries(host_tests PRIVATE robot_core m)
    target_include_directories(host_tests PRIVATE tests/vectors tests/host)
    target_compile_options(host_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    add_test(NAME robot_foundation COMMAND host_tests)
    add_executable(business_tests tests/host/test_business.c tests/host/business_mock.c tests/host/platform_mock.c)
    target_link_libraries(business_tests PRIVATE robot_core m)
    target_include_directories(business_tests PRIVATE tests/host)
    target_compile_options(business_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    add_test(NAME robot_business COMMAND business_tests)
    add_executable(hmi_tests tests/host/test_hmi.c tests/host/business_mock.c tests/host/platform_mock.c)
    target_link_libraries(hmi_tests PRIVATE robot_core m)
    target_include_directories(hmi_tests PRIVATE tests/host)
    target_compile_options(hmi_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    add_test(NAME dgus_hmi COMMAND hmi_tests)
    add_executable(entropy_tests tests/host/test_hmi_entropy.c BSP/hmi_entropy.c)
    target_include_directories(entropy_tests PRIVATE tests/host/rng_fakes BSP)
    target_compile_definitions(entropy_tests PRIVATE ARM_ENABLE_DGUS_HMI=1)
    target_compile_options(entropy_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    foreach(entropy_case normal duplicate seed clock_error timeout clock)
        add_test(NAME dgus_entropy_${entropy_case} COMMAND entropy_tests ${entropy_case})
    endforeach()
    add_executable(secure_tests tests/host/test_hmi_secure.c tests/host/business_mock.c tests/host/platform_mock.c)
    target_link_libraries(secure_tests PRIVATE robot_core m)
    target_include_directories(secure_tests PRIVATE tests/host)
    target_compile_options(secure_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    add_test(NAME dgus_secure_crc0 COMMAND secure_tests --crc=0)
    add_test(NAME dgus_secure_crc1 COMMAND secure_tests --crc=1)
    add_executable(gui_tests tests/host/test_hmi_gui.c tests/host/business_mock.c tests/host/platform_mock.c)
    target_link_libraries(gui_tests PRIVATE robot_core m)
    target_include_directories(gui_tests PRIVATE tests/host)
    target_compile_options(gui_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    add_test(NAME dgus_gui_v2 COMMAND gui_tests)
    add_executable(semantics_tests tests/host/test_hmi_semantics.c tests/host/business_mock.c tests/host/platform_mock.c)
    target_include_directories(semantics_tests PRIVATE tests/host)
    target_compile_definitions(semantics_tests PRIVATE TEST_VECTOR_DIR="${CMAKE_SOURCE_DIR}/tests/vectors")
    target_compile_options(semantics_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    target_link_libraries(semantics_tests PRIVATE robot_core m)
    add_test(NAME dgus_semantics_crc0 COMMAND semantics_tests --crc=0)
    add_test(NAME dgus_semantics_crc1 COMMAND semantics_tests --crc=1)
    add_library(review_uart STATIC BSP/hmi_uart.c)
    target_include_directories(review_uart PRIVATE tests/host/hmi_fakes ${APP_DIRS})
    target_compile_definitions(review_uart PRIVATE ARM_ENABLE_DGUS_HMI=1)
    target_compile_options(review_uart PRIVATE -Wall -Wextra -Werror)
    add_executable(review_tests tests/host/test_hmi_review.c tests/host/business_mock.c tests/host/platform_mock.c)
    target_include_directories(review_tests PRIVATE tests/host/hmi_fakes tests/host)
    target_compile_options(review_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    target_link_libraries(review_tests PRIVATE robot_core review_uart m)
    add_test(NAME dgus_review_regression COMMAND review_tests)
    add_executable(idle_tests tests/host/test_hmi_idle.c tests/host/business_mock.c tests/host/platform_mock.c)
    target_include_directories(idle_tests PRIVATE tests/host/hmi_fakes tests/host)
    target_compile_options(idle_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    target_link_libraries(idle_tests PRIVATE robot_core review_uart m)
    add_test(NAME dgus_idle_timeout COMMAND idle_tests)
    foreach(hmi_enabled RANGE 0 1)
        add_executable(hmi_uart_test_${hmi_enabled} tests/host/test_hmi_uart.c BSP/hmi_uart.c)
        target_include_directories(hmi_uart_test_${hmi_enabled} PRIVATE tests/host/hmi_fakes ${APP_DIRS})
        target_compile_definitions(hmi_uart_test_${hmi_enabled} PRIVATE ARM_ENABLE_DGUS_HMI=${hmi_enabled})
        target_compile_options(hmi_uart_test_${hmi_enabled} PRIVATE -Wall -Wextra -Werror -UNDEBUG)
        add_test(NAME dgus_uart_gate_${hmi_enabled} COMMAND hmi_uart_test_${hmi_enabled})
    endforeach()
    target_compile_definitions(business_tests PRIVATE TEST_VECTOR_DIR="${CMAKE_SOURCE_DIR}/tests/vectors")
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME track_tool COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/host/test_track_tool.py)
    add_test(NAME touch_only_wiring COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/host/test_touch_only_wiring.py)
    add_test(NAME dgus_gui_contract COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/hmi/gui_v2/validate_contract.py)
    add_test(NAME dgus_semantic_bindings COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/host/test_gui_bindings.py)
    add_test(NAME dgus_contract_mutation COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/host/test_contract_mutation.py)
    foreach(gate RANGE 0 1)
        add_executable(transport_test_${gate} tests/host/test_transport.c BSP/can_transport.c)
        target_include_directories(transport_test_${gate} PRIVATE tests/host/fakes ${APP_DIRS})
        target_compile_definitions(transport_test_${gate} PRIVATE ARM_ENABLE_MOTOR_OUTPUT=${gate})
        target_compile_options(transport_test_${gate} PRIVATE -Wall -Wextra -Werror -UNDEBUG)
        add_test(NAME transport_gate_${gate} COMMAND transport_test_${gate})
    endforeach()
endif()

# This isolated build tests the no-motor branch even in normal host configurations.
if(NOT ARM_BUILD_FIRMWARE)
    add_executable(ui_only_startup_tests tests/host/test_ui_only_startup.c App/startup_manager.c)
    target_include_directories(ui_only_startup_tests PRIVATE ${APP_DIRS})
    target_compile_definitions(ui_only_startup_tests PRIVATE ARM_NO_MOTOR_BRINGUP=1)
    target_compile_options(ui_only_startup_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    add_test(NAME ui_only_startup COMMAND ui_only_startup_tests)
endif()
if(NOT ARM_BUILD_FIRMWARE)
    add_executable(ui_only_stop_tests tests/host/test_ui_only_stop.c App/operation_manager.c App/startup_manager.c tests/host/business_mock.c tests/host/platform_mock.c)
    target_include_directories(ui_only_stop_tests PRIVATE ${APP_DIRS} tests/host)
    target_compile_definitions(ui_only_stop_tests PRIVATE ARM_NO_MOTOR_BRINGUP=1)
    target_compile_options(ui_only_stop_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    target_link_libraries(ui_only_stop_tests PRIVATE $<TARGET_FILE:robot_core> m)
    add_dependencies(ui_only_stop_tests robot_core)
    add_test(NAME ui_only_stop_recovery COMMAND ui_only_stop_tests)
endif()
