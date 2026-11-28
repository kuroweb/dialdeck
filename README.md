# DialDeck

丸型ノブディスプレイ Guition JC3636K718C（ESP32-S3）を、Mac 用の BLE 入力デバイスにする。

- Stream Deck のように、画面のボタンでショートカットを送る
- ノブでスクロールし、画面をタッチパッドにしてマウスとして使う
- Orca の agent が状態別に何件あるかと、Claude・Codex・Cursor のプランの使用量を表示する

デバイスの画面は Settings、Agents、Deck、Touchpad の順に横に並び、横スワイプで移る。起動時は Agents。操作の規則は [docs/ui.md](docs/ui.md)。

DialDeck の実行体は二つ。デバイスのファームウェアと、Mac のメニューバー常駐アプリ。

## 全体像

```mermaid
flowchart LR
    device["デバイス（JC3636K718C）"]
    subgraph mac["Mac"]
        system["macOS"]
        app["DialDeck アプリ"]
        agents["Orca"]
    end

    device -->|BLE HID| system
    device <-->|BLE GATT| app
    app <-->|Orca CLI| agents
```

入力はデバイスから macOS に届く。DialDeck アプリは Orca の agent の件数と使用量を読み、デバイスに送る。通信内容とファイルの対応は [docs/architecture.md](docs/architecture.md)。

## 技術スタック

| | 使うもの | 置いてある場所 |
| --- | --- | --- |
| ファームウェア | ESP-IDF v6.1、NimBLE、LVGL 9、`esp_lcd_st77916` | `firmware/`。アプリは `firmware/main` |
| Mac アプリ | Swift 6.0 の Package、macOS 14、CoreBluetooth、SwiftUI | `mac/`。Xcode のプロジェクトは無い |
| デバイスとの接続 | BLE HID（キーボード、マウス、メディアキー）と、独自 GATT | [docs/config-protocol.md](docs/config-protocol.md) |
| Orca | Mac アプリが Orca CLI で agent の状態を数え、GATT でデバイスに送る。デバイスからは操作しない | `mac/Sources/DialDeckKit/OrcaBridge.swift` |
| エディタ | Cursor。C は Apple clangd、Swift は SourceKit-LSP | [docs/editor.md](docs/editor.md) |

無線は BLE だけ。Wi-Fi と OTA は使わない。USB は書き込み、ログ、充電。

## ドキュメント

| 文書 | 内容 |
| --- | --- |
| [docs/setup.md](docs/setup.md) | リポジトリの取得、ESP-IDF、ビルド、書き込み、Mac アプリ |
| [docs/development.md](docs/development.md) | 日々の開発フローとビルド・書き込みコマンド |
| [docs/architecture.md](docs/architecture.md) | 通信内容とファーム、Mac アプリのファイル構成 |
| [docs/ui.md](docs/ui.md) | デバイスの画面の並び、操作の規則、画面の遷移 |
| [docs/editor.md](docs/editor.md) | Cursor に何を入れ、どの警告を見るか |
| [docs/config-protocol.md](docs/config-protocol.md) | GATT のバイト列 |
| [docs/hardware-notes.md](docs/hardware-notes.md) | 実機で確かめたこと |
| [docs/stock-firmware-backup.md](docs/stock-firmware-backup.md) | 純正ファームの吸い出しと書き戻し |
| [references/README.md](references/README.md) | 出典リポジトリ。ビルドには使わない |
| [AGENTS.md](AGENTS.md) | コードを触るときに外さないこと |

## ハードウェア

- ESP32-S3（rev v0.2）、PSRAM 8MB、フラッシュ 16MB
- 1.8" 円形 360×360（ST77916, QSPI）、タッチ CST816、ロータリーノブ（押し込み不可）、LED リング（GPIO0）、スピーカー、マイク、microSD、バッテリー

ピン配置と既知の注意点は `.claude/skills/guition-jc3636k718c` を参照する。出典リポジトリの取得と、そこから取り込んだものは [references/README.md](references/README.md)。実機で確かめたことと、上流と違った点は [docs/hardware-notes.md](docs/hardware-notes.md) にある。

## 純正ファームウェアのバックアップ

DialDeck を書き込むと純正ファームは消える。初めて書き込む前に、[docs/stock-firmware-backup.md](docs/stock-firmware-backup.md) の手順でフラッシュ全体を `backup/` に吸い出しておく。書き戻し手順も同じ文書にある。
