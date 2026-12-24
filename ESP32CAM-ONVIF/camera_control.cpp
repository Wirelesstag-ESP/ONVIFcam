#include <Arduino.h>
#include "camera_control.h"
#define CAM_TASK_STACK_SIZE 16384
#include "esp_camera.h"
#include "config.h"
#include "board_config.h"
#if PTZ_ENABLED
#include <ESP32Servo.h>
Servo servoPan;   // Match names used in web_config.cpp
Servo servoTilt;  // Match names used in web_config.cpp
#endif

static bool cameraReady = false;

bool camera_is_ready() {
  return cameraReady && esp_camera_sensor_get() != nullptr;
}

bool camera_init() {
  cameraReady = false;
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  
  // Use board-specific pin definitions from board_config.h
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.pixel_format = PIXFORMAT_JPEG;
#if defined(BOARD_WT32_ETH01)
  // esp32-camera f0bb429 skips LEDC output for pin_xclk < 0, but still
  // passes xclk_freq_hz to the sensor and capture configuration.
  config.xclk_freq_hz = 24000000;
  config.frame_size = FRAMESIZE_QVGA;
  config.jpeg_quality = 12;
  config.fb_count = 1;
  config.fb_location = CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  Serial.println(F("[INFO] WT32: external 24MHz clock, QVGA JPEG, 1 DRAM buffer"));
#else
  config.xclk_freq_hz = 20000000;
  if(psramFound()){
    config.frame_size = FRAMESIZE_VGA; // 640x480 - Rock Solid Stability for NVRs
    config.jpeg_quality = 12;          // High quality (lower num)
    config.fb_count = 2;
    Serial.println(F("[INFO] PSRAM found. Using VGA (640x480) and 2 Frame Buffers"));
  } else {
    config.frame_size = FRAMESIZE_VGA; // Non-PSRAM cannot do HD well, fallback to SVGA
    config.jpeg_quality = 12;
    config.fb_count = 1;
    Serial.println(F("[WARN] No PSRAM. Using VGA and 1 Frame Buffer"));
  }
  
#endif
  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("[ERROR] Camera init failed: 0x%x\n", err);
    return false;
  }
  Serial.println("[INFO] Camera initialized.");
  
  sensor_t *s = esp_camera_sensor_get();
  if (s == nullptr) {
      Serial.println(F("[ERROR] Camera initialized without an available sensor"));
      esp_camera_deinit();
      return false;
  }
  if (s != nullptr) {
      s->set_brightness(s, 0);
      s->set_saturation(s, 0);
      s->set_gainceiling(s, (gainceiling_t)2);
      s->set_colorbar(s, 0);
      s->set_whitebal(s, 1);
      s->set_gain_ctrl(s, 1);
      s->set_exposure_ctrl(s, 1);
      s->set_hmirror(s, 0);
      s->set_vflip(s, 0);
  }
  
  if (FLASH_LED_ENABLED) {
    init_flash_led();
  }
  
  #if PTZ_ENABLED
    ptz_init();
  #endif

  cameraReady = true;
  return true;
}

void init_flash_led() {
    if (FLASH_LED_PIN < 0) return;
    pinMode(FLASH_LED_PIN, OUTPUT);
    digitalWrite(FLASH_LED_PIN, FLASH_LED_INVERT ? HIGH : LOW); // Off by default
}

void set_flash_led(bool on) {
    if (!FLASH_LED_ENABLED || FLASH_LED_PIN < 0) return;
    int state = on ? HIGH : LOW;
    if (FLASH_LED_INVERT) state = !state;
    digitalWrite(FLASH_LED_PIN, state);
}

#if PTZ_ENABLED
void ptz_init() {
    // Basic Servo init
    if (SERVO_PAN_PIN >= 0) {
        servoPan.setPeriodHertz(50);
        servoPan.attach(SERVO_PAN_PIN, 500, 2400);
    }
    if (SERVO_TILT_PIN >= 0) {
        servoTilt.setPeriodHertz(50);
        servoTilt.attach(SERVO_TILT_PIN, 500, 2400);
    }
    
    // Center alignment
    if (SERVO_PAN_PIN >= 0) servoPan.write(90);
    if (SERVO_TILT_PIN >= 0) servoTilt.write(90);
    Serial.println("[INFO] PTZ Servos initialized.");
}

// x, y are -1.0 to 1.0 (ONVIF standard usually) or 0.0 to 1.0
// We'll assume input 0.0 to 1.0 for absolute move
void ptz_set_absolute(float x, float y) {
    int panAngle = (int)(x * 180.0f);
    int tiltAngle = (int)(y * 180.0f);
    
    // Constrain
    if (panAngle < 0) panAngle = 0; if (panAngle > 180) panAngle = 180;
    if (tiltAngle < 0) tiltAngle = 0; if (tiltAngle > 180) tiltAngle = 180;
    
    if (SERVO_PAN_PIN >= 0) servoPan.write(panAngle);
    if (SERVO_TILT_PIN >= 0) servoTilt.write(tiltAngle);
}

// Simple step move for continuous simulation
void ptz_move(float x_speed, float y_speed) {
    // Read current? Servo libs don't usually read back position easily.
    // We'll skip continuous move logic for now and stick to Absolute or Presets
    // since we don't track state well without a wrapper class.
}
#endif

