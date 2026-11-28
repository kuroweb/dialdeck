# ハードウェアの注意点

実機で確かめたこと。ピン配置は `firmware/main/board.h`、上流の知見は `.claude/skills/guition-jc3636k718c` にある。出典リポジトリの置き場所は [references/README.md](../references/README.md)。ここには、上流に無いことと、上流と違ったことを書く。

## ノブ

一般的な 2 相式のエンコーダーではない。左に回すと GPIO2、右に回すと GPIO1 が LOW になり、1 目盛りで 1 回パルスが出る。0.1 ms ごとに記録したところ、両方が同時に LOW になることはなく、パルスは短くても約 4 ms 続いた。

立ち下がりの割り込みで読むと、左に回したときに右回しとしても数えてしまい、値が増えたり減ったりした。0.1 ms の記録には出ないほど短いノイズを、割り込みが拾っていると見ている。

`firmware/main/knob.c` では両エッジを割り込みで受け、立ち下がりから 2 ms 後も LOW の場合だけ 1 目盛りと数える。ピンが HIGH に戻るまで次は数えない。GPIO の ISR service は CST816 ドライバが登録するため、ノブ側では既存 service に handler だけ追加する。

## タッチ

CST816（IC ID 182）は 1 点しか返さない。2 本指で触っても、指の本数のレジスタ（0x02）はほぼ 1 のままで、2 になったのは 40 秒の記録で指を離す直前の約 60 ms だけだった。2 本目の指が触れても座標は跳ばず、1 本目を追い続ける。ジェスチャーのレジスタ（0x01）にも意味のある値はほとんど出なかった。

そのため 2 本指タップは判別できない。右クリックは長押しで送る。

座標の読み取り間隔は 5〜15 ms でばらつく。ポインタの加速は、1 回の読み取りでの移動量ではなく、時間あたりの速度から決める。

## GPIO 割り込み

CST816 のタッチドライバは、INT ピン（GPIO7）のために GPIO の ISR service を自分で登録する。後から `gpio_install_isr_service()` を呼ぶと `ESP_ERR_INVALID_STATE` が返るので、エラーとして止めない。

## 液晶

`esp_lcd_st77916` の既定の初期化ではなく、メーカーの初期化シーケンス（`firmware/main/lcd_init_cmds.h`）を渡す。この形で、色とタッチの座標が画面と合うことを確かめた。

初期化時に `The 3Ah command has been used and will be overwritten by external initialization sequence` という警告が出る。シーケンスの中で色形式（3Ah）を RGB565 に設定しているためで、問題ない。

## バッテリー

電圧は GPIO6 に 10k/10k の分圧（1/2）で入っている。USB を抜いた状態では、ADC の補正（curve fitting）と 2 倍で電池側の電圧を読める。

- USB を抜いた直後で 4.16 V だった
- USB 接続中は 4.45〜4.48 V を読む。電池ではなく充電 IC の出力なので、この間は電圧から残量を出せない。電池だけでは 4.2 V を超えないので、4.3 V を超えたら外部から給電中と見なす（データ通信の無い充電器でも判定できる）
- 充電中を示すピンは無い。Mac などの USB ホストにつながっているかは `usb_serial_jtag_is_connected()` で分かる
- 充電 IC のリップルが平滑されずに ADC に入るので、1 回の測定で 64 回読んで平均し、さらに時間方向にも平均する
- 修正ファームで設定画面が 2.860 V を示した状態でも動作した。電源が落ちる電圧は未測定
- 設定画面が約 2.7 V を示したとき、画面がちらついた。安定動作の下限と電源断の電圧は未測定

残量の % は、参照元の v2.2.12 が実機の放電で得た 7 点の電圧表（3.20 V = 0%、4.10 V = 100%）で換算する（`firmware/main/battery.c`）。この個体で使い切るまで測った曲線ではない。2.860 V でも動作したが、表では 0% と表示する。

残量が 10% 以下（表では約 3.3 V）になると、ステータスバーの電池と設定画面の Level を赤で出す（`BATTERY_LOW_PERCENT`）。10% から止まるまでの時間は測っていない。

設定画面の Battery に残量、ADC の測定電圧、給電状態を表示する。USB 接続中の電圧は充電 IC の出力なので、残量は `--` と表示する。残量表示と実際の稼働時間を照合する場合は、USB を抜いた状態で電圧と % を記録する。

Display の Sleep after は Never、15 秒、30 秒、1 分、2 分、5 分、10 分、15 分、30 分から選ぶ（既定 30 秒）。設定時間が経過するとバックライトと液晶を休止し、自動 Light Sleep を許可する。タッチ（GPIO7）とノブ（GPIO1、GPIO2）で復帰する。GPIO wake は割り込み方式を LOW level に変えるため、スリープ直前に設定し、復帰時にタッチの falling edge とノブの any edge に戻す。ESP-IDF v6.1 の FreeRTOS は自動 Light Sleep のため、単一コア・1 kHz の tickless idle にする。BLE モデムスリープと自動 Light Sleep を有効にし、BLE 接続を維持する構成にしている。画面オフ中の入力処理は 100 ms 間隔、ADC 測定は 10 秒間隔。消費電流と一晩の残量変化はまだ測定していない。

USB Serial/JTAG（書き込みとログ）は、チップが一度 Light Sleep に入ると止まり、リセットするまで戻らない。そのため `firmware/main/battery.c` が、外部から給電中（4.3 V 超か USB ホストの接続）は Light Sleep を止めるロックを持つ。電池だけで動いている間は眠る。電池で眠った後に USB をつないで、書き込みとログが使えるかは確かめていない。使えなければデバイスをリセットする。

## BLE の接続パラメータ

Mac（macOS の bluetoothd）は、つないだ直後に 30 ms、その後 15 ms・latency 0・supervision timeout 720 ms にする。

液晶が休止している間は、デバイスから interval 15〜30 ms・latency 16・timeout 5 s を求め、復帰したら Mac が決めた値（interval 固定・latency 0・元の timeout）を求め直す（`firmware/main/ble_hid.c`）。値は Apple のアクセサリの指針（latency 30 以下、interval × (latency + 1) が 2 s 以下、timeout がその 3 倍超かつ 2〜6 s）に収めた。USB をつないだ実機で、Mac が休止中に 15 ms・latency 16、復帰後に 15 ms・latency 0 を受け入れ、接続が切れないことを、デバイスのログと bluetoothd のログで確かめた。キー入力は latency があっても次の接続イベントで送られる。どれだけ電流が減るかは測っていない。

Mac は CONNECT より先に暗号化を済ませる。CONNECT で暗号化を求め直すと、30 秒後に `encryption status=13`（タイムアウト）が出ていたので、暗号化済みのときは求めない。

## BLE HID

HID のレポート仕様（`firmware/main/ble_hid.c` の report map）を変えると、ペアリング済みの Mac は前の構成を覚えたままになり、追加したレポートが届かない。Mac の Bluetooth 設定で DialDeck を削除し、ペアリングし直す。

report map を大きくしたとき、HID の初期化を走らせるメインタスクのスタックが足りず、起動直後に再起動を繰り返した。`CONFIG_ESP_MAIN_TASK_STACK_SIZE` を 8192 にしている。

## 設定用 GATT の handle

macOS はペアリング済みのデバイスの GATT の構成を覚えている。版 3 のあとに足した usage は、ペアリングし直すまで Mac アプリから見えなかった。characteristic を途中から消すと、後ろの handle がずれ、覚えた構成のままの Mac が別の値に書き込むことになる。

版 8 では agents を同じ UUID と位置のまま summary に置き換え、使わなくなった action は reserved として残した。ペアリングし直さずに版 7 から書き込んだ実機で、summary と usage の書き込みが拒否されずに通ることを確かめた。

## 複数ホストの切り替え

接続先は最大 3 台（`firmware/main/host_slots.c`）。ふだんは選んだホストの identity アドレスだけを許可リストに入れ、一覧に出ないアドバタイズにしている。

- Mac は Bluetooth 接続に公開アドレスを使う（over-the-air と identity が同じ）
- Android はプライベートアドレスでつないでくるが、ボンディングで受け取った IRK でコントローラが解決するので、許可リストで限定できる。デバイスを再起動したあとも再接続できた
- ペアリング待ちを公開アドレスで出すと、ボンディング済みのホストがすぐ自動で再接続してきて、空きスロットに登録されてしまった。ペアリング待ちの間はランダムアドレスでアドバタイズする
- ホストは CONNECT より先に暗号化を始めることがあり、`ENC_CHANGE` が `CONNECT` より先に届く。どのスロットのホストかは `ENC_CHANGE` で判定する
- ホストごとに HID レポートとバッテリーの CCCD を保存するので、2 台目で既定の上限（8）を超えて `ble_store_config_write_cccd rc=27` が出た。`CONFIG_BT_NIMBLE_MAX_CCCDS` を 32 にしている

## 書き込み後の起動

ダウンロードモードから書き込んだあと、USB 経由のリセットでは `boot:0x3 (DOWNLOAD(USB/UART0))` のまま止まることがある。USB ケーブルを抜き差しして電源を入れ直すと、通常どおり起動する。

## チップとメモリ

- ESP32-S3（QFN56、rev v0.2）
- PSRAM 8MB 内蔵（octal、AP 製、80MHz）
- フラッシュ 16MB（boya、QIO）
