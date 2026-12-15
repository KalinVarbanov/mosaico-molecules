idf_component_register(SRCS "app_device.c"
    INCLUDE_DIRS "include"
    REQUIRES app_molecules
    PRIV_REQUIRES esp-mosaico-bsp esp_timer nvs_flash log)
