/*
 * PimoroniEncoder.h
 * Pimoroni RGB Encoder Breakout テスト用制御クラス (ESP-IDF 5.4対応版)
 * 
 * 目的: シンプルなテスト用実装でエンコーダの動作確認にゃ
 */

#ifndef PIMORONI_ENCODER_H
#define PIMORONI_ENCODER_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/i2c_master.h"  // ESP-IDF 5.4の新しいI2Cドライバーにゃ
#include "esp_log.h"
#include "esp_err.h"
#include "esp_timer.h"

// ========================================
// レジスタアドレス定義にゃ
// ========================================
#define IOE_REG_INT         0x00  // 割り込みレジスタ
#define IOE_REG_ENC_1_COUNT 0x11  // エンコーダ1カウント値（8bit signed）

// LED制御レジスタ（試行錯誤用に複数候補を定義）
#define REG_LED_RED_1     0x18  // Pin 1 PWM値下位（赤）
#define REG_LED_RED_2     0x19  // Pin 1 PWM値上位（赤）
#define REG_LED_GREEN_1   0x24  // Pin 7 PWM値下位（緑）
#define REG_LED_GREEN_2   0x25  // Pin 7 PWM値上位（緑）
#define REG_LED_BLUE_1    0x1C  // Pin 2 PWM値下位（青）
#define REG_LED_BLUE_2    0x1D  // Pin 2 PWM値上位（青）

// 簡易LED制御レジスタ（8bit制御用）
#define REG_LED_SIMPLE_RED   0xCB  // 赤LED簡易制御
#define REG_LED_SIMPLE_GREEN 0x9B  // 緑LED簡易制御  
#define REG_LED_SIMPLE_BLUE  0x9C  // 青LED簡易制御

// PWM制御レジスタ
#define REG_PWM_PERIOD_L   0x12   // PWM周期下位バイト
#define REG_PWM_PERIOD_H   0x13   // PWM周期上位バイト
#define REG_PWM_CONTROL    0x14   // PWM制御

// ピンモードレジスタ（Pin 1, 2, 7用）
#define REG_MODE_PIN1     0x05    // Pin 1モード設定
#define REG_MODE_PIN2     0x06    // Pin 2モード設定  
#define REG_MODE_PIN7     0x0B    // Pin 7モード設定

// I2C通信設定
#define I2C_TIMEOUT_MS     2000   // I2Cタイムアウト（長めに設定）
#define I2C_MAX_RETRIES    5      // I2C通信リトライ回数

// ========================================
// テスト用PimoroniEncoderクラスにゃ
// ========================================
class PimoroniEncoder {
private:
    // I2C関連
    i2c_master_bus_handle_t _i2c_bus_handle;    // I2Cバスハンドル（ESP-IDF 5.4）
    i2c_master_dev_handle_t _i2c_dev_handle;    // I2Cデバイスハンドル
    uint8_t _i2c_address;                       // I2Cアドレス（デフォルト0x0F）
    
    // エンコーダ状態
    int8_t _last_encoder_value;                 // 前回のエンコーダ生値
    int16_t _current_value;                     // 現在の論理値
    int16_t _min_value;                         // 最小値
    int16_t _max_value;                         // 最大値
    
    // システム状態
    bool _initialized;                          // 初期化フラグ
    SemaphoreHandle_t _device_mutex;            // デバイスアクセス用ミューテックス
    
    // LED設定
    uint8_t _current_r, _current_g, _current_b; // 現在のRGB値
    
    // 統計情報
    uint32_t _i2c_error_count;                  // I2C通信エラー回数
    uint32_t _last_update_time;                 // 最後の更新時刻
    
    // 内部メソッドにゃ
    esp_err_t read_register(uint8_t reg, uint8_t *value, int retries = I2C_MAX_RETRIES);
    esp_err_t write_register(uint8_t reg, uint8_t value, int retries = I2C_MAX_RETRIES);
    bool take_mutex(uint32_t timeout_ms = 100);
    void give_mutex();

public:
    // コンストラクタ・デストラクタ
    PimoroniEncoder(i2c_master_bus_handle_t i2c_bus_handle, uint8_t i2c_address = 0x0F);
    virtual ~PimoroniEncoder();
    
    // 初期化・終了処理
    esp_err_t begin();
    void end();
    
    // 値の範囲設定
    void set_value_range(int16_t min_val, int16_t max_val);
    
    // エンコーダ値の更新と取得
    int16_t update();                          // エンコーダ値を更新して返す
    int16_t get_value() const;                 // 現在の値を取得
    void set_value(int16_t val);               // 値を強制設定
    
    // RGB LED制御（テスト用シンプル版）
    void set_led_simple(uint8_t r, uint8_t g, uint8_t b);     // 簡易RGB制御
    void set_led_color(uint32_t color);                       // 0xRRGGBB形式
    void led_off();                                          // LEDを消灯
    void test_led_pattern();                                  // LED動作テスト
    
    // 状態確認
    bool is_initialized() const { return _initialized; }
    bool is_device_connected();                         // デバイス接続確認
    
    // テスト・デバッグ用メソッド
    esp_err_t test_device_communication();              // 基本通信テスト
    esp_err_t scan_all_registers();                     // 全レジスタスキャン
    void print_debug_info();                            // デバッグ情報表示
    void print_register_dump();                         // レジスタダンプ
    uint32_t get_error_count() const { return _i2c_error_count; }
    
    // エンコーダ専用テスト
    esp_err_t reset_encoder_count();                    // エンコーダカウントリセット
    int8_t get_raw_encoder_value();                     // 生のエンコーダ値を取得
};

#endif // PIMORONI_ENCODER_H