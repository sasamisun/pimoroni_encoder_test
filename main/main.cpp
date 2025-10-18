/*
 * Pimoroni RGB Encoder Breakout 詳細調査プログラム
 * ESP-IDF 5.4対応版
 * 
 * 目的: レジスタマップの詳細調査とリアルタイム変化検出にゃ
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// ESP-IDF 5.4コア
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "esp_chip_info.h"

// ドライバー (ESP-IDF 5.4対応)
#include "driver/gpio.h"
#include "driver/i2c_master.h"

// カスタムクラス
#include "PimoroniEncoder.h"

// ========================================
// 定数定義にゃ
// ========================================
static const char *TAG = "PimoroniDebug";

// AtomS3R CAM用ピン設定
#define I2C_MASTER_NUM I2C_NUM_1
#define I2C_SDA_PIN GPIO_NUM_1
#define I2C_SCL_PIN GPIO_NUM_2
#define I2C_FREQ_HZ 100000

#define BUTTON_PIN GPIO_NUM_38
#define LED_PIN GPIO_NUM_39

// ========================================
// グローバル変数にゃ
// ========================================
static i2c_master_bus_handle_t g_i2c_bus_handle = NULL;
static PimoroniEncoder *g_encoder = nullptr;
static volatile bool g_system_ready = false;

// 前回のレジスタ値を保存（変化検出用）
static uint8_t g_previous_registers[256];
static bool g_first_scan = true;

// ========================================
// 基本I2C関数にゃ
// ========================================
esp_err_t read_register_direct(uint8_t i2c_addr, uint8_t reg, uint8_t *value) {
    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = i2c_addr;
    dev_cfg.scl_speed_hz = 100000;
    dev_cfg.scl_wait_us = 2000;
    dev_cfg.flags.disable_ack_check = false;
    
    i2c_master_dev_handle_t dev_handle;
    esp_err_t ret = i2c_master_bus_add_device(g_i2c_bus_handle, &dev_cfg, &dev_handle);
    if (ret != ESP_OK) return ret;
    
    ret = i2c_master_transmit_receive(dev_handle, &reg, 1, value, 1, 1000);
    
    i2c_master_bus_rm_device(dev_handle);
    return ret;
}

esp_err_t write_register_direct(uint8_t i2c_addr, uint8_t reg, uint8_t value) {
    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = i2c_addr;
    dev_cfg.scl_speed_hz = 100000;
    dev_cfg.scl_wait_us = 2000;
    dev_cfg.flags.disable_ack_check = false;
    
    i2c_master_dev_handle_t dev_handle;
    esp_err_t ret = i2c_master_bus_add_device(g_i2c_bus_handle, &dev_cfg, &dev_handle);
    if (ret != ESP_OK) return ret;
    
    uint8_t data[2] = {reg, value};
    ret = i2c_master_transmit(dev_handle, data, 2, 1000);
    
    i2c_master_bus_rm_device(dev_handle);
    return ret;
}

// ========================================
// 全レジスタ変化検出にゃ
// ========================================
void scan_and_detect_changes() {
    ESP_LOGI(TAG, "🔍 レジスタ変化検出スキャン開始");
    
    uint8_t current_registers[256];
    int readable_count = 0;
    int changed_count = 0;
    
    // 全レジスタを読み取り
    for (uint16_t reg = 0x00; reg <= 0xFF; reg++) {
        uint8_t value = 0;
        esp_err_t ret = read_register_direct(0x0F, reg, &value);
        
        if (ret == ESP_OK) {
            current_registers[reg] = value;
            readable_count++;
            
            // 初回スキャンでない場合、変化を検出
            if (!g_first_scan && current_registers[reg] != g_previous_registers[reg]) {
                ESP_LOGI(TAG, "🔄 レジスタ変化検出: 0x%02X = 0x%02X → 0x%02X", 
                         reg, g_previous_registers[reg], current_registers[reg]);
                changed_count++;
            }
        } else {
            current_registers[reg] = 0xFF; // 読み取り不可マーク
        }
    }
    
    // 前回の値を更新
    memcpy(g_previous_registers, current_registers, 256);
    
    if (g_first_scan) {
        ESP_LOGI(TAG, "📊 初回スキャン完了: %d/256 レジスタが読み取り可能", readable_count);
        g_first_scan = false;
    } else {
        ESP_LOGI(TAG, "📊 変化検出: %d個のレジスタに変化", changed_count);
    }
}

// ========================================
// LED全パターンテストにゃ
// ========================================
void comprehensive_led_test() {
    ESP_LOGI(TAG, "🌈 LED全パターンテスト開始");
    
    // 候補となるLEDレジスタアドレス（Pimoroni公式ライブラリより）
    uint16_t led_registers[] = {
        // PWM方式（16bit値）
        0x18, 0x19, // Pin 1 (Red) PWM L/H
        0x1A, 0x1B, // Pin 2 (Blue) PWM L/H  
        0x1C, 0x1D, // Pin 3 PWM L/H
        0x1E, 0x1F, // Pin 4 PWM L/H
        0x20, 0x21, // Pin 5 PWM L/H
        0x22, 0x23, // Pin 6 PWM L/H
        0x24, 0x25, // Pin 7 (Green) PWM L/H
        0x26, 0x27, // Pin 8 PWM L/H
        0x28, 0x29, // Pin 9 PWM L/H
        0x2A, 0x2B, // Pin 10 PWM L/H
        0x2C, 0x2D, // Pin 11 PWM L/H
        0x2E, 0x2F, // Pin 12 PWM L/H
        0x30, 0x31, // Pin 13 PWM L/H
        0x32, 0x33, // Pin 14 PWM L/H
        
        // 8bit直接制御候補
        0x9B, 0x9C, 0xCB, // 既知の候補
        0x01, 0x02, 0x07, // ピン直接制御
        
        // その他の可能性
        0x50, 0x51, 0x52, // 代替LED制御
        0x60, 0x61, 0x62, // 代替LED制御
        0x70, 0x71, 0x72, // 代替LED制御
    };
    
    // 各LEDレジスタを順番にテスト
    for (int i = 0; i < sizeof(led_registers) / sizeof(led_registers[0]); i++) {
        uint16_t reg = led_registers[i];
        
        ESP_LOGI(TAG, "🔴 LEDレジスタテスト: 0x%02X", reg);
        
        // 最大値で点灯テスト
        write_register_direct(0x0F, reg, 255);
        vTaskDelay(pdMS_TO_TICKS(1000));
        
        // 消灯
        write_register_direct(0x0F, reg, 0);
        vTaskDelay(pdMS_TO_TICKS(200));
        
        // Common Anode用（反転）テスト
        ESP_LOGI(TAG, "🔵 反転値テスト: 0x%02X", reg);
        write_register_direct(0x0F, reg, 0);    // Common Anodeでは0が点灯
        vTaskDelay(pdMS_TO_TICKS(1000));
        
        write_register_direct(0x0F, reg, 255);  // 消灯
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    
    ESP_LOGI(TAG, "✅ LED全パターンテスト完了");
}

// ========================================
// PWM設定試行にゃ
// ========================================
void try_pwm_setup() {
    ESP_LOGI(TAG, "🔧 PWM設定試行開始");
    
    // PWM周期設定（複数の値を試行）
    uint16_t periods[] = {255, 1023, 4095, 65535};
    uint8_t divisions[] = {1, 2, 4, 8};
    
    for (int p = 0; p < 4; p++) {
        for (int d = 0; d < 4; d++) {
            ESP_LOGI(TAG, "🎛️ PWM設定試行: 周期=%d, 分周=%d", periods[p], divisions[d]);
            
            // PWM周期設定
            write_register_direct(0x0F, 0x12, periods[p] & 0xFF);        // 下位
            write_register_direct(0x0F, 0x13, (periods[p] >> 8) & 0xFF); // 上位
            
            // PWM制御設定
            write_register_direct(0x0F, 0x14, divisions[d]);
            
            vTaskDelay(pdMS_TO_TICKS(100));
            
            // ピンモード設定（PWMモード）
            write_register_direct(0x0F, 0x05, 0x01); // Pin 1 (Red) PWM
            write_register_direct(0x0F, 0x06, 0x01); // Pin 2 (Blue) PWM
            write_register_direct(0x0F, 0x0B, 0x01); // Pin 7 (Green) PWM
            
            vTaskDelay(pdMS_TO_TICKS(100));
            
            // LEDテスト（赤）
            uint16_t test_value = periods[p] / 2; // 50%点灯
            write_register_direct(0x0F, 0x18, test_value & 0xFF);
            write_register_direct(0x0F, 0x19, (test_value >> 8) & 0xFF);
            
            ESP_LOGI(TAG, "🔴 赤LED PWM値設定: %d", test_value);
            vTaskDelay(pdMS_TO_TICKS(2000)); // 2秒待機
            
            // 消灯
            write_register_direct(0x0F, 0x18, 0);
            write_register_direct(0x0F, 0x19, 0);
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
    
    ESP_LOGI(TAG, "✅ PWM設定試行完了");
}

// ========================================
// エンコーダ詳細監視にゃ
// ========================================
void encoder_detailed_monitor() {
    ESP_LOGI(TAG, "🎛️ エンコーダ詳細監視開始");
    
    // エンコーダ関連レジスタ候補
    uint8_t encoder_regs[] = {
        0x11, // 既知のエンコーダカウント
        0x15, 0x16, 0x17, // 他のエンコーダレジスタ候補
        0x40, 0x41, 0x42, 0x43, // 追加候補
        0x50, 0x51, 0x52, 0x53, // 追加候補
    };
    
    uint8_t prev_values[sizeof(encoder_regs)];
    bool first_read = true;
    
    // 初回読み取り
    for (int i = 0; i < sizeof(encoder_regs); i++) {
        read_register_direct(0x0F, encoder_regs[i], &prev_values[i]);
    }
    first_read = false;
    
    ESP_LOGI(TAG, "📊 エンコーダを回してください...");
    
    // 5秒間監視
    for (int sec = 0; sec < 50; sec++) { // 5秒間
        vTaskDelay(pdMS_TO_TICKS(100));
        
        bool changed = false;
        for (int i = 0; i < sizeof(encoder_regs); i++) {
            uint8_t current_value;
            if (read_register_direct(0x0F, encoder_regs[i], &current_value) == ESP_OK) {
                if (current_value != prev_values[i]) {
                    ESP_LOGI(TAG, "🎛️ エンコーダレジスタ変化: 0x%02X = %d → %d", 
                             encoder_regs[i], prev_values[i], current_value);
                    prev_values[i] = current_value;
                    changed = true;
                }
            }
        }
        
        if (changed) {
            ESP_LOGI(TAG, "🔄 エンコーダ変化検出！");
        }
    }
    
    ESP_LOGI(TAG, "✅ エンコーダ詳細監視完了");
}

// ========================================
// GPIO制御関数にゃ
// ========================================
static void status_led_on() { gpio_set_level(LED_PIN, 1); }
static void status_led_off() { gpio_set_level(LED_PIN, 0); }
static void status_led_blink(int count, int on_ms, int off_ms) {
    for (int i = 0; i < count; i++) {
        status_led_on(); vTaskDelay(pdMS_TO_TICKS(on_ms));
        status_led_off(); if (i < count - 1) vTaskDelay(pdMS_TO_TICKS(off_ms));
    }
}
static bool is_button_pressed() { return (gpio_get_level(BUTTON_PIN) == 0); }

// ========================================
// GPIO初期化にゃ
// ========================================
static esp_err_t init_gpio() {
    gpio_config_t button_config = {};
    button_config.pin_bit_mask = (1ULL << BUTTON_PIN);
    button_config.mode = GPIO_MODE_INPUT;
    button_config.pull_up_en = GPIO_PULLUP_ENABLE;
    button_config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    button_config.intr_type = GPIO_INTR_DISABLE;
    
    esp_err_t ret = gpio_config(&button_config);
    if (ret != ESP_OK) return ret;
    
    gpio_config_t led_config = {};
    led_config.pin_bit_mask = (1ULL << LED_PIN);
    led_config.mode = GPIO_MODE_OUTPUT;
    led_config.pull_up_en = GPIO_PULLUP_DISABLE;
    led_config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    led_config.intr_type = GPIO_INTR_DISABLE;
    
    ret = gpio_config(&led_config);
    status_led_off();
    return ret;
}

// ========================================
// I2C初期化にゃ
// ========================================
static esp_err_t init_i2c_master() {
    i2c_master_bus_config_t bus_config = {};
    bus_config.i2c_port = I2C_MASTER_NUM;
    bus_config.sda_io_num = I2C_SDA_PIN;
    bus_config.scl_io_num = I2C_SCL_PIN;
    bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_config.glitch_ignore_cnt = 7;
    bus_config.intr_priority = 0;
    bus_config.trans_queue_depth = 0;
    bus_config.flags.enable_internal_pullup = true;
    bus_config.flags.allow_pd = false;
    
    return i2c_new_master_bus(&bus_config, &g_i2c_bus_handle);
}

// ========================================
// 詳細調査タスクにゃ
// ========================================
static void detailed_investigation_task(void *pvParameters) {
    ESP_LOGI(TAG, "🔬 詳細調査タスク開始 (Core %d)", xPortGetCoreID());
    
    while (!g_system_ready) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    
    ESP_LOGI(TAG, "\n🎯 === 詳細調査開始 ===");
    ESP_LOGI(TAG, "ボタンを押して各テストを実行してください");
    
    int test_mode = 0;
    bool last_button_state = false;
    
    while (1) {
        bool current_button_state = is_button_pressed();
        
        // ボタン押下検出
        if (current_button_state && !last_button_state) {
            status_led_on();
            
            switch (test_mode) {
                case 0:
                    ESP_LOGI(TAG, "\n🔍 テスト1: 全レジスタ初期スキャン");
                    scan_and_detect_changes();
                    break;
                    
                case 1:
                    ESP_LOGI(TAG, "\n🌈 テスト2: LED全パターンテスト");
                    comprehensive_led_test();
                    break;
                    
                case 2:
                    ESP_LOGI(TAG, "\n🔧 テスト3: PWM設定試行");
                    try_pwm_setup();
                    break;
                    
                case 3:
                    ESP_LOGI(TAG, "\n🎛️ テスト4: エンコーダ詳細監視");
                    encoder_detailed_monitor();
                    break;
                    
                case 4:
                    ESP_LOGI(TAG, "\n🔄 テスト5: リアルタイム変化検出");
                    scan_and_detect_changes();
                    break;
                    
                default:
                    test_mode = -1; // 次のループで0に戻る
                    ESP_LOGI(TAG, "\n🔄 テストサイクル完了 - 最初に戻ります");
                    break;
            }
            
            test_mode++;
            status_led_off();
            vTaskDelay(pdMS_TO_TICKS(500)); // チャタリング防止
        }
        
        last_button_state = current_button_state;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// ========================================
// アプリケーションメインにゃ
// ========================================
extern "C" void app_main() {
    ESP_LOGI(TAG, "\n╔══════════════════════════════════════════╗");
    ESP_LOGI(TAG, "║  🔬 Pimoroni詳細調査プログラム 🔬     ║");
    ESP_LOGI(TAG, "║     レジスタマップ＆LED調査版        ║");
    ESP_LOGI(TAG, "╚══════════════════════════════════════════╝");
    
    // 基本初期化
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    ESP_ERROR_CHECK(init_gpio());
    ESP_ERROR_CHECK(init_i2c_master());
    
    // エンコーダ基本初期化（通信確認用）
    g_encoder = new PimoroniEncoder(g_i2c_bus_handle, 0x0F);
    ret = g_encoder->begin();
    
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "✅ 基本通信OK - 詳細調査を開始します");
    } else {
        ESP_LOGE(TAG, "❌ 基本通信NG - それでも調査を続行します");
    }
    
    // 調査タスク作成
    xTaskCreatePinnedToCore(
        detailed_investigation_task,
        "investigation",
        8192,
        NULL,
        configMAX_PRIORITIES - 1,
        NULL,
        0
    );
    
    g_system_ready = true;
    
    ESP_LOGI(TAG, "\n🎯 === 調査準備完了 ===");
    ESP_LOGI(TAG, "🔘 ボタンを押してテストを順次実行:");
    ESP_LOGI(TAG, "  1回目: 全レジスタスキャン");
    ESP_LOGI(TAG, "  2回目: LED全パターンテスト");
    ESP_LOGI(TAG, "  3回目: PWM設定試行");
    ESP_LOGI(TAG, "  4回目: エンコーダ詳細監視");
    ESP_LOGI(TAG, "  5回目: リアルタイム変化検出");
    ESP_LOGI(TAG, "🎛️ エンコーダを回しながら実行してください");
    
    status_led_blink(3, 300, 200);
}