/**
 * @file config.h
 * @brief Hardware pinout, camera parameters, and peripheral reservations for
 * SortSense
 * @target ESP32-S3 WROOM CAM (ESP32-S3-WROOM-1-N16R8) with OV5640 Image Sensor
 *
 * Strict type safety: Enforces fixed-width integer and sizing types (int8_t,
 * uint8_t, uint16_t, uint32_t, size_t) across all constants. Zero raw integer
 * declarations.
 */

#pragma once

#include "esp_camera.h"
#include <stddef.h>
#include <stdint.h>

// =============================================================================
// CAMERA PIN CONFIGURATION (OV5640 / DVP Interface)
// Standard ESP32-S3 CAM 24-Pin DVP Interface
// =============================================================================

/// Power down line (-1 indicates tied permanently to GND on board)
constexpr int8_t CAM_PIN_PWDN = -1;

/// Hardware reset line (-1 indicates tied permanently to 3.3V on board)
constexpr int8_t CAM_PIN_RESET = -1;

/// Master clock output (XCLK) to OV5640
constexpr int8_t CAM_PIN_XCLK = 15;

/// SCCB / I2C Data line (SIOD)
constexpr int8_t CAM_PIN_SIOD = 4;

/// SCCB / I2C Clock line (SIOC)
constexpr int8_t CAM_PIN_SIOC = 5;

/// DVP Data bit 7 (D7 / Y9)
constexpr int8_t CAM_PIN_Y9 = 16;

/// DVP Data bit 6 (D6 / Y8)
constexpr int8_t CAM_PIN_Y8 = 17;

/// DVP Data bit 5 (D5 / Y7)
constexpr int8_t CAM_PIN_Y7 = 18;

/// DVP Data bit 4 (D4 / Y6)
constexpr int8_t CAM_PIN_Y6 = 12;

/// DVP Data bit 3 (D3 / Y5)
constexpr int8_t CAM_PIN_Y5 = 10;

/// DVP Data bit 2 (D2 / Y4)
constexpr int8_t CAM_PIN_Y4 = 8;

/// DVP Data bit 1 (D1 / Y3)
constexpr int8_t CAM_PIN_Y3 = 9;

/// DVP Data bit 0 (D0 / Y2)
constexpr int8_t CAM_PIN_Y2 = 11;

/// Vertical synchronization (VSYNC) from camera
constexpr int8_t CAM_PIN_VSYNC = 6;

/// Horizontal reference (HREF) from camera
constexpr int8_t CAM_PIN_HREF = 7;

/// Pixel clock (PCLK) from camera
constexpr int8_t CAM_PIN_PCLK = 13;

// =============================================================================
// CAMERA ACQUISITION PARAMETERS
// =============================================================================

/// OV5640 master clock frequency (16 MHz default for stable DMA and no FIFO overflow)
/// Choices: 10000000 (10 MHz, lower power/noise), 16000000 (16 MHz, stable DMA), 20000000 (20 MHz, fast mode).
/// How to change: Assign 16000000 to prevent EV-EOF-OVF and DMA ring buffer starvation on OV5640.
/// Why: 16 MHz eliminates DMA FIFO overruns while maintaining crisp 15-20 FPS video streaming.
constexpr uint32_t CAM_XCLK_FREQ_HZ = 16000000;

/// Frame resolution
/// Choices:
///   - FRAMESIZE_QVGA  (320x240): Ultra-fast, lowest latency, minimal memory.
///   - FRAMESIZE_HVGA  (480x320): Balanced default for smooth streaming and edge inference.
///   - FRAMESIZE_VGA   (640x480): Higher detail for vision inference, larger network payload.
///   - FRAMESIZE_SVGA  (800x600): Crisp snapshot captures, lower framerate.
/// How to change: Assign one of the framesize_t enum values above.
/// Why: HVGA delivers an ideal balance between classification accuracy and Wi-Fi streaming speed.
constexpr framesize_t CAM_FRAME_SIZE = FRAMESIZE_HVGA;

/// Image pixel format
/// Choices:
///   - PIXFORMAT_YUV422: (Recommended for OV5640) Deterministic raw 16-bit format (480x320x2).
///                       Reliably captured into 8MB Octal PSRAM via DMA with zero sync/FIFO errors.
///                       Fast hardware-accelerated frame2jpg compression converts to ~25 KB JPEG in ~15 ms.
///   - PIXFORMAT_JPEG:   Hardware compression on sensor. NOTE: OV5640 on ESP32-S3 lacks reliable
///                       internal JPEG engine and causes EV-EOF-OVF DMA overruns or NULL frame buffers.
///   - PIXFORMAT_RGB565: Raw 16-bit RGB format, useful for local TFT display rendering.
/// How to change: Keep PIXFORMAT_YUV422 for stable OV5640 camera acquisition.
/// Why: Completely eliminates null frame returns (EV-EOF-OVF) and stack canary panics.
constexpr pixformat_t CAM_PIXEL_FORMAT = PIXFORMAT_YUV422;

/// JPEG compression quality factor (0-63)
/// Lower numbers yield higher image quality and larger file size.
/// Choices:
///   - 10 to 14: High visual clarity for object detection and fine details.
///   - 15 to 25: Balanced quality and reduced bandwidth for web streaming.
///   - 26 to 40: High compression for congested Wi-Fi networks.
/// How to change: Adjust value between 0 and 63.
/// Why: 12 delivers sharp boundaries for waste identification while keeping frame size under 35 KB.
constexpr uint8_t CAM_JPEG_QUALITY = 12;

/// Frame buffer count in PSRAM
/// Choices: 1 (single buffering, lower PSRAM usage), 2 (double buffering, prevents tearing).
/// How to change: Set to 1 if PSRAM is constrained; keep 2 for concurrent capture and send.
/// Why: Double buffering allows one frame to be streamed while the next is captured by DMA.
constexpr size_t CAM_FB_COUNT = 2;

/// Frame buffer allocation location: 8MB Octal PSRAM
constexpr camera_fb_location_t CAM_FB_LOCATION = CAMERA_FB_IN_PSRAM;

/// Frame grab mode
/// Choices:
///   - CAMERA_GRAB_WHEN_EMPTY: Grabs into DMA only when a buffer is available
///                             and explicitly requested.
///   - CAMERA_GRAB_LATEST:     (Recommended) Continuously grabs into circular double-buffers in PSRAM,
///                             ensuring esp_camera_fb_get() always returns the newest available frame immediately.
/// How to change: Set to CAMERA_GRAB_LATEST to avoid nullptr frame captures during streaming.
/// Why: Keeps DMA active in PSRAM so frames are always ready for WebSocket streaming and snapshots.
constexpr camera_grab_mode_t CAM_GRAB_MODE = CAMERA_GRAB_LATEST;

/// Vertical image flip (1 = invert vertical orientation, 0 = normal)
/// How to change: Set to 1 if camera module is mounted upside down inside the enclosure.
constexpr int8_t CAM_VFLIP = 1;

/// Horizontal image mirror (1 = mirror horizontally, 0 = normal)
/// How to change: Set to 1 to produce a mirrored preview (like a selfie camera).
constexpr int8_t CAM_HMIRROR = 0;

// =============================================================================
// PERIPHERAL PIN ALLOCATION & RESERVATIONS
// Verified zero overlap with Camera, Octal PSRAM, Flash, UART, or USB CDC
// =============================================================================

// Shared I2C Bus for Time-of-Flight Distance Sensors
/// GPIO 47 for SDA, GPIO 21 for SCL (freeing GPIO 48 for onboard WS2812 RGB LED)
constexpr uint8_t PIN_I2C_SDA = 47;
constexpr uint8_t PIN_I2C_SCL = 21;
/// Choices: 100000 (100 kHz Standard Mode), 400000 (400 kHz Fast Mode).
/// Why: 400 kHz minimizes bus transaction latency when reading 4 sensors sequentially.
constexpr uint32_t I2C_BUS_FREQ_HZ = 400000;

// Time-of-Flight Digital Output XSHUT Shutdown Pins
/// Each sensor requires an independent XSHUT pin for sequential I2C address assignment.
constexpr uint8_t PIN_TOF_XSHUT_1 = 1;  ///< Sensor 1 XSHUT (Plastic compartment)
constexpr uint8_t PIN_TOF_XSHUT_2 = 2;  ///< Sensor 2 XSHUT (Paper compartment)
constexpr uint8_t PIN_TOF_XSHUT_3 = 41; ///< Sensor 3 XSHUT (Metal compartment)
constexpr uint8_t PIN_TOF_XSHUT_4 = 42; ///< Sensor 4 XSHUT (General waste compartment)

constexpr uint8_t TOF_SENSOR_COUNT = 4;
constexpr uint8_t TOF_I2C_ADDR_BASE = 0x30; ///< Reassigned dynamically to 0x30..0x33

// Time-of-Flight Calibration and Ranging Constants
/// Default distance in millimeters from sensor lens down to empty bin bottom (yields 0% full).
/// How to calibrate: Run `python3 tools/calibrate_tof.py` with empty bins.
/// Why: Used as default fallback when no bin index is provided.
constexpr uint16_t BIN_EMPTY_MM = 221;

/// Per-bin empty depth calibration in millimeters (measured min of empty bins so noise stays at 0%).
/// Bin 0 (Plastic): 225-234 mm -> 225 mm
/// Bin 1 (Paper):   219-225 mm -> 219 mm
/// Bin 2 (Metal):   163-168 mm -> 163 mm
/// Bin 3 (General): 216-225 mm -> 216 mm
constexpr uint16_t BIN_EMPTY_MM_PER_BIN[TOF_SENSOR_COUNT] = {225, 219, 163, 216};

/// Distance in millimeters from sensor lens down to top trash fill line (yields 100% full).
/// How to calibrate: Minimum recommended is 50 mm to avoid physical contact and optical blind zones.
/// Choices: 50 mm to 100 mm depending on desired overflow margin.
/// Why: When measured distance <= BIN_FULL_MM, calculate_fill_percentage() reports 100%.
constexpr uint16_t BIN_FULL_MM = 50;

/// Telemetry reporting interval in milliseconds (5000 ms = 5 seconds for real-time cloud dashboard)
constexpr uint32_t TOF_REPORT_INTERVAL_MS = 5000;

/// Sensor ranging communication timeout in milliseconds
constexpr uint32_t TOF_TIMEOUT_MS = 500;

/// Sensor measurement timing budget in microseconds (33000 us = 33 ms standard)
constexpr uint32_t TOF_TIMING_BUDGET_US = 33000;

/// Telemetry HTTP POST endpoint path
constexpr const char *TOF_TELEMETRY_PATH = "/api/telemetry/fill-levels";

/// Cloud Website Telemetry URL (matches LAN server port 8000 or Cloud Vercel domain)
constexpr const char *CLOUD_TELEMETRY_URL =
    "https://sort-sense-website.vercel.app/api/telemetry/fill-levels";

// Break-Beam Sensor Inputs (Interrupt Capable)
/// LM393 sensor digital output connections
constexpr uint8_t PIN_IR_BEAM_1 = 14; ///< Plastic chute drop sensor
constexpr uint8_t PIN_IR_BEAM_2 = 38; ///< Paper chute drop sensor
constexpr uint8_t PIN_IR_BEAM_3 = 39; ///< Metal chute drop sensor
constexpr uint8_t PIN_IR_BEAM_4 = 40; ///< General chute drop sensor

constexpr uint8_t IR_BEAM_COUNT = 4;
/// Software debounce window in milliseconds to avoid multiple triggers per single falling object
constexpr uint32_t IR_DEBOUNCE_MS = 500;
constexpr const char *IR_VERIFY_DROP_PATH = "/internal/verify-drop";

// Addressable RGB LED (WS2812 / NeoPixel)
#ifdef PIN_RGB_LED
#undef PIN_RGB_LED
#endif
/// ESP32-S3-DevKitC-1 onboard addressable RGB LED data pin
constexpr uint8_t PIN_RGB_LED = 48;
/// Compatibility alias for onboard WS2812 LED
constexpr uint8_t PIN_WS2812B_DATA = 48;
/// Number of cascaded addressable LEDs (1 for onboard LED, 12 for external ring/strip)
constexpr uint16_t WS2812B_NUM_LEDS = 1;
/// Default brightness scaling (0..255)
constexpr uint8_t RGB_LED_BRIGHTNESS = 64;

/// Demonstration sorting shortcut: Attribute physical drops to last classified bin
constexpr bool DEMO_PITCH_SMART_SORT = true;

// =============================================================================
// SYSTEM & NETWORKING CONFIGURATION CONSTANTS
// =============================================================================

/// Asynchronous HTTP Server listening port
constexpr uint16_t HTTP_SERVER_PORT = 80;

/// Serial communication baud rate (460800 for high-speed grab and monitoring)
constexpr uint32_t SERIAL_BAUD_RATE = 460800;

/// FreeRTOS core assignments
constexpr uint8_t CORE_0_NETWORK = 0;  ///< Core 0: Wi-Fi stack & HTTP server
constexpr uint8_t CORE_1_HARDWARE = 1; ///< Core 1: Camera capture & peripherals

/// FreeRTOS task stack allocations (bytes)
constexpr uint32_t TASK_STACK_NETWORK = 8192;
constexpr uint32_t TASK_STACK_HARDWARE = 8192;

/// FreeRTOS task scheduling priorities
constexpr uint8_t TASK_PRIORITY_NETWORK = 1;
constexpr uint8_t TASK_PRIORITY_HARDWARE = 2;

/// Dynamic Wi-Fi provisioning configuration
constexpr const char *WIFI_AP_NAME = "SortSense-AP";
constexpr uint32_t WIFI_PORTAL_TIMEOUT_SEC = 180;

/// Inter-core camera mutex acquisition timeout (milliseconds)
constexpr uint32_t CAMERA_MUTEX_TIMEOUT_MS = 1000;

// =============================================================================
// WEBSOCKET VISION STREAMING & AI BACKEND CONFIGURATION
// =============================================================================

/// Station identifier for LAN server and cloud telemetry
/// "NTHU-SHUIMU" is the primary registered station in the Supabase production database on Vercel.
constexpr const char *STATION_ID = "NTHU-SHUIMU";

/// Local LAN AI Server IP address or hostname
/// How to set: Update to the IP address of your laptop running the AI Backend server
/// (e.g. check via 'ip addr' or 'ipconfig'). Example: "10.60.220.134" on hotspot.
constexpr const char *WS_HOST = "10.60.220.134";

/// Local LAN AI Server WebSocket port
constexpr uint16_t WS_PORT = 8000;

/// WebSocket endpoint path for binary vision streaming
constexpr const char *WS_PATH = "/ws/vision";

/// Vision frame streaming transmission interval (milliseconds)
/// 500 ms = 2 FPS; lower to 200 ms for 5 FPS if Wi-Fi bandwidth allows
constexpr uint32_t FRAME_INTERVAL_MS = 500;

/// WebSocket automatic reconnect interval (milliseconds)
constexpr uint32_t WS_RECONNECT_INTERVAL_MS = 3000;

/// WebSocket ping/pong heartbeat interval (milliseconds)
constexpr uint32_t WS_HEARTBEAT_INTERVAL_MS = 30000;

/// WebSocket minimum heartbeat ping interval (milliseconds)
constexpr uint32_t WS_HEARTBEAT_MIN_INTERVAL_MS = 10000;

/// WebSocket maximum missed heartbeats before disconnecting
constexpr uint8_t WS_HEARTBEAT_MAX_MISSES = 4;

// Standardized Waste Compartment Bins (0..3)
constexpr int8_t BIN_INDEX_PLASTIC = 0;
constexpr int8_t BIN_INDEX_PAPER = 1;
constexpr int8_t BIN_INDEX_METAL = 2;
constexpr int8_t BIN_INDEX_GENERAL = 3;
constexpr int8_t BIN_INDEX_NONE = -1;

constexpr const char *BIN_NAME_PLASTIC = "plastic";
constexpr const char *BIN_NAME_PAPER = "paper";
constexpr const char *BIN_NAME_METAL = "metal";
constexpr const char *BIN_NAME_GENERAL = "general";

/**
 * @brief Computes container fill percentage from distance measurement in millimeters.
 *
 * Linear interpolation with floor and ceiling clamping:
 * - distance_mm >= BIN_EMPTY_MM: returns 0% (empty container)
 * - distance_mm <= BIN_FULL_MM:  returns 100% (full container)
 * - Between: (BIN_EMPTY_MM - distance_mm) / (BIN_EMPTY_MM - BIN_FULL_MM) * 100
 *
 * @param distance_mm Measured distance from sensor to waste surface in mm
 * @return uint8_t Fill percentage clamped to [0, 100]%
 */
inline uint8_t calculate_fill_percentage(uint16_t distance_mm) {
  if (distance_mm >= BIN_EMPTY_MM) {
    return 0;
  }
  if (distance_mm <= BIN_FULL_MM) {
    return 100;
  }
  const uint32_t span = BIN_EMPTY_MM - BIN_FULL_MM;
  const uint32_t fill_distance = BIN_EMPTY_MM - distance_mm;
  return static_cast<uint8_t>((fill_distance * 100 + span / 2) / span);
}
