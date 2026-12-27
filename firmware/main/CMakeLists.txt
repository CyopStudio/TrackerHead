idf_component_register(
    SRCS "main.c" "hid_input.c" "hid_scan.c" "hid_report.c" "key_map.c" "key_typing.c" "midi_out.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES bt esp_hid nvs_flash esp_driver_uart esp_driver_gpio esp_timer)
