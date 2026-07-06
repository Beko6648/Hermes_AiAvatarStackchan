#pragma once

#include <cstddef>
#include <cstdint>

#include <ArduinoJson.h>
#include <SD.h>

class Stream;

namespace aiavatar {

static constexpr size_t kMicBufferSamplesMax = 2048;
static constexpr size_t kMicBase64BufferSize =
    ((kMicBufferSamplesMax * sizeof(int16_t) + 2) / 3) * 4 + 1;
static constexpr size_t kPlaybackChunkSamples = 512;
static constexpr uint8_t kMaxWifiNetworks = 5;
static constexpr uint8_t kMaxVolumeLevels = 8;
static constexpr size_t kInvokePromptMaxLen = 512;

enum class SleepWifiMode : uint8_t {
    Sleep,
    Off,
};

struct WifiNetworkConfig {
    char ssid[64];
    char pass[64];
    char name[64];
    SleepWifiMode sleepWifiMode;
    bool sleepWifiModeConfigured;
};

struct RgbColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

struct Config {
    char wifiSsid[64];
    char wifiPass[64];
    char wsHost[128];
    uint16_t wsPort;
    char wsPath[128];
    char userId[64];
    char channel[32];
    char timezone[48];
    WifiNetworkConfig wifiNetworks[kMaxWifiNetworks];
    uint8_t wifiNetworkCount;

    uint32_t micSampleRate;
    uint8_t micMagnification;
    size_t micBufferSamples;
    int8_t vadThresholdDb;

    size_t playbackQueueDepth;
    size_t playbackStartThreshold;
    uint32_t playbackDrainTimeoutMs;
    uint8_t speakerVolume;
    float audioNormalizeTargetPeak;
    float audioNormalizeMaxGain;
    uint8_t volumeLevels[kMaxVolumeLevels];
    uint8_t volumeLevelCount;

    size_t audioTaskStackSize;
    int audioTaskCore;
    size_t wsTaskStackSize;
    int wsTaskCore;
    uint32_t wsReconnectIntervalMs;
    uint32_t micTxSlowBackoffMs;
    uint32_t micTxFailBackoffMs;
    uint32_t keepaliveIntervalMs;

    uint8_t displayRotation;
    uint8_t displayBrightness;
    bool sleepEnabled;
    uint32_t sleepTimeoutMs;
    uint8_t sleepDisplayBrightness;
    SleepWifiMode sleepWifiMode;
    bool statusOverlayEnabled;
    uint32_t visionPreviewDurationMs;
    RgbColor acceptedLedColor;
    RgbColor toolLedColor;
    uint8_t pttMaxSeconds;
    float pttMinSeconds;
    uint32_t pttHoldThresholdMs;
    int16_t pitchHome;
    bool stackChanAutoAngleSync;
    char nadeInvokePrompt[kInvokePromptMaxLen];
    char visionInvokePrompt[kInvokePromptMaxLen];

    bool fastStartup;
    bool debugLog;

    Config();
    bool loadFromJson(Stream& stream);
    bool loadFromJsonBytes(const uint8_t* data, size_t len);
    bool loadFromSD(const char* path = "/config.json");
};

// ── User Settings (C-button setup screen) ──────────────────────
// Stored on SD card at /settings.json. Independent of config.json.

struct Settings {
    // User-facing values (indices into lookup tables)
    uint8_t brightness;         // 0-4 → {0, 64, 128, 192, 255}
    uint8_t micSensitivity;     // 0=low, 1=medium, 2=high
    uint8_t vadSensitivity;     // 0=low, 1=medium, 2=high
    uint8_t pttHoldMsIndex;     // 0=300, 1=500, 2=1000ms
    uint8_t screenTimeout;      // 0=off, 1=30s, 2=1min, 3=5min

    Settings();

    // Apply settings to a runtime Config
    void applyTo(Config& config) const;

    // Read/Write SD card
    bool loadFromSD();
    bool saveToSD() const;
    static bool resetOnSD();

    // JSON helpers
    bool loadFromJson(JsonDocument& doc);
    bool saveToJson(JsonDocument& doc) const;
};

// Lookup tables
extern const uint8_t kBrightnessValues[5];
extern const uint8_t kMicGainValues[3];
extern const int8_t kVadThresholdValues[3];
extern const uint16_t kPttHoldValues[3];
extern const uint32_t kScreenTimeoutValues[4];
extern const char* kMicLabels[3];
extern const char* kVadLabels[3];
extern const char* kPttLabels[3];
extern const char* kScreenTimeoutLabels[4];

// (VOICEVOX speaker preset list removed — using Kokoro TTS)

}  // namespace aiavatar