idf_component_register(
    SRCS "main.cpp" "hardware.cpp" "inspection.cpp"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_ledc esp_driver_i2c esp_driver_rmt esp_timer esp_rom log
)
