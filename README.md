# ICP-DAS PET-AR400 資料獲取系統

本專案為 ICP-DAS PET-AR400 資料獲取設備的資料採集與傳輸系統，支援透過 TCP/IP 連接設備進行高速類比輸入掃描，並將資料透過 RabbitMQ 訊息佇列進行傳輸。

## 專案結構

```
ICP-DAS_PET-AR400/
├── getDATA.cpp              # 簡單的資料獲取測試程式
├── run.txt                  # 編譯指令參考
├── services/
│   ├── docker-compose.yaml  # Docker Compose 配置檔
│   └── daq/
│       ├── Dockerfile       # DAQ 服務 Docker 映像檔
│       ├── main.cpp         # 主要資料獲取程式（整合 RabbitMQ）
│       └── include/
│           ├── hsdaq/       # ICP-DAS HSDAQ 函式庫
│           │   ├── hsdaql.h
│           │   ├── libhsdaq.a
│           │   └── libhsdaq.so
│           └── w2l/         # Windows to Linux 轉換標頭檔
│               └── windows2linux.h
└── README.md
```

## 功能特性

- 透過 TCP/IP 連接 ICP-DAS PET-AR400 設備
- 支援多通道類比輸入掃描
- 可配置的取樣率與通道數
- 將資料以 JSON 格式發送至 RabbitMQ 訊息佇列
- 支援 Docker 容器化部署
- 自動重連機制（RabbitMQ 連接失敗時）

## 系統需求

### 開發環境
- GCC/G++ 編譯器
- CMake 3.27.6 或以上
- RabbitMQ-C 函式庫
- ICP-DAS HSDAQ 函式庫

### 執行環境
- Docker 與 Docker Compose
- Debian 11 (bullseye) 或相容的 Linux 發行版

## 快速開始

### 使用 Docker Compose（推薦）

1. 設定環境變數（可選）

   在 `services/docker-compose.yaml` 中已設定預設值，或可透過環境變數覆蓋：

   ```bash
   export MQ_USER=your_username
   export MQ_PASS=your_password
   ```

2. 啟動服務

   ```bash
   cd services
   docker-compose up -d
   ```

3. 查看服務狀態

   ```bash
   docker-compose ps
   ```

4. 查看日誌

   ```bash
   docker-compose logs -f daq
   ```

### 手動編譯執行

1. 編譯程式

   ```bash
   g++ -std=c++14 -o main services/daq/main.cpp \
       -I/usr/include/rabbitmq-c \
       -L/usr/local/lib \
       -L./services/daq/include/hsdaq/ \
       -lrabbitmq -lhsdaq -lpthread
   ```

2. 設定環境變數

   ```bash
   export MQ_HOST=localhost
   export RABBITMQ_DEFAULT_USER=user
   export RABBITMQ_DEFAULT_PASS=password
   export MQ_QUEUE=C1
   export SENSOR_IP=192.168.9.40
   export SENSOR_CHANNEL=4
   export SENSOR_SAMPLERATE=12800
   export SENSOR_TARGETCNT=0
   export SENSOR_GAIN=0
   export SENSOR_TRIGGERMODE=0
   export SENSOR_DATATRANSMETHOD=0
   export SENSOR_AUTORUN=0
   ```

3. 執行程式

   ```bash
   ./main
   ```

## 配置說明

### 環境變數配置

| 變數名稱 | 說明 | 預設值 | 範例 |
|---------|------|--------|------|
| `MQ_HOST` | RabbitMQ 主機位址 | `mq` | `localhost` |
| `RABBITMQ_DEFAULT_USER` | RabbitMQ 使用者名稱 | `user` | `admin` |
| `RABBITMQ_DEFAULT_PASS` | RabbitMQ 密碼 | `password` | `secret123` |
| `MQ_QUEUE` | RabbitMQ 佇列名稱 | `C1` | `sensor_data` |
| `SENSOR_IP` | PET-AR400 設備 IP 位址 | `192.168.9.40` | `192.168.1.100` |
| `SENSOR_CHANNEL` | 類比輸入通道數 | `4` | `8` |
| `SENSOR_SAMPLERATE` | 取樣率（Hz） | `12800` | `25600` |
| `SENSOR_TARGETCNT` | 目標取樣數量 | `0` | `10000` |
| `SENSOR_GAIN` | 增益設定 | `0` | `1` |
| `SENSOR_TRIGGERMODE` | 觸發模式 | `0` | `1` |
| `SENSOR_DATATRANSMETHOD` | 資料傳輸方式 | `0` | `1` |
| `SENSOR_AUTORUN` | 自動執行模式 | `0` | `1` |

### PET-AR400 連接設定

程式透過 TCP/IP 連接設備，連接字串格式為：
```
IP位址,9999,10010
```

其中：
- `9999` 為控制埠
- `10010` 為資料埠

## 資料格式

發送至 RabbitMQ 的資料為 JSON 格式：

```json
{
  "data": [
    {"Channel": 1, "Value": 1.23456},
    {"Channel": 2, "Value": 2.34567},
    {"Channel": 3, "Value": 3.45678},
    {"Channel": 4, "Value": 4.56789}
  ]
}
```

資料會累積到指定的取樣數（`SENSOR_SAMPLERATE`）後一次性發送。

## 服務說明

### DAQ 服務

資料獲取服務，負責：
- 連接到 PET-AR400 設備
- 執行類比輸入掃描
- 讀取緩衝區資料
- 將資料格式化為 JSON 並發送至 RabbitMQ

### RabbitMQ 服務

訊息佇列服務，提供：
- 訊息佇列管理
- Web 管理介面（埠號 15672）
- AMQP 協定支援（埠號 5672）

## 開發說明

### 測試程式

`getDATA.cpp` 為簡單的測試程式，可直接連接到設備並輸出資料至終端，不包含 RabbitMQ 功能。

編譯方式：

```bash
gcc -o getDATA getDATA.cpp \
    -I./services/daq/include \
    -L./services/daq/include/hsdaq \
    -lhsdaq -lm
```

### Windows to Linux 轉換

`windows2linux.h` 提供 Windows API 到 Linux 的型別定義轉換，使 Windows 版本的 HSDAQ 函式庫可在 Linux 環境下使用。

## 故障排除

### 連接失敗

- 確認 PET-AR400 設備 IP 位址正確
- 檢查網路連線
- 確認設備控制埠（9999）與資料埠（10010）未被防火牆阻擋

### RabbitMQ 連接失敗

- 確認 RabbitMQ 服務已啟動
- 檢查 `MQ_HOST` 環境變數設定
- 確認使用者名稱與密碼正確
- 查看服務日誌：`docker-compose logs mq`

### 資料讀取錯誤

- 檢查通道數設定是否超出設備支援範圍
- 確認取樣率設定在設備支援範圍內
- 查看錯誤碼：程式會輸出 `Error code 0xXXXX`，可參考 `hsdaql.h` 中的錯誤定義

## 授權

本專案使用 ICP-DAS HSDAQ 函式庫，請遵循 ICP-DAS 的授權條款。

## 參考資料

- [ICP-DAS 官方網站](https://www.icpdas.com/)
- [RabbitMQ 文件](https://www.rabbitmq.com/documentation.html)