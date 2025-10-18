/*
 * PimoroniEncoder.cpp
 * Pimoroni RGB Encoder Breakout テスト用実装 (ESP-IDF 5.4対応版)
 * 
 * 目的: 基本的な動作確認とデバッグ機能にゃ
 */

#include "PimoroniEncoder.h"

static const char* TAG = "PimoroniEncoder";

// ========================================
// コンストラクタにゃ
// ========================================
PimoroniEncoder::PimoroniEncoder(i2c_master_bus_handle_t i2c_bus_handle, uint8_t i2c_address) {
    _i2c_bus_handle = i2c_bus_handle;
    _i2c_dev_handle = NULL;
    _i2c_address = i2c_address;
    _last_encoder_value = 0;
    _current_value = 0;
    _min_value = 0;
    _max_value = 7;
    _initialized = false;
    _device_mutex = NULL;
    _current_r = 0;
    _current_g = 0;
    _current_b = 0;
    _i2c_error_count = 0;
    _last_update_time = 0;
    
    ESP_LOGI(TAG, "🎛️ コンストラクタ完了 (アドレス: 0x%02X)", _i2c_address);
}

// ========================================
// デストラクタにゃ
// ========================================
PimoroniEncoder::~PimoroniEncoder() {
    end();
    ESP_LOGI(TAG, "🧹 デストラクタ完了");
}

// ========================================
// ミューテックス取得にゃ
// ========================================
bool PimoroniEncoder::take_mutex(uint32_t timeout_ms) {
    if (!_device_mutex) return false;
    return xSemaphoreTake(_device_mutex, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

// ========================================
// ミューテックス解放にゃ
// ========================================
void PimoroniEncoder::give_mutex() {
    if (_device_mutex) {
        xSemaphoreGive(_device_mutex);
    }
}

// ========================================
// I2Cレジスタ読み取り（詳細ログ付き）にゃ
// ========================================
esp_err_t PimoroniEncoder::read_register(uint8_t reg, uint8_t *value, int retries) {
    if (!_i2c_dev_handle || !value) {
        ESP_LOGE(TAG, "❌ 無効なハンドルまたはバッファ (reg=0x%02X)", reg);
        return ESP_ERR_INVALID_STATE;
    }
    
    esp_err_t ret = ESP_FAIL;
    
    for (int attempt = 0; attempt <= retries; attempt++) {
        ESP_LOGD(TAG, "📖 レジスタ読み取り試行 %d/%d: reg=0x%02X", attempt + 1, retries + 1, reg);
        
        // ESP-IDF 5.4の新しいAPI使用
        ret = i2c_master_transmit_receive(
            _i2c_dev_handle, 
            &reg, 1,           // 送信データ（レジスタアドレス）
            value, 1,          // 受信バッファ
            I2C_TIMEOUT_MS     // タイムアウト
        );
        
        if (ret == ESP_OK) {
            ESP_LOGD(TAG, "✅ レジスタ読み取り成功: reg=0x%02X, value=0x%02X", reg, *value);
            break;
        }
        
        // エラーの詳細ログ
        ESP_LOGW(TAG, "⚠️ レジスタ読み取りエラー: reg=0x%02X, attempt=%d, error=%s", 
                 reg, attempt + 1, esp_err_to_name(ret));
        
        // リトライの場合は待機
        if (attempt < retries) {
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
    
    if (ret != ESP_OK) {
        _i2c_error_count++;
        ESP_LOGE(TAG, "❌ I2C読み取り完全失敗: reg=0x%02X, error=%s", 
                 reg, esp_err_to_name(ret));
    }
    
    return ret;
}

// ========================================
// I2Cレジスタ書き込み（詳細ログ付き）にゃ
// ========================================
esp_err_t PimoroniEncoder::write_register(uint8_t reg, uint8_t value, int retries) {
    if (!_i2c_dev_handle) {
        ESP_LOGE(TAG, "❌ 無効なデバイスハンドル (reg=0x%02X, val=0x%02X)", reg, value);
        return ESP_ERR_INVALID_STATE;
    }
    
    uint8_t data[2] = {reg, value};
    esp_err_t ret = ESP_FAIL;
    
    for (int attempt = 0; attempt <= retries; attempt++) {
        ESP_LOGD(TAG, "✏️ レジスタ書き込み試行 %d/%d: reg=0x%02X, val=0x%02X", 
                 attempt + 1, retries + 1, reg, value);
        
        ret = i2c_master_transmit(
            _i2c_dev_handle,
            data, 2,
            I2C_TIMEOUT_MS
        );
        
        if (ret == ESP_OK) {
            ESP_LOGD(TAG, "✅ レジスタ書き込み成功: reg=0x%02X, val=0x%02X", reg, value);
            break;
        }
        
        // リトライの場合は少し待機
        if (attempt < retries) {
            ESP_LOGW(TAG, "⚠️ I2C書き込みリトライ %d/%d (reg:0x%02X, val:0x%02X)", 
                     attempt + 1, retries, reg, value);
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    
    if (ret != ESP_OK) {
        _i2c_error_count++;
        ESP_LOGE(TAG, "❌ I2C書き込み完全失敗: reg=0x%02X, val=0x%02X, error=%s", 
                 reg, value, esp_err_to_name(ret));
    }
    
    return ret;
}

// ========================================
// デバイス通信テストにゃ
// ========================================
esp_err_t PimoroniEncoder::test_device_communication() {
    ESP_LOGI(TAG, "🧪 デバイス通信テスト開始");
    
    if (!_i2c_dev_handle) {
        ESP_LOGE(TAG, "❌ デバイスハンドルが無効");
        return ESP_ERR_INVALID_STATE;
    }
    
    // テスト1: エンコーダカウントレジスタ読み取り
    ESP_LOGI(TAG, "📝 テスト1: エンコーダカウントレジスタ読み取り");
    uint8_t count_value = 0;
    esp_err_t ret = read_register(IOE_REG_ENC_1_COUNT, &count_value, 3);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "✅ エンコーダカウント読み取り成功: %d", (int8_t)count_value);
    } else {
        ESP_LOGW(TAG, "⚠️ エンコーダカウント読み取り失敗");
    }
    
    vTaskDelay(pdMS_TO_TICKS(100));
    
    // テスト2: 割り込みレジスタ読み取り
    ESP_LOGI(TAG, "📝 テスト2: 割り込みレジスタ読み取り");
    uint8_t int_value = 0;
    ret = read_register(IOE_REG_INT, &int_value, 3);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "✅ 割り込みレジスタ読み取り成功: 0x%02X", int_value);
    } else {
        ESP_LOGW(TAG, "⚠️ 割り込みレジスタ読み取り失敗");
    }
    
    vTaskDelay(pdMS_TO_TICKS(100));
    
    // テスト3: LED制御テスト（書き込みテスト）
    ESP_LOGI(TAG, "📝 テスト3: LED制御レジスタ書き込みテスト");
    
    // 赤LED点灯テスト
    ret = write_register(REG_LED_SIMPLE_RED, 255, 3);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "✅ 赤LED書き込み成功");
        vTaskDelay(pdMS_TO_TICKS(500));
        write_register(REG_LED_SIMPLE_RED, 0, 1); // 消灯
    }
    
    // 緑LED点灯テスト
    ret = write_register(REG_LED_SIMPLE_GREEN, 255, 3);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "✅ 緑LED書き込み成功");
        vTaskDelay(pdMS_TO_TICKS(500));
        write_register(REG_LED_SIMPLE_GREEN, 0, 1); // 消灯
    }
    
    // 青LED点灯テスト
    ret = write_register(REG_LED_SIMPLE_BLUE, 255, 3);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "✅ 青LED書き込み成功");
        vTaskDelay(pdMS_TO_TICKS(500));
        write_register(REG_LED_SIMPLE_BLUE, 0, 1); // 消灯
    }
    
    ESP_LOGI(TAG, "🧪 デバイス通信テスト完了");
    return ESP_OK;
}

// ========================================
// 全レジスタスキャンにゃ
// ========================================
esp_err_t PimoroniEncoder::scan_all_registers() {
    ESP_LOGI(TAG, "🔍 全レジスタスキャン開始");
    
    int successful_reads = 0;
    
    for (uint8_t reg = 0x00; reg <= 0xFF; reg++) {
        uint8_t value = 0;
        esp_err_t ret = read_register(reg, &value, 1);  // リトライ1回のみ
        
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "📌 Reg[0x%02X] = 0x%02X (%d)", reg, value, value);
            successful_reads++;
        }
        
        // 10レジスタごとに短い待機
        if (reg % 10 == 9) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    
    ESP_LOGI(TAG, "✅ レジスタスキャン完了: %d/256 レジスタが読み取り可能", successful_reads);
    return ESP_OK;
}

// ========================================
// 初期化（ESP-IDF 5.4対応）にゃ
// ========================================
esp_err_t PimoroniEncoder::begin() {
    ESP_LOGI(TAG, "🚀 エンコーダ初期化開始");
    
    if (!_i2c_bus_handle) {
        ESP_LOGE(TAG, "❌ I2Cバスハンドルが無効です");
        return ESP_ERR_INVALID_ARG;
    }
    
    // ミューテックス作成
    _device_mutex = xSemaphoreCreateMutex();
    if (!_device_mutex) {
        ESP_LOGE(TAG, "❌ ミューテックス作成失敗");
        return ESP_ERR_NO_MEM;
    }
    
    // I2Cデバイス設定（ESP-IDF 5.4新API）
    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = _i2c_address;
    dev_cfg.scl_speed_hz = 100000;  // 100kHz（安全な速度）
    dev_cfg.scl_wait_us = 2000;     // 長めの待機時間
    dev_cfg.flags.disable_ack_check = false;
    
    esp_err_t ret = i2c_master_bus_add_device(_i2c_bus_handle, &dev_cfg, &_i2c_dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ I2Cデバイス追加失敗: %s", esp_err_to_name(ret));
        vSemaphoreDelete(_device_mutex);
        _device_mutex = NULL;
        return ret;
    }
    
    ESP_LOGI(TAG, "✅ I2Cデバイス追加成功 (アドレス: 0x%02X)", _i2c_address);
    
    // 少し待機してからプローブテスト
    vTaskDelay(pdMS_TO_TICKS(200));
    
    // プローブテスト
    ESP_LOGI(TAG, "🔍 デバイス存在確認テスト");
    ret = i2c_master_probe(_i2c_bus_handle, _i2c_address, 2000);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ プローブテスト失敗: %s", esp_err_to_name(ret));
        i2c_master_bus_rm_device(_i2c_dev_handle);
        _i2c_dev_handle = NULL;
        vSemaphoreDelete(_device_mutex);
        _device_mutex = NULL;
        return ESP_ERR_NOT_FOUND;
    }
    ESP_LOGI(TAG, "✅ プローブテスト成功");
    
    // この時点で初期化フラグを立てる
    _initialized = true;
    
    // 通信テスト実行
    test_device_communication();
    
    // エンコーダ初期値読み取り
    uint8_t initial_count = 0;
    if (read_register(IOE_REG_ENC_1_COUNT, &initial_count) == ESP_OK) {
        _last_encoder_value = (int8_t)initial_count;
        ESP_LOGI(TAG, "📊 エンコーダ初期値: %d", _last_encoder_value);
    }
    
    _last_update_time = esp_timer_get_time() / 1000;
    
    ESP_LOGI(TAG, "🎉 エンコーダ初期化完了にゃ！");
    return ESP_OK;
}

// ========================================
// 終了処理にゃ
// ========================================
void PimoroniEncoder::end() {
    if (!_initialized) return;
    
    ESP_LOGI(TAG, "🔚 エンコーダ終了処理開始");
    
    _initialized = false;
    
    // LEDを消灯
    led_off();
    
    // I2Cデバイスを削除
    if (_i2c_dev_handle) {
        i2c_master_bus_rm_device(_i2c_dev_handle);
        _i2c_dev_handle = NULL;
    }
    
    // ミューテックスを削除
    if (_device_mutex) {
        vSemaphoreDelete(_device_mutex);
        _device_mutex = NULL;
    }
    
    ESP_LOGI(TAG, "✅ エンコーダ終了処理完了");
}

// ========================================
// 値の範囲設定にゃ
// ========================================
void PimoroniEncoder::set_value_range(int16_t min_val, int16_t max_val) {
    if (!take_mutex()) return;
    
    _min_value = min_val;
    _max_value = max_val;
    
    // 現在値を範囲内に制限
    if (_current_value < _min_value) _current_value = _min_value;
    if (_current_value > _max_value) _current_value = _max_value;
    
    give_mutex();
    
    ESP_LOGI(TAG, "📏 値範囲設定: %d - %d", min_val, max_val);
}

// ========================================
// エンコーダ値の更新にゃ
// ========================================
int16_t PimoroniEncoder::update() {
    if (!_initialized || !take_mutex()) {
        return _current_value;
    }
    
    uint8_t raw_count = 0;
    esp_err_t ret = read_register(IOE_REG_ENC_1_COUNT, &raw_count, 1);
    if (ret != ESP_OK) {
        ESP_LOGD(TAG, "⚠️ エンコーダ値読み取り失敗");
        give_mutex();
        return _current_value;
    }
    
    // signed 8bitに変換（-128 to 127）
    int8_t signed_count = (int8_t)raw_count;
    
    // 変化量を計算
    int16_t diff = signed_count - _last_encoder_value;
    
    // オーバーフロー検出と補正
    if (diff > 100) {
        diff -= 256;  // 127→-128へのアンダーフロー
    } else if (diff < -100) {
        diff += 256;  // -128→127へのオーバーフロー
    }
    
    // 変化があった場合のみ更新
    if (diff != 0) {
        int16_t old_value = _current_value;
        _current_value += diff;
        
        // 範囲制限
        if (_current_value < _min_value) _current_value = _min_value;
        if (_current_value > _max_value) _current_value = _max_value;
        
        _last_encoder_value = signed_count;
        _last_update_time = esp_timer_get_time() / 1000;
        
        // エンコーダ変化ログ（重要！）
        ESP_LOGI(TAG, "🎛️ エンコーダ変化: raw=%d, diff=%d, 値=%d→%d", 
                 signed_count, diff, old_value, _current_value);
    }
    
    give_mutex();
    return _current_value;
}

// ========================================
// 現在の値を取得にゃ
// ========================================
int16_t PimoroniEncoder::get_value() const {
    return _current_value;
}

// ========================================
// 値を強制設定にゃ
// ========================================
void PimoroniEncoder::set_value(int16_t val) {
    if (!take_mutex()) return;
    
    _current_value = val;
    
    // 範囲制限
    if (_current_value < _min_value) _current_value = _min_value;
    if (_current_value > _max_value) _current_value = _max_value;
    
    give_mutex();
    
    ESP_LOGI(TAG, "🎯 値強制設定: %d", _current_value);
}

// ========================================
// 生のエンコーダ値取得にゃ
// ========================================
int8_t PimoroniEncoder::get_raw_encoder_value() {
    uint8_t raw_count = 0;
    if (read_register(IOE_REG_ENC_1_COUNT, &raw_count) == ESP_OK) {
        return (int8_t)raw_count;
    }
    return 0;
}

// ========================================
// 簡易LED制御にゃ
// ========================================
void PimoroniEncoder::set_led_simple(uint8_t r, uint8_t g, uint8_t b) {
    if (!_initialized || !take_mutex()) return;
    
    ESP_LOGI(TAG, "🌈 LED設定: R=%d, G=%d, B=%d", r, g, b);
    
    // 複数の方法を試行
    esp_err_t ret_r = write_register(REG_LED_SIMPLE_RED, r, 2);
    esp_err_t ret_g = write_register(REG_LED_SIMPLE_GREEN, g, 2);
    esp_err_t ret_b = write_register(REG_LED_SIMPLE_BLUE, b, 2);
    
    if (ret_r == ESP_OK && ret_g == ESP_OK && ret_b == ESP_OK) {
        ESP_LOGI(TAG, "✅ LED設定成功（簡易制御）");
        _current_r = r;
        _current_g = g;
        _current_b = b;
    } else {
        ESP_LOGW(TAG, "⚠️ LED設定失敗、PWM制御で再試行");
        
        // PWM制御で再試行
        write_register(REG_LED_RED_1, r, 2);
        write_register(REG_LED_GREEN_1, g, 2);
        write_register(REG_LED_BLUE_1, b, 2);
    }
    
    give_mutex();
}

// ========================================
// RGB LED制御（0xRRGGBB形式）にゃ
// ========================================
void PimoroniEncoder::set_led_color(uint32_t color) {
    uint8_t r = (color >> 16) & 0xFF;
    uint8_t g = (color >> 8) & 0xFF;
    uint8_t b = color & 0xFF;
    set_led_simple(r, g, b);
}

// ========================================
// LED消灯にゃ
// ========================================
void PimoroniEncoder::led_off() {
    set_led_simple(0, 0, 0);
}

// ========================================
// LED動作テストにゃ
// ========================================
void PimoroniEncoder::test_led_pattern() {
    if (!_initialized) return;
    
    ESP_LOGI(TAG, "🧪 LEDパターンテスト開始");
    
    // 各色を順番にテスト
    const struct {
        uint8_t r, g, b;
        const char* name;
    } test_colors[] = {
        {255, 0, 0, "赤"},
        {0, 255, 0, "緑"},
        {0, 0, 255, "青"},
        {255, 255, 0, "黄"},
        {255, 0, 255, "マゼンタ"},
        {0, 255, 255, "シアン"},
        {255, 255, 255, "白"},
        {0, 0, 0, "消灯"}
    };
    
    for (int i = 0; i < 8; i++) {
        ESP_LOGI(TAG, "🔴 テスト色: %s", test_colors[i].name);
        set_led_simple(test_colors[i].r, test_colors[i].g, test_colors[i].b);
        vTaskDelay(pdMS_TO_TICKS(1000));  // 1秒待機
    }
    
    ESP_LOGI(TAG, "✅ LEDパターンテスト完了");
}

// ========================================
// デバイス接続確認にゃ
// ========================================
bool PimoroniEncoder::is_device_connected() {
    if (!_initialized || !_i2c_dev_handle) return false;
    
    esp_err_t ret = i2c_master_probe(_i2c_bus_handle, _i2c_address, 1000);
    return (ret == ESP_OK);
}

// ========================================
// エンコーダカウントリセットにゃ
// ========================================
esp_err_t PimoroniEncoder::reset_encoder_count() {
    if (!_initialized || !take_mutex()) {
        return ESP_ERR_INVALID_STATE;
    }
    
    esp_err_t ret = write_register(IOE_REG_ENC_1_COUNT, 0);
    if (ret == ESP_OK) {
        _last_encoder_value = 0;
        ESP_LOGI(TAG, "🔄 エンコーダカウントリセット完了");
    }
    
    give_mutex();
    return ret;
}

// ========================================
// デバッグ情報表示にゃ
// ========================================
void PimoroniEncoder::print_debug_info() {
    ESP_LOGI(TAG, "\n🔍 === エンコーダデバッグ情報 ===");
    ESP_LOGI(TAG, "📡 I2Cアドレス: 0x%02X", _i2c_address);
    ESP_LOGI(TAG, "🔧 初期化状態: %s", _initialized ? "完了" : "未完了");
    ESP_LOGI(TAG, "🔗 デバイス接続: %s", is_device_connected() ? "OK" : "NG");
    ESP_LOGI(TAG, "🎯 現在値: %d (範囲: %d-%d)", _current_value, _min_value, _max_value);
    ESP_LOGI(TAG, "📊 生エンコーダ値: %d", _last_encoder_value);
    ESP_LOGI(TAG, "🌈 現在RGB: R=%d, G=%d, B=%d", _current_r, _current_g, _current_b);
    ESP_LOGI(TAG, "❌ I2Cエラー回数: %lu", (unsigned long)_i2c_error_count);
    ESP_LOGI(TAG, "⏰ 最終更新: %lu ms", (unsigned long)_last_update_time);
    ESP_LOGI(TAG, "================================\n");
}

// ========================================
// レジスタダンプにゃ
// ========================================
void PimoroniEncoder::print_register_dump() {
    if (!_initialized) {
        ESP_LOGW(TAG, "⚠️ デバイスが初期化されていません");
        return;
    }
    
    ESP_LOGI(TAG, "\n📋 === 重要レジスタダンプ ===");
    
    // 重要なレジスタのみを表示
    uint8_t registers[] = {
        0x00,  // INT
        0x11,  // ENC_1_COUNT
        REG_LED_SIMPLE_RED,
        REG_LED_SIMPLE_GREEN,
        REG_LED_SIMPLE_BLUE,
        REG_LED_RED_1,
        REG_LED_GREEN_1,
        REG_LED_BLUE_1,
    };
    
    for (int i = 0; i < sizeof(registers); i++) {
        uint8_t value = 0;
        if (read_register(registers[i], &value, 1) == ESP_OK) {
            ESP_LOGI(TAG, "📌 Reg[0x%02X] = 0x%02X (%d)", 
                     registers[i], value, value);
        } else {
            ESP_LOGW(TAG, "❌ Reg[0x%02X] = READ ERROR", registers[i]);
        }
    }
    
    ESP_LOGI(TAG, "========================\n");
}