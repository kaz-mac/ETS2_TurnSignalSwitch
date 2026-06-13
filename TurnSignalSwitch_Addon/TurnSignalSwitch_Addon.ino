/* 
  Turn Signal Switch & Blinker for Handle Controller
  ハンコン用ウィンカー & レバー 
    for M5Stack VoiceS3R (ESP32-S3)
    for M5Stack AtomS3 Lite (ESP32-S3)

  Copyright (c) 2026 Kaz  (https://akibabara.com/blog/)
  Released under the MIT license.
  see https://opensource.org/licenses/MIT

  想定するゲーム
  ・Euro Track Simurator 2でBLEコントローラーとして使用可能
    （ウィンカー、シフト(D,N,Rのみ)、ハザードor任意ボタン）
  ・Forza Horizon 6でフェイク ウィンカーとして使用可能
    （ただの飾り。ゲームには何も関係しない）

  参考ページ
  WAVファイル変換
    https://lang-ship.com/tools/wav2data/
*/
#include <M5Unified.h>
#include <esp_timer.h>
#include <BleGamepad.h>

// 基本設定
#define PLAY_SOUND  true    // ウインカーの音を再生する
#define USE_HAZARD  true    // 本体ボタンをハザードにする

// サウンド設定
#include "sound_data1.h"
#include "sound_data2.h"
#define SOUND_VOLUME 64    // 音量（推薦64、それ以上は危険）
uint32_t SAMPLE_RATE = 48000;  // サンプリングレート
uint32_t INTERVAL_MS = 341;  // オンの音とオフの音の周期

// GPIO設定
#define GPIO_WINKER_LEFT  8   // ウィンカーレバー・左
#define GPIO_WINKER_RIGHT 7   // ウィンカーレバー・右
#define GPIO_GEAR_FORWARD 6   // シフトレバー・前
#define GPIO_GEAR_BACK    5   // シフトレバー・後
#define GPIO_LED_LEFT    38   // LED・左
#define GPIO_LED_RIGHT   39   // LED・右

// ゲームパッドの割り当て
#define BTN_WINKER_LEFT   BUTTON_16
#define BTN_WINKER_RIGHT  BUTTON_15
#define BTN_GEAR_FORWARD  BUTTON_14
#define BTN_GEAR_BACK     BUTTON_13
#define BTN_TRAILER_SW    BUTTON_12

// デバッグに便利なマクロ定義 -- M5.Log置き換えver --------
// 参考ページ https://github.com/lovyan03/M5Unified_HandsOn/blob/main/sample_code/Log1.cpp
#define sp(x) M5.Log.println(String(x).c_str())
#define spn(x) M5.Log.print(String(x).c_str())
#define spp(k,v) M5.Log.println(String(String(k)+"="+String(v)).c_str())
#define spf(fmt, ...) M5.Log.printf(fmt, __VA_ARGS__)
#define array_length(x) (sizeof(x) / sizeof(x[0]))
#define array_length(x) (sizeof(x) / sizeof(x[0]))

// インスタンス
BleGamepad bleGamepad("ETS2 Turnsignal Switch", "Kaz", 100);  // BLEの設定
BleGamepadConfiguration config;
static esp_timer_handle_t timer1 = nullptr;

// グローバル
bool connlast = false;
int winker_exec = 0;
int winker_last = 0;
int gear_last = 0;
bool hazard = false;
bool led = false;


// タイマー: LEDの点滅とサウンドの再生
static void blinkCallback(void* arg) {
  (void)arg;

  // LEDの点滅
  led = !led;
  if (winker_exec == 1 || winker_exec == 3) {
    digitalWrite(GPIO_LED_LEFT, led ? HIGH : LOW);
  }
  if (winker_exec == 2 || winker_exec == 3) {
    digitalWrite(GPIO_LED_RIGHT, led ? HIGH : LOW);
  }

  // サウンドの再生
  if (PLAY_SOUND) {
    M5.Speaker.stop();
    if (led) {
      M5.Speaker.playRaw(wav_on, sizeof(wav_on), SAMPLE_RATE, false, 1, -1, true);
    } else {
      M5.Speaker.playRaw(wav_off, sizeof(wav_off), SAMPLE_RATE, false, 1, -1, true);
    }
  }
}

// LEDの点滅とサウンドの再生 開始
void startBlink(int winker) {
  led = false;
  winker_exec = winker;
  blinkCallback(nullptr);
  esp_timer_start_periodic(timer1, INTERVAL_MS * 1000ULL);
}

// LEDの点滅とサウンドの再生 終了
void stopBlink() {
  esp_timer_stop(timer1);
  if (led && PLAY_SOUND) {
    M5.Speaker.playRaw(wav_off, sizeof(wav_off), SAMPLE_RATE, false, 1, -1, true);
  }
  led = false;
  digitalWrite(GPIO_LED_LEFT, LOW);
  digitalWrite(GPIO_LED_RIGHT, LOW);
}


// 初期化
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  sp("Start");

  // GPIO設定
  pinMode(GPIO_WINKER_LEFT, INPUT_PULLDOWN);
  pinMode(GPIO_WINKER_RIGHT, INPUT_PULLDOWN);
  pinMode(GPIO_GEAR_FORWARD, INPUT_PULLDOWN);
  pinMode(GPIO_GEAR_BACK, INPUT_PULLDOWN);
  pinMode(GPIO_LED_LEFT, OUTPUT);
  pinMode(GPIO_LED_RIGHT, OUTPUT);
  digitalWrite(GPIO_LED_LEFT, LOW);
  digitalWrite(GPIO_LED_RIGHT, LOW);

  // スピーカーの設定
  if (PLAY_SOUND) { 
    M5.Speaker.setVolume(SOUND_VOLUME);
  }

  // BLE GamePadの設定
  config.setButtonCount(16);
  config.setHatSwitchCount(0);
  config.setWhichAxes(true,true,true,true,true,true,true,true);
  bleGamepad.begin(&config);
  // bleGamepad.begin();   // configを使うとなぜか反応なくなるのでデフォルトで使用

  // タイマーの設定
  const esp_timer_create_args_t cycleTimerArgs = {
    .callback = &blinkCallback,
    .name = "cycle",
  };
  esp_timer_create(&cycleTimerArgs, &timer1);

  delay(1000);
}

// ループ
void loop() {
  M5.update();

  // BLEの接続状態
  bool connected = bleGamepad.isConnected();
  if (connected != connlast) {
    if (connected) {
      sp("BLE connected!");
      bleGamepad.setAxes(16384,16384,16384,16384,16384,16384,16384,16384);
    } else sp("BLE disconnected!");
  }
  connlast = connected;

  // ウィンカーレバー
  if (digitalRead(GPIO_WINKER_LEFT) && winker_last != 1) {
    // 左
    if (connected) {
      bleGamepad.press(BTN_WINKER_LEFT);
      bleGamepad.release(BTN_WINKER_RIGHT);
    }
    sp("Winker: LEFT");
    winker_last = 1;
    if (!hazard) {
      startBlink(winker_last);
    }

  } else if (digitalRead(GPIO_WINKER_RIGHT) && winker_last != 2) {
    // 右
    if (connected) {
      bleGamepad.release(BTN_WINKER_LEFT);
      bleGamepad.press(BTN_WINKER_RIGHT);
    }
    sp("Winker: RIGHT");
    winker_last = 2;
    if (!hazard) {
      startBlink(winker_last);
    }

  } else if (!digitalRead(GPIO_WINKER_LEFT) && !digitalRead(GPIO_WINKER_RIGHT) && winker_last != 0) {
    // オフ
    if (connected) {
      if (winker_last == 1) bleGamepad.release(BTN_WINKER_LEFT);
      else bleGamepad.release(BTN_WINKER_RIGHT);
    }
    sp("Winker: OFF");
    winker_last = 0;
    if (!hazard) {
      stopBlink();
    }
  }

  // シフトレバー
  if (digitalRead(GPIO_GEAR_FORWARD) && gear_last != 1) {
    // 前
    if (connected) {
      bleGamepad.press(BTN_GEAR_FORWARD);
      bleGamepad.release(BTN_GEAR_BACK);
    }
    sp("Gear: FORWARD");
    gear_last = 1;

  } else if (digitalRead(GPIO_GEAR_BACK) && gear_last != 2) {
    // 後
    if (connected) {
      bleGamepad.release(BTN_GEAR_FORWARD);
      bleGamepad.press(BTN_GEAR_BACK);
    }
    sp("Gear: BACK");
    gear_last = 2;

  } else if (!digitalRead(GPIO_GEAR_FORWARD) && !digitalRead(GPIO_GEAR_BACK) && gear_last != 0) {
    // オフ
    if (connected) {
      bleGamepad.release(BTN_GEAR_FORWARD);
      bleGamepad.release(BTN_GEAR_BACK);
    }
    sp("Gear: NEUTRAL");
    gear_last = 0;
  }

  // トレーラーの連結（ボタン短押し）
  if (M5.BtnA.wasReleased()) {
    if (connected) {
      bleGamepad.press(BTN_TRAILER_SW);
      delay(50);
      bleGamepad.release(BTN_TRAILER_SW);
    }
    sp("Trailer: press");
    // ハザード用ボタンとして使う場合
    if (USE_HAZARD) {
      hazard = !hazard;
      if (hazard) {
        winker_last = 3;
        startBlink(winker_last);
      } else {
        winker_last = 0;
        stopBlink();
      }
    }
  }

  // 状態の強制リセット（ボタン長押し2秒）
  if (M5.BtnA.pressedFor(2000)) {
    if (winker_last || hazard) {
      stopBlink();
    }
    winker_last = 0;
    gear_last = 0;
    hazard = 0;
    sp("RESET!!!");
    if (! connected) {
      sp("debug: no connect");
    }
    delay(1000);
  }

  delay(10);
}


