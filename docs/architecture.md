# 構成

DialDeck の実行体は二つ。デバイス上のファームウェアと、Mac のアプリ。無線は BLE だけ。Wi-Fi と OTA は無い。

## 全体図

```mermaid
flowchart LR
    subgraph device["デバイス（JC3636K718C）"]
        firmware["ESP32-S3 / ファームウェア<br/>画面・ノブ・タッチ"]
    end
    subgraph mac["Mac"]
        system["macOS<br/>キーボード・マウス入力"]
        app["DialDeck 常駐アプリ<br/>設定・件数と使用量の送信"]
        agents["Orca<br/>agent の状態"]
    end
    usage["Claude / Codex / Cursor<br/>使用量データ"]

    firmware -->|"BLE HID<br/>キー・マウス・メディアキー"| system
    app <-->|"BLE GATT<br/>設定・agent の件数・使用量"| firmware
    agents -->|"Orca CLI<br/>worktree ps"| app
    usage -->|"Web API・ローカルデータ"| app
```

使用量の取得元は provider によって異なる。USB は書き込み、ログ、充電に使い、通常の入力と設定の通信は BLE を通る。

## つながるもの

1. BLE HID。デバイスがキーボード、マウス、メディアキーになる。接続を持っているのは macOS で、アプリは HID を喋らない。ファームは `firmware/main/ble_hid.c`。
2. BLE の独自 GATT。アプリが、ボタンの割り当て、タッチパッドと明るさを読み書きし、Orca の agent の件数とプランの使用量を書き込む。バイト列は [config-protocol.md](config-protocol.md)。ファームは `firmware/main/config_service.c`、Mac は `mac/Sources/DialDeckKit/DeviceLink.swift`。
3. Orca との連携。Mac アプリが Orca CLI（`worktree ps --since 7d`）で、この Mac と保存済みの paired server の agent を 5 秒ごとに状態別に数える。ホストごとに別々に取得し、1 回の CLI は 10 秒で打ち切るので、応答しない server があっても他のホストの件数は止まらない。保存済みの server の一覧（`environment list`）は 1 分ごとに読み直す。CLI は 1 回で CPU を約 0.15 秒使う。デバイスから Orca は操作しない。

アプリは Bluetooth をスキャンしない。ペアリング済みで、macOS が HID として接続している DialDeck を使う。

## ファームウェア

ESP-IDF v6.1。アプリは `firmware/main`。画面は `screen_def_t`（`screen.h`）で、横に並べて切り替える（端で回り込む）のは `ui.c`。見た目は `theme.h`、`widgets.h`、`ring.h`。操作の規則と画面の遷移は [ui.md](ui.md)。

| ファイル | 役割 |
| --- | --- |
| `main.c` | 起動。タッチとノブを、HID か画面へ渡す。液晶の休止中は、ノブかタッチで起こされるまで待つ |
| `display.c` | 液晶 ST77916、タッチ CST816、LVGL、明るさ、無操作時の液晶休止と自動 Light Sleep |
| `lcd_init_cmds.h` | 液晶の初期化列。出典は上流 v2.2.12 |
| `knob.c` | ノブの目盛り。LVGL の入力デバイスにはせず、`main.c` が画面へ渡す |
| `touchpad.c`, `touchpad_screen.c` | 画面をマウスにするジェスチャ。左右の端は画面の切り替えに残す |
| `ble_hid.c` | BLE HID と、今話すホストの切り替え。液晶の休止中は接続イベントを間引く |
| `host_slots.c` | ペアリングしたホスト。最大 3 |
| `deck_config.c`, `deck_screen.c` | ボタン 9 個。中央と、上から時計回り。ノブは音量。未接続なら送らずに知らせる |
| `settings.c`, `settings_screen.c` | 左に分類、右に項目。使用量を出す agent、Bluetooth、画面、タッチパッドとスクロールを設定し、Battery で残量・電圧・給電状態を確認する。ノブで分類を送り、値の行をタップで選ぶとノブで値を変える |
| `config_service.c` | GATT |
| `agents_screen.c` | Agents 画面（起動時）。ノブ、縦スワイプ、タップでページを送る（最後の次は最初）。1 ページ目は agent の状態別の件数、2 ページ目以降は agent ごとの使用量 |
| `summary.c` | Mac から受け取った、ホストごとの agent の状態別の件数 |
| `usage.c` | Mac から受け取った、有効な agent のプランの使用量 |
| `countdown.c` | 使用量の窓がリセットされるまでの残り時間の表記。Orca と同じ `3d 4h` の形。ホストでテストする（`firmware/tests/`） |
| `battery.c` | 電池残量と、低残量（10% 以下）の判定。外部から給電中は CPU を最大周波数に保ち、USB を動かし続ける（Light Sleep にも入らない） |
| `board.h` | ピン |
| `fonts/` | 日本語フォント。`font_ja_16.c` は `firmware/tools/make-font.sh` の生成物 |

依存は `firmware/main/idf_component.yml`。LVGL 9、`esp_lcd_st77916`、`esp_lcd_touch_cst816s`、`esp_lvgl_port`。`idf.py build` が `firmware/managed_components/` に取る。

## Mac アプリ

Swift Package。macOS 14、Swift ツール 6.0、言語モード 5。Xcode のプロジェクトは無い。

| ターゲット | 役割 |
| --- | --- |
| `DialDeckKit` | GATT、ファームと同じバイト列、Orca との連携（`OrcaBridge.swift`）、プランの使用量の取得（`UsageMonitor.swift`）、リセットまでの残り時間の表記（`ResetCountdown.swift`） |
| `DialDeck` | SwiftUI のメニューバー常駐アプリと設定ウィンドウ。サイドバーは Agents、Deck、Touchpad（デバイスの並びと同じ順） |

入口は `mac/Sources/DialDeck/DialDeckApp.swift`。メニューは `MenuContent.swift` で、接続、Orca、使用量の状態と、設定ウィンドウ、ログイン時の起動、終了を置く。ウィンドウを閉じても agent の件数と使用量は送り続ける。ボタンの編集は `DeckEditorView.swift`、タッチパッドと明るさは `TouchpadSettingsView.swift`。ホストごとの件数と、使用量を出す agent（Claude、Codex、Cursor）の切り替えは `AgentsSettingsView.swift`（Agents ページ）。初回のセットアップの手順（Get Started）は `SetupGuide.swift` で、Agents ページの先頭に出す。

ビルドは `mac/scripts/build-app.sh`。CoreBluetooth には Bluetooth の使用目的を書いた Info.plist が要るので、SwiftPM の実行ファイルを `.app` に包んで ad hoc 署名する。

## ビルドに入らないもの

- `.claude/skills/guition-jc3636k718c` は上流の ESPHome 向けスキルを置いただけ。ファームは ESPHome ではない。
- `references/` は出典リポジトリの clone 先。手順は [references/README.md](../references/README.md)。
- `backup/` は純正ファームの吸い出し。nvs に認証情報が入り得る。
