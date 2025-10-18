# メインコンポーネント設定にゃ

idf_component_register(
    SRCS
        "main.cpp"
        "PimoroniEncoder.cpp"
    INCLUDE_DIRS
        "."
    REQUIRES 
        "driver"         # I2Cドライバー用
        "freertos"       # FreeRTOS用
        "esp_system"     # ESP32システム用
        "esp_common"     # ESP32共通機能用
        "log"           # ログ機能用
        "nvs_flash"     # NVS用
        "esp_timer"     # タイマー用
)