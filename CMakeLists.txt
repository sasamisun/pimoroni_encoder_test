# ESP-IDF 5.4 Pimoroniエンコーダテスト用プロジェクト設定にゃ

cmake_minimum_required(VERSION 3.16)

# プロジェクト名設定
set(PROJECT_NAME "pimoroni_encoder_test")

# ESP-IDFのインクルード（必須）
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# プロジェクト定義
project(${PROJECT_NAME})

# コンパイラオプション設定
target_compile_options(${PROJECT_NAME}.elf PRIVATE
    -Wall
    -Wextra
    -Werror=implicit-function-declaration
)

# デバッグ情報追加
set(CMAKE_BUILD_TYPE Debug)