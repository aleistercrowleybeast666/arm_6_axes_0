idf_component_register(
    SRCS "main.c" "device_config.c" "network.c" "board_link.c" "transfer.c" "api.c" "action_control.c" "pin_diag.c"
         "ble_service.c" "ble_remote.c"
         "../../../Track/track_format.c"
         "../../../RobotMath/robot_geometry.c" "../../../RobotMath/robot_fk.c"
         "../../../RobotMath/robot_limits.c" "../../../RobotMath/robot_math_types.c"
    INCLUDE_DIRS "." "../../../Consumer" "../../../Track" "../../../RobotMath" "../../../RobotMotion"
    REQUIRES app_update bt esp_app_format esp_driver_gpio esp_driver_uart esp_event
             esp_http_server esp_https_server esp_netif esp_partition esp_timer esp_wifi json mbedtls nvs_flash
)
