# ICP-DAS_PET-AR400

從 ICP DAS PET-AR400 乙太網路採集模組連續讀取多通道類比訊號，轉成 JSON 後送到 RabbitMQ 的 C++ 服務。

> **目前的版本無法建置主要服務。** 標頭檔搬移後，`Dockerfile` 與 `main.cpp` 的路徑沒有一起更新。測試程式 `getDATA.cpp` 不受影響。見[已知的建置問題](docs/development.md#已知的建置問題)。

## 用途

這個服務只負責讀取資料並放進訊息佇列。儲存、分析或顯示由接收端處理，接收端不必使用廠商函式庫。

## 驗證狀態

- 實機：尚未驗證，repo 內沒有測試條件或紀錄。
- `docker compose up`：無法完成建置，原因如上。
- `getDATA.cpp`：以下方的標頭路徑通過語法檢查，尚未連結與執行。
- 沒有模擬模式，必須連接 PET-AR400 才能取得資料。

## 快速開始

先用測試程式確認能連到模組。需要 x86-64 Linux 與 `g++`。

1. 下載專案：

   ```bash
   git clone https://github.com/JW-Albert/ICP-DAS_PET-AR400.git
   cd ICP-DAS_PET-AR400
   ```

2. 將 `getDATA.cpp` 中 `IPadd` 的值改成你的模組位址。
3. 編譯並執行：

   ```bash
   g++ -o getDATA getDATA.cpp -I./services/daq -L./services/daq/include/hsdaq -lhsdaq -lpthread
   ./getDATA
   ```

連線成功後，終端會持續印出各通道的數值，格式為 `Channel1: 0.012345, Channel2: 0.023456`。測試程式固定讀取 2 個通道，取樣率為 12,800 Hz。

## 訊息格式

主要服務每累積 `SENSOR_SAMPLERATE` 個數值，就送出一則 JSON：

```json
{ "data": [{"Channel": 1, "Value": 1.23456}, {"Channel": 2, "Value": 2.34567}] }
```

- 數值依通道順序交錯排列，通道編號從 1 開始。
- 累積數量是所有通道的總和。設定為 4 通道、12,800 時，每則訊息包含每通道 3,200 個值。
- 訊息沒有時間戳與序號，接收端無法判斷是否遺漏。

全部環境變數見[設定說明](docs/configuration.md)。

## 架構

```mermaid
flowchart LR
    D["PET-AR400"] -->|"TCP 9999、10010"| S["daq 服務<br/>HSDAQ 函式庫"]
    S -->|"JSON，AMQP 5672"| Q["RabbitMQ"]
    Q --> C["接收端<br/>不在本 repo"]
```

| 位置 | 內容 |
|---|---|
| `getDATA.cpp` | 只印到終端的連線測試程式 |
| `services/daq/` | 採集服務、Dockerfile 與廠商函式庫 |
| `services/docker-compose.yaml` | 採集服務與 RabbitMQ |

## 關鍵設計決策

- **用 RabbitMQ 分開採集與處理。** 接收端重新啟動時，採集不必停止。代價是多一個服務要維護。
- **累積後再發送。** 避免每個數值都送一則訊息。代價是增加延遲，而 JSON 的體積也比二進位格式大。
- **採集與發送在同一個執行緒。** 程式較簡單，代價是 RabbitMQ 變慢時，資料會堆在模組的緩衝區。

## 限制

- 主要服務目前無法建置。
- 只有啟動時會重試 RabbitMQ 連線。執行中斷線不會重連，之後的資料會遺失。
- 程式不會建立佇列。佇列不存在時，訊息會被 RabbitMQ 丟棄，請先建立。
- 主要服務不檢查模組的緩衝區溢位，發生時沒有提示。
- `SENSOR_SAMPLERATE` 不能被 `SENSOR_CHANNEL` 整除時，從第二則訊息起通道編號會錯位。

## 文件

- [設定說明](docs/configuration.md)
- [編譯與除錯](docs/development.md)

## 授權

本 repo 目前沒有 `LICENSE` 檔案。`services/daq/include/hsdaq/` 是 ICP DAS 提供的 HSDAQ 函式庫，請依 [ICP DAS](https://www.icpdas.com/) 的授權條款使用。
