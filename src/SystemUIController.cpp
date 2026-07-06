#include "SystemUIController.h"

#include "AIAvatar.h"

#include <Arduino.h>
#include <WiFi.h>
#include <cstring>

namespace aiavatar {

SystemUIController::SystemUIController()
    : avatar_(nullptr),
      config_(nullptr),
      statusOverlay_(nullptr),
      virtualButtonsEnabled_(true),
      virtualButtonsRevealed_(false),
      touchPushToTalkEnabled_(true),
      virtualButtonAreas_{{0, 190, 72, 50}, {124, 190, 72, 50}, {248, 190, 72, 50}},
      buttonActions_{ButtonAction::VolumeCycle, ButtonAction::None, ButtonAction::SystemSettings},
      uiVisible_(true),
      menuOpen_(false),
      menuClosePending_(false),
      selected_(0),
      menuAutoCloseMs_(0),

      virtualButtonsRevealMs_(0),

      settingsOpen_(false),
      settingsClosePending_(false),
      settingsAutoCloseMs_(0),
      settingsResetPending_(false),
      settingsPage_(0),

      touchActive_(false),
      touchHeld_(false),
      touchStartMs_(0),
      touchStartX_(0),
      touchStartY_(0),
      touchLastX_(0),
      touchLastY_(0),
      systemBarHeight_(36),
      menuHorizontalMargin_(40),
      menuItemHeight_(24),
      menuTextSize_(1),
      menuPaddingX_(12),
      menuPaddingY_(8),
      unhandledTapCb_(nullptr) {}

void SystemUIController::begin(AIAvatar& avatar, const Config& config,
                               StatusOverlay& statusOverlay) {
    avatar_ = &avatar;
    config_ = &config;
    statusOverlay_ = &statusOverlay;
}

void SystemUIController::update() {
    if (!avatar_ || !statusOverlay_) return;

    if (menuOpen_ && millis() >= menuAutoCloseMs_) {
        closeMenu();
    }

    // Auto-hide virtual buttons after reveal timeout
    if (virtualButtonsRevealed_ && millis() >= virtualButtonsRevealMs_) {
        hideVirtualButtons();
    }

    // Auto-close settings after timeout
    if (settingsOpen_ && millis() >= settingsAutoCloseMs_) {
        closeSettings();
    }

    if (!M5.Touch.isEnabled()) return;
    auto detail = M5.Touch.getDetail();
    recordTouch(detail);
    if (avatar_->wasSleepWakeTriggered()) return;
    updateHold(detail);

    // 設定画面内 → 水平スワイプでページ切替
    if (settingsOpen_ && consumeSettingsSwipe(detail)) return;

    // 通常のUI表示/非表示スワイプ
    if (consumeSwipe(detail)) return;

    int16_t tapX = 0;
    int16_t tapY = 0;
    if (!consumeTap(detail, tapX, tapY)) return;

    handleTap(tapX, tapY);
}

void SystemUIController::draw(LGFX_Sprite* canvas) const {
    if (!canvas || !config_) return;

    if (menuOpen_) {
        drawNetworkMenu(canvas);
    } else if (settingsOpen_) {
        // 設定画面は1ページのみ（システム設定）
        drawSettingsPageSystem(canvas);
    } else if (uiVisible_ && virtualButtonsRevealed_) {
        drawVirtualButtons(canvas);
    }
}

void SystemUIController::drawNetworkMenu(LGFX_Sprite* canvas) const {

    uint8_t itemCount = menuItemCount();
    if (itemCount == 0) return;

    UiRect bounds = menuBounds();
    const int itemH = menuItemHeight_;
    const int paddingX = menuPaddingX_;
    const int paddingY = menuPaddingY_;
    const int textH = 8 * menuTextSize_;

    canvas->fillRoundRect(bounds.x, bounds.y, bounds.w, bounds.h, 8, 0x1082);
    canvas->drawRoundRect(bounds.x, bounds.y, bounds.w, bounds.h, 8, 0x4208);
    canvas->setTextSize(menuTextSize_);

    for (uint8_t i = 0; i < itemCount; ++i) {
        int itemY = bounds.y + paddingY + i * itemH;
        int textY = itemY + (itemH - textH) / 2;

        if (i == selected_) {
            canvas->fillRoundRect(bounds.x + 4, itemY + 2, bounds.w - 8, itemH - 4, 4, 0x001F);
            canvas->setTextColor(TFT_WHITE);
        } else {
            canvas->setTextColor(0xC618);
        }

        char label[72];
        char marker = '\0';
        if (i == 0) {
            snprintf(label, sizeof(label), "WS: %s", avatar_->isConnected() ? "ON" : "OFF");
        } else {
            uint8_t networkIndex = i - 1;
            const auto& network = config_->wifiNetworks[networkIndex];
            const char* displayName = network.name[0] ? network.name : network.ssid;
            snprintf(label, sizeof(label), "WiFi: %s", displayName);
            if (WiFi.status() == WL_CONNECTED && strcmp(WiFi.SSID().c_str(), network.ssid) == 0) {
                marker = '*';
            }
        }

        canvas->setCursor(bounds.x + paddingX, textY);
        canvas->print(label);
        if (marker) {
            canvas->setCursor(bounds.x + bounds.w - paddingX - 8, textY);
            canvas->print(marker);
        }
    }
}

void SystemUIController::setVirtualButtonArea(ButtonId id, UiRect area) {
    uint8_t index = static_cast<uint8_t>(id);
    if (index >= kButtonCount) return;
    virtualButtonAreas_[index] = area;
}

void SystemUIController::setButtonAction(ButtonId id, ButtonAction action) {
    uint8_t index = static_cast<uint8_t>(id);
    if (index >= kButtonCount) return;
    buttonActions_[index] = action;
}

void SystemUIController::runButtonAction(ButtonId id) {
    if (!avatar_) return;

    uint8_t index = static_cast<uint8_t>(id);
    if (index >= kButtonCount) return;

    switch (buttonActions_[index]) {
        case ButtonAction::VolumeCycle:
            avatar_->cycleVolume();
            break;
        case ButtonAction::Stop:
            avatar_->sendStop();
            break;
        case ButtonAction::WebSocketToggle:
            if (avatar_->isConnected()) {
                avatar_->disconnectWebSocket();
            } else {
                avatar_->connectWebSocket();
            }
            break;
        case ButtonAction::MicToggle:
            avatar_->toggleMicMuted();
            break;
        case ButtonAction::PushToTalk:
            break;
        case ButtonAction::ModeSwitch:
            // Bボタンは何もしない（Noneに設定されるため、ここには来ないが念のため）
            break;
        case ButtonAction::SystemSettings:
            openSettings(0);  // 1ページ目（モード変更）を開く
            break;
        case ButtonAction::None:
        default:
            break;
    }
}

void SystemUIController::handleTap(int16_t x, int16_t y) {
    if (!uiVisible_) return;

    if (settingsOpen_) {
        handleSettingsTap(x, y);
        return;
    }

    if (menuOpen_) {
        handleMenuTap(x, y);
        return;
    }

    if (statusOverlay_->networkBounds().contains(x, y)) {
        openMenu();
        return;
    }
    if (statusOverlay_->micBounds().contains(x, y)) {
        avatar_->toggleMicMuted();
        return;
    }
    if (handleVirtualButtonTap(x, y)) {
        return;
    }
    if (unhandledTapCb_ && unhandledTapCb_(x, y)) {
        return;
    }
}

bool SystemUIController::handleVirtualButtonTap(int16_t x, int16_t y) {
    if (!uiVisible_ || !virtualButtonsEnabled_) return false;

    for (uint8_t i = 0; i < kButtonCount; ++i) {
        if (buttonActions_[i] == ButtonAction::None) continue;
        if (!virtualButtonAreas_[i].contains(x, y)) continue;
        runButtonAction(static_cast<ButtonId>(i));
        hideVirtualButtons();
        return true;
    }
    return false;
}

void SystemUIController::updateHold(const m5::touch_detail_t& detail) {
    if (menuOpen_ || settingsOpen_) return;

    if (touchActive_ && !touchHeld_ && detail.isPressed()) {
        if (millis() - touchStartMs_ >= config_->pttHoldThresholdMs &&
            isPushToTalkTouch(touchStartX_, touchStartY_) &&
            !touchMovedBeyondTapThreshold()) {
            touchHeld_ = avatar_->startPushToTalk();
        }
    }

    if (touchActive_ && touchHeld_ && detail.wasReleased()) {
        avatar_->endPushToTalk();
        touchHeld_ = false;
        touchActive_ = false;
    }
}

bool SystemUIController::hasPushToTalkButton() const {
    if (!virtualButtonsEnabled_) return false;
    for (uint8_t i = 0; i < kButtonCount; ++i) {
        if (buttonActions_[i] == ButtonAction::PushToTalk) return true;
    }
    return false;
}

bool SystemUIController::isPushToTalkTouch(int16_t x, int16_t y) const {
    if (!touchPushToTalkEnabled_) return false;
    if (hasPushToTalkButton()) {
        for (uint8_t i = 0; i < kButtonCount; ++i) {
            if (buttonActions_[i] != ButtonAction::PushToTalk) continue;
            if (virtualButtonAreas_[i].contains(x, y)) return true;
        }
        return false;
    }
    return !isSystemBarTouch(y);
}

void SystemUIController::openMenu() {
    if (!uiVisible_) return;

    menuOpen_ = true;
    menuClosePending_ = false;
    selected_ = 0;
    menuAutoCloseMs_ = millis() + kMenuAutoCloseMs;
    avatar_->display().setDirty();
}

void SystemUIController::closeMenu() {
    menuOpen_ = false;
    menuClosePending_ = false;
    avatar_->display().setDirty();
}

void SystemUIController::recordTouch(const m5::touch_detail_t& detail) {
    if (detail.wasPressed()) {
        avatar_->resetSleepTimer("touch");
        touchActive_ = true;
        touchHeld_ = false;
        touchStartMs_ = millis();
        touchStartX_ = detail.x;
        touchStartY_ = detail.y;
        touchLastX_ = detail.x;
        touchLastY_ = detail.y;

        // Reveal virtual buttons on touch in bottom button zone
        if (touchStartY_ >= virtualButtonAreas_[0].y &&
            !menuOpen_ && !settingsOpen_ && uiVisible_) {
            revealVirtualButtons();
        }
        return;
    }

    if (touchActive_ && detail.isPressed()) {
        touchLastX_ = detail.x;
        touchLastY_ = detail.y;
    }
}

bool SystemUIController::touchMovedBeyondTapThreshold() const {
    int16_t dx = touchLastX_ - touchStartX_;
    int16_t dy = touchLastY_ - touchStartY_;
    int32_t dist2 = static_cast<int32_t>(dx) * dx + static_cast<int32_t>(dy) * dy;
    return dist2 >= static_cast<int32_t>(kMoveThreshold) * kMoveThreshold;
}

bool SystemUIController::consumeSwipe(const m5::touch_detail_t& detail) {
    if (!detail.wasReleased() || !touchActive_ || touchHeld_) return false;

    int16_t dx = touchLastX_ - touchStartX_;
    int16_t dy = touchLastY_ - touchStartY_;
    bool vertical = abs(dx) <= kSwipeMaxHorizontal;
    bool hideGesture = uiVisible_ && vertical && dy <= -kSwipeThreshold;
    bool revealGesture = !uiVisible_ && touchStartY_ <= kEdgeRevealHeight &&
                         vertical && dy >= kSwipeThreshold;

    if (!hideGesture && !revealGesture) return false;

    touchActive_ = false;
    setUiVisible(revealGesture);
    return true;
}

void SystemUIController::setUiVisible(bool visible) {
    if (uiVisible_ == visible) return;

    uiVisible_ = visible;
    if (!uiVisible_) {
        if (menuOpen_) {
            menuOpen_ = false;
            menuClosePending_ = false;
        }
        closeSettings();
        hideVirtualButtons();
    }
    avatar_->display().setDirty();
}

void SystemUIController::handleMenuTap(int16_t x, int16_t y) {
    if (menuClosePending_) return;

    int8_t index = menuIndexAt(x, y);
    if (index < 0) {
        closeMenu();
        return;
    }

    selected_ = static_cast<uint8_t>(index);
    menuClosePending_ = true;
    menuAutoCloseMs_ = millis() + kMenuSelectCloseDelayMs;
    avatar_->display().setDirty();
    runMenuAction(selected_);
}

void SystemUIController::runMenuAction(uint8_t index) {
    if (!avatar_) return;

    if (index == 0) {
        if (avatar_->isConnected()) {
            avatar_->disconnectWebSocket();
        } else {
            avatar_->connectWebSocket();
        }
        return;
    }

    avatar_->switchWiFi(index - 1);
}

uint8_t SystemUIController::menuItemCount() const {
    if (!config_) return 0;
    return 1 + config_->wifiNetworkCount;
}

UiRect SystemUIController::menuBounds() const {
    uint8_t itemCount = menuItemCount();
    const int itemH = menuItemHeight_;
    const int paddingY = menuPaddingY_;
    int displayW = M5.Display.width();
    int displayH = M5.Display.height();
    const int marginX = menuHorizontalMargin_;
    int menuW = displayW - marginX * 2;
    int menuH = itemCount * itemH + paddingY * 2;
    int menuX = marginX;
    int menuY = (displayH - menuH) / 2;
    return {static_cast<int16_t>(menuX), static_cast<int16_t>(menuY),
            static_cast<int16_t>(menuW), static_cast<int16_t>(menuH)};
}

int8_t SystemUIController::menuIndexAt(int16_t x, int16_t y) const {
    UiRect bounds = menuBounds();
    if (!bounds.contains(x, y)) return -1;

    const int itemH = menuItemHeight_;
    const int paddingY = menuPaddingY_;
    int localY = y - bounds.y - paddingY;
    if (localY < 0) return -1;
    uint8_t index = localY / itemH;
    if (index >= menuItemCount()) return -1;
    return static_cast<int8_t>(index);
}

bool SystemUIController::consumeTap(const m5::touch_detail_t& detail, int16_t& x, int16_t& y) {
    if (!detail.wasReleased() || !touchActive_ || touchHeld_) return false;

    int16_t dx = touchLastX_ - touchStartX_;
    int16_t dy = touchLastY_ - touchStartY_;
    int32_t dist2 = static_cast<int32_t>(dx) * dx + static_cast<int32_t>(dy) * dy;
    touchActive_ = false;
    if (dist2 >= static_cast<int32_t>(kMoveThreshold) * kMoveThreshold) {
        return false;
    }

    x = touchStartX_;
    y = touchStartY_;
    return true;
}

// ── System Settings Screen ─────────────────────────────────────

void SystemUIController::openSettings(uint8_t page) {
    if (!uiVisible_ || !avatar_ || !config_) return;

    // Close other menus
    if (menuOpen_) closeMenu();

    // Load current settings from Config (in-memory snapshot)
    const Config& cfg = *config_;
    currentSettings_ = Settings();  // start from defaults

    // Infer brightness index (0-4) from config value
    for (uint8_t i = 0; i < 5; i++) {
        if (cfg.displayBrightness <= kBrightnessValues[i] + 32) {
            currentSettings_.brightness = i;
            break;
        }
    }

    // Infer mic index from magnification
    if (cfg.micMagnification >= 32) currentSettings_.micSensitivity = 2;
    else if (cfg.micMagnification <= 8) currentSettings_.micSensitivity = 0;
    else currentSettings_.micSensitivity = 1;

    // Infer VAD index
    if (cfg.vadThresholdDb <= -45) currentSettings_.vadSensitivity = 2;
    else if (cfg.vadThresholdDb >= -35) currentSettings_.vadSensitivity = 0;
    else currentSettings_.vadSensitivity = 1;

    // Infer PTT index
    if (cfg.pttHoldThresholdMs >= 750) currentSettings_.pttHoldMsIndex = 2;
    else if (cfg.pttHoldThresholdMs >= 400) currentSettings_.pttHoldMsIndex = 1;
    else currentSettings_.pttHoldMsIndex = 0;

    // Infer screen timeout
    if (cfg.sleepEnabled) {
        if (cfg.sleepTimeoutMs >= 120000) currentSettings_.screenTimeout = 3;
        else if (cfg.sleepTimeoutMs >= 45000) currentSettings_.screenTimeout = 2;
        else currentSettings_.screenTimeout = 1;
    } else {
        currentSettings_.screenTimeout = 0;
    }

    // Try loading from SD to get persisted settings (overrides defaults)
    currentSettings_.loadFromSD();

    settingsPage_ = 0;  // 常に0（唯一のページ）
    settingsOpen_ = true;
    settingsClosePending_ = false;
    settingsAutoCloseMs_ = millis() + kMenuAutoCloseMs;
    settingsResetPending_ = false;
    avatar_->display().setDirty();
}

void SystemUIController::closeSettings() {
    settingsOpen_ = false;
    settingsClosePending_ = false;
    settingsAutoCloseMs_ = 0;
    if (avatar_) avatar_->display().setDirty();
}

void SystemUIController::handleSettingsTap(int16_t x, int16_t y) {
    // 1ページしかないので直接システム設定のタップ処理に回す
    handleSettingsTapPageSystem(x, y);
}

void SystemUIController::handleSettingsTapPageSystem(int16_t x, int16_t y) {
    if (settingsClosePending_) return;

    int8_t index = settingsIndexAt(x, y);
    if (index < 0) {
        closeSettings();
        return;
    }

    // Item 8 = Test (invoke TTS test)
    if (index == 8) {
        avatar_->invokeText("$speaker say");
        settingsAutoCloseMs_ = millis() + kMenuAutoCloseMs;
        avatar_->display().setDirty();
        return;
    }

    // Item 9 = Back (always closes)
    if (index == 9) {
        closeSettings();
        return;
    }

    // Item 7 = Reset (second tap confirms)
    if (index == 7) {
        if (!settingsResetPending_) {
            settingsResetPending_ = true;
            settingsAutoCloseMs_ = millis() + 3000;
            avatar_->display().setDirty();
            return;
        }
        // Confirm reset
        settingsResetPending_ = false;
        currentSettings_ = Settings();
        currentSettings_.applyTo(const_cast<Config&>(*config_));
        // Apply brightness immediately
        M5.Display.setBrightness(config_->displayBrightness);
        Settings::resetOnSD();  // delete file on SD
        settingsAutoCloseMs_ = millis() + kMenuAutoCloseMs;
        avatar_->display().setDirty();
        return;
    }

    settingsResetPending_ = false;

    // Items 0-6: cycle value forward
    cycleSettingItem(static_cast<uint8_t>(index), 1);

    // Apply changes to live Config
    currentSettings_.applyTo(const_cast<Config&>(*config_));

    // Immediate hardware effects
    M5.Display.setBrightness(config_->displayBrightness);

    // Save to SD and reset auto-close timer (stay open)
    currentSettings_.saveToSD();
    settingsAutoCloseMs_ = millis() + kMenuAutoCloseMs;

    avatar_->display().setDirty();
}

void SystemUIController::cycleSettingItem(uint8_t itemIndex, int8_t direction) {
    switch (itemIndex) {
        case 0: // brightness
            currentSettings_.brightness = (currentSettings_.brightness + 5 + direction) % 5;
            break;
        case 1: // mic sensitivity
            currentSettings_.micSensitivity = (currentSettings_.micSensitivity + 3 + direction) % 3;
            break;
        case 2: // VAD sensitivity
            currentSettings_.vadSensitivity = (currentSettings_.vadSensitivity + 3 + direction) % 3;
            break;
        case 3: // PTT hold time
            currentSettings_.pttHoldMsIndex = (currentSettings_.pttHoldMsIndex + 3 + direction) % 3;
            break;
        case 4: // screen timeout
            currentSettings_.screenTimeout = (currentSettings_.screenTimeout + 4 + direction) % 4;
            break;
        case 5: // separator (no-op, unused)
            break;
    }
}

UiRect SystemUIController::settingsBounds() const {
    // Full-width list items
    return {0, 36, 320, 204};  // x, y, w, h — items start below title separator
}

int8_t SystemUIController::settingsIndexAt(int16_t x, int16_t y) const {
    UiRect bounds = settingsBounds();
    if (!bounds.contains(x, y)) return -1;

    const int btnSmallW = 100;
    const int btnGap = 6;

    // Bottom-left = Reset (index 7)
    if (x >= btnGap && x < btnGap + btnSmallW && y >= kSettingsBtnY && y < kSettingsBtnY + kSettingsBtnH) {
        return 7;
    }
    // Bottom-center = Test (index 8)
    int testX = btnGap * 2 + btnSmallW;
    int testW = 320 - btnGap * 4 - btnSmallW * 2;
    if (x >= testX && x < testX + testW && y >= kSettingsBtnY && y < kSettingsBtnY + kSettingsBtnH) {
        return 8;
    }
    // Bottom-right = < Back (index 9)
    int backX = 320 - btnGap - btnSmallW;
    if (x >= backX && x < backX + btnSmallW && y >= kSettingsBtnY && y < kSettingsBtnY + kSettingsBtnH) {
        return 9;
    }
    // Vertical list (items 0-6)
    const int itemH = 28;
    int localY = y - bounds.y;
    uint8_t index = static_cast<uint8_t>(localY / itemH);
    if (index >= 5) return -1;  // 0-4 only
    return static_cast<int8_t>(index);
}

void SystemUIController::drawSettingsPageSystem(LGFX_Sprite* canvas) const {
    // Full-screen background
    canvas->fillRect(0, 4, 320, 236, 0x2104);
    // Title bar
    canvas->fillRect(0, 4, 320, 28, 0x3186);
    // Bottom border line for title
    canvas->drawLine(0, 32, 320, 32, 0x4208);
    canvas->setTextSize(1);
    canvas->setTextColor(TFT_WHITE);
    canvas->setCursor(8, 10);
    canvas->print("Settings");

    // Item layout
    const int itemH = 28;
    const int startY = 36;

    // Labels for settings items (0-4)
    const char* itemLabels[] = {
        "Brightness",   // 0
        "Mic Sens",     // 1
        "VAD Sens",     // 2
        "PTT Hold",     // 3
        "Screen Off",   // 4
    };

    for (uint8_t i = 0; i < 5; i++) {
        int itemY = startY + i * itemH;

        // Button frame
        canvas->drawRoundRect(6, itemY + 1, 308, itemH - 2, 4, 0x4208);

        // Item text
        canvas->setTextSize(1);
        canvas->setTextColor(TFT_WHITE);
        canvas->setCursor(16, itemY + (itemH - 8) / 2);
        canvas->print(itemLabels[i]);

        // Value display
        canvas->setCursor(200, itemY + (itemH - 8) / 2);

        switch (i) {
            case 0:
                for (int b = 0; b < 5; b++) {
                    canvas->setTextColor(b <= currentSettings_.brightness ? TFT_WHITE : 0x4208);
                    canvas->print("*");
                }
                break;
            case 1:
                canvas->printf("%s", kMicLabels[currentSettings_.micSensitivity]);
                break;
            case 2:
                canvas->printf("%s", kVadLabels[currentSettings_.vadSensitivity]);
                break;
            case 3:
                canvas->printf("%s", kPttLabels[currentSettings_.pttHoldMsIndex]);
                break;
            case 4:
                canvas->printf("%s", kScreenTimeoutLabels[currentSettings_.screenTimeout]);
                break;
        }
    }

    // ── Bottom buttons: Reset | ▶ Test | < Back ──
    const int btnSmallW = 100;
    const int btnGap = 6;

    // Reset button (left)
    uint16_t resetColor = settingsResetPending_ ? TFT_RED : 0x3186;
    int resetX = btnGap;
    canvas->fillRoundRect(resetX, kSettingsBtnY, btnSmallW, kSettingsBtnH, 8, resetColor);
    canvas->drawRoundRect(resetX, kSettingsBtnY, btnSmallW, kSettingsBtnH, 8, 0x4208);
    canvas->setTextSize(1);
    canvas->setTextColor(TFT_WHITE);
    if (settingsResetPending_) {
        const char* confirmLabel = "Cfm";
        // "Confirm" 省略
        int cw = strlen(confirmLabel) * 6;
        canvas->setCursor(resetX + (btnSmallW - cw) / 2,
                          kSettingsBtnY + (kSettingsBtnH - 8) / 2);
        canvas->print(confirmLabel);
    } else {
        const char* rLabel = "Reset";
        int rw = strlen(rLabel) * 6;
        canvas->setCursor(resetX + (btnSmallW - rw) / 2,
                          kSettingsBtnY + (kSettingsBtnH - 8) / 2);
        canvas->print(rLabel);
    }

    // ▶ Test button (center)
    int testX = btnGap * 2 + btnSmallW;
    int testW = 320 - btnGap * 4 - btnSmallW * 2;  // fill remaining
    canvas->fillRoundRect(testX, kSettingsBtnY, testW, kSettingsBtnH, 8, 0x3186);
    canvas->drawRoundRect(testX, kSettingsBtnY, testW, kSettingsBtnH, 8, 0x4208);
    canvas->setTextSize(1);
    canvas->setTextColor(TFT_WHITE);
    const char* tLabel = ">> Test";
    int tw = strlen(tLabel) * 6;
    canvas->setCursor(testX + (testW - tw) / 2,
                      kSettingsBtnY + (kSettingsBtnH - 8) / 2);
    canvas->print(tLabel);

    // < Back button (right)
    int backX = 320 - btnGap - btnSmallW;
    canvas->fillRoundRect(backX, kSettingsBtnY, btnSmallW, kSettingsBtnH, 8, 0x3186);
    canvas->drawRoundRect(backX, kSettingsBtnY, btnSmallW, kSettingsBtnH, 8, 0x4208);
    canvas->setTextSize(1);
    canvas->setTextColor(TFT_WHITE);
    const char* bLabel = "< Back";
    int bw = strlen(bLabel) * 6;
    canvas->setCursor(backX + (btnSmallW - bw) / 2,
                      kSettingsBtnY + (kSettingsBtnH - 8) / 2);
    canvas->print(bLabel);
}

// ── Settings Page Indicator ──────────────────────────

void SystemUIController::drawSettingsPageIndicator(LGFX_Sprite* canvas) const {
    // 1ページのみ、インジケーターは省略
}

bool SystemUIController::consumeSettingsSwipe(const m5::touch_detail_t& detail) {
    // 1ページのみ、スワイプ不要
    (void)detail;
    return false;
}
// ── Virtual Button Reveal-on-Touch ─────────────────────────────

void SystemUIController::revealVirtualButtons() {
    if (!avatar_) return;
    virtualButtonsRevealed_ = true;
    virtualButtonsRevealMs_ = millis() + kVirtualButtonsRevealMs;
    avatar_->display().setDirty();
}

void SystemUIController::hideVirtualButtons() {
    virtualButtonsRevealed_ = false;
    virtualButtonsRevealMs_ = 0;
    if (avatar_) avatar_->display().setDirty();
}

// ── Virtual Button Indicators ──────────────────────────

void SystemUIController::drawVirtualButtons(LGFX_Sprite* canvas) const {
    if (menuOpen_ || settingsOpen_) return;

    const char* labels[] = {"A", "B", "C"};
    for (int i = 0; i < kButtonCount; i++) {
        UiRect area = virtualButtonAreas_[i];
        if (buttonActions_[i] == ButtonAction::None) {
            // 非アクティブ: 枠線のみ、薄い色で表示
            canvas->drawRoundRect(area.x, area.y, area.w, area.h, 4, 0x4208);
            canvas->setTextSize(1);
            canvas->setTextColor(0x4208);
            int textW = strlen(labels[i]) * 6;
            canvas->setCursor(area.x + (area.w - textW) / 2,
                              area.y + (area.h - 8) / 2);
            canvas->print(labels[i]);
            continue;
        }

        // Fill background
        canvas->fillRoundRect(area.x, area.y, area.w, area.h, 4, 0x2104);
        // White outline
        canvas->drawRoundRect(area.x, area.y, area.w, area.h, 4, TFT_WHITE);
        // Label
        canvas->setTextSize(1);
        canvas->setTextColor(TFT_WHITE);
        int textW = strlen(labels[i]) * 6;
        canvas->setCursor(area.x + (area.w - textW) / 2,
                          area.y + (area.h - 8) / 2);
        canvas->print(labels[i]);
    }
}

}  // namespace aiavatar
