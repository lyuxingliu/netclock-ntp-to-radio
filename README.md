# NTP 電波對時轉換器 (NTP to Radio Time Sync)

將網路 NTP 時間轉換為多國標準電波時碼（**日本 JJY60 / JJY40、中國 BPC、北美 WWVB、歐洲 DCF77 / MSF**）基頻訊號的 ESP-01S（ESP8266EX, 1MB Flash）韌體，專為直連電波鐘 `TCON` / `PON` 介面設計。

## 硬體接線對應

| 轉接板接點 | 翻頁鐘訊號 | ESP-01S 接腳 | 方向 | 說明 |
|---|---|---|---|---|
| `P` | `TCON` | `TX` (`GPIO1`) | 輸出 (`OUTPUT`) | 60 秒電波基頻脈衝輸出（預設反相 `TCON`：脈衝期間為低電位，待機為高電位） |
| `T` | `PON` | `RX` (`GPIO3`) | 輸入 (`INPUT_PULLUP`) | 翻頁鐘接收致能訊號（預設低電位觸發對時；因 `GPIO3/RX` 開機時允許低電位，故將 `PON` 接於此腳以避免影響開機） |
| `V` | `+5V` / `3.3V` | 經穩壓後供電 `3V3` | 電源 | 由底板穩壓或 3.3V 供電 |
| `G` | `GND` | `GND` | 電源 | 共地 |

> **注意**：因 `GPIO1 (TX)` 與 `GPIO3 (RX)` 直接作為 `TCON` 與 `PON` 使用，韌體**不啟用 Serial 通訊**；請確認翻頁鐘端已將原本的 `TCON` 與 `PON` 接線對調（翻頁鐘 `PON` 接轉接板 `T`、`TCON` 接轉接板 `P`）。USB-TTL 燒錄時需將 ESP-01S 從翻頁鐘拔下並插上燒錄座（將 `IO0` 拉低進入燒錄模式）。

## 網頁功能與支援格式

1. **支援多國電波校時格式**：
   - 日本 **JJY60**（60 kHz）/ **JJY40**（40 kHz）
   - 中國 **BPC**（68.5 kHz，每分鐘 3 組 20 秒四進制訊框）
   - 北美 **WWVB**（60 kHz）
   - 歐洲 **DCF77**（77.5 kHz，德國，編碼下一分鐘時間）
   - 歐洲 **MSF**（60 kHz，英國，雙位元 A/B 編碼下一分鐘時間）
2. **雙時區設定**：
   - **NTP 時區**：網頁顯示與對時紀錄使用的本地時區（預設 `UTC+8`）。
   - **電波鐘時區**：送入電波時碼編碼的目標時區（支援 `UTC-12 ~ UTC+14`）。
3. **熱點模式 (AP / Captive Portal)**：
   - 尚未設定 Wi-Fi SSID 時，開機即建立熱點 **`NET_CLOCK_XXXX`**（`XXXX` 為 MAC 末四碼，無密碼）；連線後開啟 `http://192.168.4.1/`。
   - 預設登入帳號／密碼：`admin` / `admin`。
4. **省電與休眠設定（可自由勾選搭配）**：
   - **啟用 Wi-Fi Light Sleep**
   - **待機降低發射功率**（預設 `12 dBm`，斷線時自動每次 `+2 dBm` 提升確保穩定）
   - **PON 待機逾時關閉網路休眠**（可設 `2~30` 分鐘後進入 Forced Light Sleep，由 `GPIO3 PON` 中斷喚醒並重做 NTP 校時）
5. **OTA 網頁韌體更新**：
   - 點選控制台右上角「OTA 更新」（`/update`），無需重複登入，直接選擇 `.bin` 檔即可無線更新。

## 網頁介面預覽

![NTP 電波對時轉換器網頁介面預覽](docs/ui_overview.png)

## 編譯與燒錄 (`arduino-cli`)

### 1. 編譯韌體

```powershell
arduino-cli compile --fqbn esp8266:esp8266:generic:eesz=1M,xtal=80,CrystalFreq=26,FlashMode=dout,led=2 --output-dir .\build .\netclock_jjy
```

### 2. USB-TTL 第一次有線燒錄

```powershell
arduino-cli upload -p COMx --fqbn esp8266:esp8266:generic:eesz=1M,xtal=80,CrystalFreq=26,FlashMode=dout,led=2 --input-dir .\build .\netclock_jjy
```
