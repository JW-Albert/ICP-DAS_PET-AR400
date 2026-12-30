# 設定說明

主要服務 `services/daq/main.cpp` 只從環境變數讀取設定。回到 [README](../README.md)。

程式本身沒有預設值，缺少任何一個 `SENSOR_` 數值變數都會在啟動時崩潰。下表的「Compose 設定值」寫在 `services/docker-compose.yaml`。

| 變數 | 說明 | Compose 設定值 |
|---|---|---|
| `MQ_HOST` | RabbitMQ 主機，埠固定為 5672 | `mq` |
| `RABBITMQ_DEFAULT_USER` | RabbitMQ 使用者 | 由 `MQ_USER` 帶入 |
| `RABBITMQ_DEFAULT_PASS` | RabbitMQ 密碼 | 由 `MQ_PASS` 帶入 |
| `MQ_QUEUE` | 佇列名稱，須事先建立 | `C1` |
| `SENSOR_IP` | PET-AR400 的位址 | 請改成你的模組位址 |
| `SENSOR_CHANNEL` | 類比輸入通道數 | `4` |
| `SENSOR_SAMPLERATE` | 取樣率，也是每則訊息的數值總數 | `12800` |
| `SENSOR_TARGETCNT` | 目標取樣數 | `0` |
| `SENSOR_GAIN` | 增益代碼 | `0` |
| `SENSOR_TRIGGERMODE` | 觸發模式代碼 | `0` |
| `SENSOR_DATATRANSMETHOD` | 資料傳輸方式代碼 | `0` |
| `SENSOR_AUTORUN` | 自動執行 | `0` |

`SENSOR_GAIN` 之後的代碼會直接傳給 `HS_SetAIScanParam()`，意義請查 ICP DAS 的 HSDAQ 手冊。

## 修改方式

只有 RabbitMQ 帳號與密碼能用 shell 的環境變數覆蓋，啟動前請設定自己的值：

```bash
export MQ_USER=your_username
export MQ_PASS=your_password
```

其他設定要直接修改 `services/docker-compose.yaml` 的 `x-daq-config` 區段。

## 模組連線

程式以 `<IP>,9999,10010` 格式的字串連線，`9999` 是控制埠，`10010` 是資料埠。兩個埠都不能被防火牆阻擋。
