# Hermes_AiAvatarStackchan

Karen（Hermes Agent）専用 Stack-chan ファームウェア。

AIAvatarStackChan (https://github.com/uezo/AIAvatarStackChan) をベースに、Hermes Agent専用にカスタマイズ。

## 特徴

- ✅ **設定画面1ページ化** — Mode/Voiceページ削除、Cボタン一発でシステム設定
- ✅ **デバッグオーバーレイ** — Bボタンタッチで表示/非表示切り替え（WS/SPK/RMS/Heap/PSRAM/WiFi/SrvProc/Mic）
- ✅ **Test ボタン** — Kokoro TTSテスト（`$speaker say`）
- ✅ **$コマンド対応** — カメラ・LED・サーボ・表情の遠隔制御
- ✅ **WebSocket接続** — karen_server / Hermes Agent との通信

## ビルド＆書き込み

```bash
cd firmware
pio run --target upload --upload-port COM4
```

## ディレクトリ構成

```
Hermes_AiAvatarStackchan/
├── src/             AIAvatarStackChan ライブラリ（カスタム版）
├── library.json     PlatformIO ライブラリ定義
├── firmware/        PlatformIO プロジェクト
│   ├── src/main.cpp ファームウェア本体
│   └── platformio.ini
├── server/          karen_server 連携用プロキシスクリプト
└── README.md
```

## ライセンス

MIT — ベースとなった AIAvatarStackChan (uezo) に準拠。
