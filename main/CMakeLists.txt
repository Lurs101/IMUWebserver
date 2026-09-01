idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES imu wifi_manager web_server
)
