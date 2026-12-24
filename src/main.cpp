/**
 * @file main.cpp
 * @brief System startup, dual-core FreeRTOS task scheduling, non-blocking
 * Wi-Fi, AI WebSocket vision streaming, and peripheral control for SortSense.
 * @target ESP32-S3 WROOM CAM (N16R8) with OV5640 Camera
 */

#include <Arduino.h>
#include <cstddef>
#include <cstdint>
#include <new>

#include <WiFiManager.h>
#include <esp_camera.h>
#include <esp_heap_caps.h>
#include <img_converters.h>

#include "camera_handler.h"
#include "config.h"
#include "ir_handler.h"
#include "led_handler.h"
#include "network_handler.h"
#include "tof_handler.h"

// =============================================================================
// FREERTOS CONFIGURATION & SYSTEM CONSTANTS
// =============================================================================
constexpr TickType_t NETWORK_LOOP_DELAY = pdMS_TO_TICKS(10);
constexpr TickType_t HARDWARE_LOOP_DELAY = pdMS_TO_TICKS(50);
constexpr TickType_t CAMERA_MUTEX_TIMEOUT =
    pdMS_TO_TICKS(CAMERA_MUTEX_TIMEOUT_MS);

// =============================================================================
// GLOBAL INSTANCES & SYNCHRONIZATION PRIMITIVES
// =============================================================================
static SemaphoreHandle_t cameraMutex = nullptr;
static TaskHandle_t networkTaskHandle = nullptr;
static TaskHandle_t hardwareTaskHandle = nullptr;

static WiFiManager wm;
static int8_t s_lastClassifiedBin = BIN_INDEX_NONE;

// =============================================================================
// AI CLASSIFICATION HOOK
// =============================================================================
void onClassificationReceived(int binIndex, const char *category,
                              float confidence) {
  s_lastClassifiedBin = static_cast<int8_t>(binIndex);
  Serial.printf("[Vision Callback] Classified as %s (Bin %d, conf: %.2f)\n",
                category, binIndex, confidence);
  led_set_category(s_lastClassifiedBin);
}

// =============================================================================
// FREERTOS TASK IMPLEMENTATIONS
// =============================================================================
/**
 * @brief Core 0 Task: Servicing WiFiManager captive portal and network state.
 */
void networkTask(void *pvParameters) {
  (void)pvParameters;
  Serial.println("[NetworkTask] Started on Core 0");

  bool previousConnectedState = false;

  for (;;) {
    // Service non-blocking captive portal DNS & HTTP requests
    wm.process();

    bool currentConnectedState = (WiFi.status() == WL_CONNECTED);

    // State transition: Wi-Fi connection established
    if (currentConnectedState && !previousConnectedState) {
      previousConnectedState = true;
      Serial.print("[WiFi] Connected! Assigned IP: ");
      Serial.println(WiFi.localIP());
    }
    // State transition: Wi-Fi connection lost
    else if (!currentConnectedState && previousConnectedState) {
      previousConnectedState = false;
      Serial.println("[WiFi] Connection lost. Attempting reconnection...");
    }

    // Service WebSocket client events when Wi-Fi is connected
    if (currentConnectedState) {
      network_loop();
    }

    // Cooperative yield to reset Core 0 Task Watchdog Timer (TWDT)
    vTaskDelay(NETWORK_LOOP_DELAY);
  }
}

/**
 * @brief Core 1 Task: Hardware acquisition, sensor polling, and peripheral
 * control.
 */
void hardwareTask(void *pvParameters) {
  (void)pvParameters;
  Serial.println("[HardwareTask] Started on Core 1");

  for (;;) {
    // Hardware task loop - handles sensor polling and peripheral control
    vTaskDelay(HARDWARE_LOOP_DELAY);
  }
}

// =============================================================================
// SYSTEM ENTRY POINTS (SETUP & LOOP)
// =============================================================================
void setup(void) {
  // Initialize Serial console for USB CDC / UART output
  Serial.begin(SERIAL_BAUD_RATE);
  delay(1000); // Allow serial connection to stabilize on boot
  Serial.println("\n=== SortSense ESP32-S3 Firmware Initializing ===");

  // Create mutual exclusion semaphore for thread-safe camera access
  cameraMutex = xSemaphoreCreateMutex();
  if (cameraMutex == nullptr) {
    Serial.println("[FATAL] Failed to create cameraMutex! Halting.");
    while (true) {
      vTaskDelay(pdMS_TO_TICKS(1000));
    }
  }

  // Initialize visual UX LED subsystem
  led_init();

  // Configure WiFiManager in non-blocking mode
  Serial.println("[Init] Initializing WiFiManager (non-blocking)...");
  wm.setConfigPortalBlocking(false);
  wm.setConfigPortalTimeout(WIFI_PORTAL_TIMEOUT_SEC);

  bool connected = wm.autoConnect(WIFI_AP_NAME);
  if (connected) {
    Serial.print("[WiFi] Connected to configured AP. IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("[WiFi] Starting non-blocking connection / captive portal "
                   "'SortSense-AP'...");
  }

  // Initialize Camera Driver AFTER initial Wi-Fi setup to avoid DMA contention
  Serial.println("[Init] Initializing OV5640 Camera Driver...");
  esp_err_t camErr = camera_init();
  if (camErr != ESP_OK) {
    Serial.printf("[WARN] Camera initialization failed (0x%x). Operating in "
                  "degraded mode.\n",
                  camErr);
  } else {
    Serial.println("[Init] OV5640 Camera initialized successfully.");
    // Warm up sensor and discard initial settling frames
    for (uint8_t i = 0; i < 3; ++i) {
      camera_fb_t *warmup_fb = camera_acquire_frame();
      if (warmup_fb != nullptr) {
        camera_release_frame(warmup_fb);
      }
    }
  }

  // Initialize WebSocket vision client & register AI classification callback
  char wsPath[64];
  snprintf(wsPath, sizeof(wsPath), "%s?station_id=%s", WS_PATH, STATION_ID);
  Serial.printf("[Init] Initializing WebSocket client for %s:%u%s...\n",
                WS_HOST, WS_PORT, wsPath);
  esp_err_t netErr = network_init(WS_HOST, WS_PORT, wsPath);
  if (netErr != ESP_OK) {
    Serial.printf("[WARN] network_init failed: 0x%x\n", netErr);
  }
  network_register_classification_callback(onClassificationReceived);

  // Initialize LM393 IR break-beam sensor interrupt subsystem
  ir_init();

  // Initialize 4x VL53L0X Time-of-Flight distance sensor subsystem
  Serial.println("[Init] Initializing Time-of-Flight Fill Sensors...");
  esp_err_t tofErr = tof_init();
  if (tofErr != ESP_OK) {
    Serial.printf("[WARN] ToF initialization returned 0x%x (partial or no sensors connected).\n",
                  tofErr);
  }

  // Pin FreeRTOS tasks to specific processor cores
  BaseType_t netTaskStatus = xTaskCreatePinnedToCore(
      networkTask, "NetworkTask", TASK_STACK_NETWORK, nullptr,
      TASK_PRIORITY_NETWORK, &networkTaskHandle, CORE_0_NETWORK);

  BaseType_t hwTaskStatus = xTaskCreatePinnedToCore(
      hardwareTask, "HardwareTask", TASK_STACK_HARDWARE, nullptr,
      TASK_PRIORITY_HARDWARE, &hardwareTaskHandle, CORE_1_HARDWARE);

  if (netTaskStatus != pdPASS || hwTaskStatus != pdPASS) {
    Serial.println("[ERROR] Failed to schedule one or more FreeRTOS tasks!");
  } else {
    Serial.println("[Init] FreeRTOS dual-core tasks scheduled successfully.");
  }

  Serial.println("=== SortSense Initialization Complete ===");
  Serial.printf("[SYSTEM] Send 'c' or 's' to snapshot, 't' for ToF fill levels at %u baud.\n",
                SERIAL_BAUD_RATE);
}

void loop(void) {
  const unsigned long currentMillis = millis();

  // Update LED animations (idle breathing or drop flash recovery)
  led_loop();

  // Frame streaming to AI server over WebSocket
  static unsigned long lastStreamTime = 0;
  static uint32_t streamFrameCount = 0;
  if (currentMillis - lastStreamTime >= FRAME_INTERVAL_MS) {
    lastStreamTime = currentMillis;

    if (network_is_connected()) {
      if (cameraMutex != nullptr &&
          xSemaphoreTake(cameraMutex, CAMERA_MUTEX_TIMEOUT) == pdTRUE) {
        camera_fb_t *fb = camera_acquire_frame();
        if (fb != nullptr) {
          uint8_t *jpg_buf = nullptr;
          size_t jpg_len = 0;
          bool allocated = false;

          if (fb->format == PIXFORMAT_JPEG) {
            jpg_buf = fb->buf;
            jpg_len = fb->len;
          } else {
            if (frame2jpg(fb, CAM_JPEG_QUALITY, &jpg_buf, &jpg_len)) {
              allocated = (jpg_buf != nullptr);
            }
          }

          if (jpg_buf != nullptr && jpg_len > 0) {
            if (network_send_frame(jpg_buf, jpg_len)) {
              streamFrameCount++;
              if (streamFrameCount % 10 == 1) {
                Serial.printf("[Camera Stream] Streaming live frame #%u (%u KB) to AI backend\n",
                              streamFrameCount, static_cast<uint32_t>(jpg_len / 1024));
              }
            }
            if (allocated) {
              free(jpg_buf);
            }
          }
          camera_release_frame(fb);
        }
        xSemaphoreGive(cameraMutex);
      }
    }
  }

  // Poll for LM393 IR break-beam trash drop events
  int droppedBin = -1;
  if (ir_poll_drop_event(&droppedBin)) {
    if (WiFi.status() == WL_CONNECTED) {
      int8_t targetBin = static_cast<int8_t>(droppedBin);
      if (DEMO_PITCH_SMART_SORT && s_lastClassifiedBin != BIN_INDEX_NONE) {
        targetBin = s_lastClassifiedBin;
      }
      const char *binName = (targetBin == BIN_INDEX_PLASTIC)   ? BIN_NAME_PLASTIC
                            : (targetBin == BIN_INDEX_PAPER)   ? BIN_NAME_PAPER
                            : (targetBin == BIN_INDEX_METAL)   ? BIN_NAME_METAL
                            : (targetBin == BIN_INDEX_GENERAL) ? BIN_NAME_GENERAL
                                                                : "unknown";
      Serial.printf(
          "[IR SENSOR] *** TRASH DROP DETECTED *** Compartment: %d (%s)!\n",
          targetBin, binName);
      led_flash_drop_confirmed();
      ir_send_verify_drop(targetBin);
    }
  }

  // Periodic ToF fill level telemetry dispatch
  static unsigned long lastTofTime = 0;
  if (currentMillis - lastTofTime >= TOF_REPORT_INTERVAL_MS) {
    lastTofTime = currentMillis;
    uint8_t fillLevels[TOF_SENSOR_COUNT] = {0};
    if (tof_read_all_fill_levels(fillLevels)) {
      tof_send_telemetry(fillLevels);
      bool anyFull = false;
      for (uint8_t i = 0; i < TOF_SENSOR_COUNT; ++i) {
        if (fillLevels[i] >= 90) {
          anyFull = true;
          break;
        }
      }
      led_set_full_warning(anyFull);
    }
  }

  // High-speed Serial photo grab & manual ToF command listener
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'c' || c == 's') {
      if (cameraMutex != nullptr &&
          xSemaphoreTake(cameraMutex, pdMS_TO_TICKS(1000) && false) == pdTRUE) {
        camera_fb_t *fb = camera_acquire_frame();
        if (fb != nullptr) {
          const uint8_t *jpg_data = nullptr;
          size_t jpg_size = 0;
          uint8_t *allocated_jpg = nullptr;

          if (fb->format == PIXFORMAT_JPEG) {
            jpg_data = fb->buf;
            jpg_size = fb->len;
          } else {
            bool ok =
                frame2jpg(fb, CAM_JPEG_QUALITY, &allocated_jpg, &jpg_size);
            if (ok && allocated_jpg != nullptr) {
              jpg_data = allocated_jpg;
            }
          }

          if (jpg_data != nullptr && jpg_size > 0) {
            Serial.println("---BEGIN_PHOTO---");
            static const char b64_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefgh"
                                            "ijklmnopqrstuvwxyz0123456789+/";
            for (size_t i = 0; i < jpg_size; i += 3) {
              uint32_t a = (i < jpg_size) ? jpg_data[i] : 0;
              uint32_t b = (i + 1 < jpg_size) ? jpg_data[i + 1] : 0;
              uint32_t c_byte = (i + 2 < jpg_size) ? jpg_data[i + 2] : 0;
              uint32_t triple = (a << 16) + (b << 8) + c_byte;
              Serial.print(b64_chars[(triple >> 18) & 0x3F]);
              Serial.print(b64_chars[(triple >> 12) & 0x3F]);
              Serial.print((i + 1 < jpg_size) ? b64_chars[(triple >> 6) & 0x3F]
                                              : '=');
              Serial.print((i + 2 < jpg_size) ? b64_chars[triple & 0x3F] : '=');
              if ((i / 3) % 18 == 17)
                Serial.println();
            }
            Serial.println("\n---END_PHOTO---");
            if (allocated_jpg != nullptr) {
              free(allocated_jpg);
            }
          } else {
            Serial.println("[ERROR] Failed to obtain JPEG image!");
          }
          camera_release_frame(fb);
        } else {
          Serial.println("[ERROR] camera_acquire_frame failed!");
        }
        xSemaphoreGive(cameraMutex);
      } else {
        Serial.println("[ERROR] Camera mutex busy!");
      }
    } else if (c == 't' || c == 'T') {
      Serial.println("\n--- LIVE TOF SENSOR READING ---");
      uint8_t fillLevels[TOF_SENSOR_COUNT] = {0};
      tof_read_all_fill_levels(fillLevels);
      for (uint8_t i = 0; i < TOF_SENSOR_COUNT; ++i) {
        uint16_t dist = tof_read_distance_mm(i);
        Serial.printf("  Bin %u (%s): %u mm -> %u%% full (Active: %s)\n",
                      i, (i == 0 ? "Plastic" : i == 1 ? "Paper" : i == 2 ? "Metal" : "General"),
                      dist, fillLevels[i], tof_is_sensor_active(i) ? "YES" : "NO");
      }
      Serial.println("--------------------------------\n");
    }
  }

  // Yield execution slice to idle task and watchdog on Core 1
  vTaskDelay(pdMS_TO_TICKS(20));
}