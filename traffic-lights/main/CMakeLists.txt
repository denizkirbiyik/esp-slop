idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES mqtt esp_driver_gpio esp_netif esp_wifi nvs_flash
)
