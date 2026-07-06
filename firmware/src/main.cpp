#include <Arduino.h>
#include <M5Unified.h>
#include <WiFi.h>

#include "AIAvatarStackChan.h"

static aiavatar::Config config;
static aiavatar::ResourceProvider resources;
static aiavatar::AIAvatar avatar;

// ── Debug overlay state ──
static bool debugEnabled = false;
static uint32_t lastDebugLogMs = 0;
static uint32_t lastDebugDisplayMs = 0;

// ── B-button tap toggles debug overlay ──
static bool onDebugTap(int16_t x, int16_t y) {
    // B button virtual area: x:124-196, y:190-240
    if (x >= 124 && x < 196 && y >= 190 && y < 240) {
        debugEnabled = !debugEnabled;
        Serial.printf("[Main] debug overlay %s\n", debugEnabled ? "ON" : "OFF");
        avatar.display().setDirty();
        return true;  // consumed
    }
    return false;
}

// ── Debug overlay rendering ──
static void onDebugOverlay(LGFX_Sprite* canvas) {
    if (!debugEnabled) return;

    // Semi-transparent dark background
    canvas->fillRect(0, 0, 320, 120, 0x2104);

    canvas->setTextSize(1);
    canvas->setTextColor(TFT_GREEN);

    char buf[64];
    int line = 0;

    canvas->setCursor(4, 4 + line * 10);
    canvas->print("=== DEBUG ===");
    line++;

    // WS status + session ID
    snprintf(buf, sizeof(buf), "WS: %s | SID: %.8s..",
             avatar.isConnected() ? "OK" : "OFF",
             avatar.websocket().sessionId());
    canvas->setCursor(4, 4 + line * 10);
    canvas->print(buf);
    line++;

    // Speaker state + queue
    snprintf(buf, sizeof(buf), "SPK: %s | q: %u",
             avatar.speaker().isPlaying() ? "PLAY" : "STOP",
             avatar.speaker().queuedSamples());
    canvas->setCursor(4, 4 + line * 10);
    canvas->print(buf);
    line++;

    // RMS + Peak
    snprintf(buf, sizeof(buf), "Rms: %.4f | Peak: %.4f",
             (double)avatar.speaker().lastChunkRms(),
             (double)avatar.speaker().lastChunkPeak());
    canvas->setCursor(4, 4 + line * 10);
    canvas->print(buf);
    line++;

    // Sample rate
    snprintf(buf, sizeof(buf), "SRate: %u", avatar.speaker().sampleRate());
    canvas->setCursor(4, 4 + line * 10);
    canvas->print(buf);
    line++;

    // Heap + PSRAM
    snprintf(buf, sizeof(buf), "Heap: %u | Psram: %u",
             ESP.getFreeHeap(), ESP.getFreePsram());
    canvas->setCursor(4, 4 + line * 10);
    canvas->print(buf);
    line++;

    // WiFi RSSI
    snprintf(buf, sizeof(buf), "WiFi: %d dBm", WiFi.RSSI());
    canvas->setCursor(4, 4 + line * 10);
    canvas->print(buf);
    line++;

    // Server processing
    snprintf(buf, sizeof(buf), "SrvProc: %s",
             avatar.isServerProcessing() ? "ON" : "OFF");
    canvas->setCursor(4, 4 + line * 10);
    canvas->print(buf);
    line++;

    // Mic state
    snprintf(buf, sizeof(buf), "Mic: %s",
             avatar.isMicMuted() ? "MUTED" : "LIVE");
    canvas->setCursor(4, 4 + line * 10);
    canvas->print(buf);
    line++;
}

void setup() {
    Serial.begin(115200);
    uint32_t serialStart = millis();
    while (!Serial && millis() - serialStart < 3000) {
        delay(10);
    }
    delay(300);
    Serial.println();
    Serial.println("[Main] boot");

    auto m5cfg = M5.config();
    M5.begin(m5cfg);
    Serial.println("[Main] M5 initialized");
    Serial.printf("[Main] heap=%u psram=%u\n", ESP.getFreeHeap(), ESP.getFreePsram());

    if (resources.beginSD(GPIO_NUM_4)) {
        Serial.println("[Main] SD mounted");
        resources.loadConfig(config);
    } else {
        Serial.println("[Main] SD not available; using built-in defaults");
    }

    if (config.wsHost[0] == '\0') {
        Serial.println("[Main] WS host is empty; check /config.json");
        while (true) delay(1000);
    }

    // Uncomment to show the neutral face and start PTT recording as early as possible.
    // Tradeoff: blink, mouth sprites, speaker, WebSocket, and other assets become ready gradually after boot.
    // config.fastStartup = true;

    // Remove `avatar.useStackChan()` if you want to run CoreS3 without Stack-chan hardware
    avatar.useStackChan();

    // Register debug overlay callbacks
    avatar.systemUI().onUnhandledTap(onDebugTap);
    avatar.onOverlay(onDebugOverlay);

    if (!avatar.begin(config, resources)) {
        Serial.println("[Main] AIAvatar init failed");
        while (true) delay(1000);
    }
}

void loop() {
    avatar.update();

    uint32_t now = millis();

    if (debugEnabled) {
        // Force overlay redraw every 200ms
        if (now - lastDebugDisplayMs >= 200) {
            lastDebugDisplayMs = now;
            avatar.display().setDirty();
        }

        // Serial debug log every 3 seconds
        if (now - lastDebugLogMs >= 3000) {
            lastDebugLogMs = now;
            Serial.printf("[DBG] WS=%s SPK=%s(q=%u) Rms=%.2f Peak=%.2f SrvProc=%u Heap=%u WiFi=%d\n",
                          avatar.isConnected() ? "OK" : "OFF",
                          avatar.speaker().isPlaying() ? "PLAY" : "STOP",
                          avatar.speaker().queuedSamples(),
                          (double)avatar.speaker().lastChunkRms(),
                          (double)avatar.speaker().lastChunkPeak(),
                          avatar.isServerProcessing() ? 1 : 0,
                          ESP.getFreeHeap(),
                          WiFi.RSSI());
        }
    }

    delay(1);
}
