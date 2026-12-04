# SortSense-Hardware

> **Status:** In Progress (Oct 2026 - Present)

Modular dual-core ESP32-S3 WROOM CAM (`N16R8`) firmware and host-native unit test suite for the **SortSense Smart Waste Bin**, bridging edge camera/sensor hardware with a local fine-tuned YOLO26n inference server ([SortSense-AI_Backend](https://github.com/SortSense/SortSense-AI_Backend)) and cloud dashboard ([SortSense-Website](https://github.com/SortSense/SortSense-Website)).

---

## Architecture Overview

- **Core 0 (Network & Streaming):** Runs the LwIP TCP/IP stack, non-blocking `WiFiManager` provisioning, an asynchronous HTTP server on port 80 (`ESPAsyncWebServer` + `AsyncTCP`), and a `WebSocketsClient` stream (`WS /ws/vision`).
- **Core 1 (Camera & Peripherals):** Drives the OV5640 DVP camera acquisition pipeline (`camera_handler`), LM393 IR break-beam drop interrupts (`ir_handler`), and peripheral hardware polling.
- **8MB Octal SPI PSRAM Double Buffering:** Allocates two HVGA frame buffers in PSRAM (`CAMERA_FB_IN_PSRAM`, `CAMERA_GRAB_LATEST`) and converts YUV422 frames to JPEG for low-latency WebSocket inference.
- **Interrupt-Driven Drop Verification:** Attaches `FALLING`-edge hardware interrupts (`IRAM_ATTR`) with 500ms per-bin software debouncing across 4 LM393 break-beam sensors to verify physical bin drops via `/internal/verify-drop`, alongside reserved I2C/XSHUT pins for multi-compartment VL53L0X Time-of-Flight fill-level telemetry.
- **Cross-Core Synchronization & RAII:** Uses `SemaphoreHandle_t cameraMutex` and an RAII streaming class (`AsyncCameraResponse`) for safe buffer acquisition and automatic frame/mutex release.
- **Host-Native Unit Tests & Hardware Mocks:** Dual-target `platformio.ini` supporting physical builds (`esp32-s3-devkitc-1`) and deterministic host-native Unity test runs (`pio test -e native`) backed by isolated mock headers in `test/mocks/`.

---

## Repository Structure

```text
├── include/           # Hardware pinout (config.h), camera, IR, network & RAII headers
├── src/               # Dual-core FreeRTOS firmware entry & driver implementations
├── test/              # Host-native Unity test suites and isolated hardware mocks
├── tools/             # Standalone WebSocket test server & frame capture utilities
├── platformio.ini     # Dual-target PlatformIO config (esp32-s3-devkitc-1 & native)
└── PROJECT.md         # Detailed architecture, pinout contracts & milestone logs
```

For full pinout assignments, interface contracts, and milestone details, see [PROJECT.md](PROJECT.md).
