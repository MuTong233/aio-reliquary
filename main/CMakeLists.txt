idf_component_register(
    SRCS "main.c"
         "app_settings.c"
         "battery_service.c"
         "rtc_clock.c"
         "sys_stats.c"
         "ui/ui_shell.c"
         "ui/ui_home.c"
         "ui/ui_menu.c"
         "ui/app_calendar.c"
         "ui/app_recorder.c"
         "ui/app_gallery.c"
         "ui/app_stopwatch.c"
         "ui/app_system.c"
         "ui/app_settings.c"
         "fonts/font_harmony_14.c"
         "fonts/font_harmony_18.c"
         "fonts/font_harmony_28.c"
         "fonts/font_harmony_48.c"
    INCLUDE_DIRS "." "fonts" "ui"
    REQUIRES bsp lvgl
    PRIV_REQUIRES esp_timer esp_system freertos log nvs_flash
)
