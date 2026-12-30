# 編譯與除錯

回到 [README](../README.md)。

## 需求

- x86-64 Linux。`libhsdaq` 只有這個平台的版本。
- `g++`。主要服務另外需要 RabbitMQ C 函式庫，在 Debian 上是 `librabbitmq-dev`。

`libhsdaq.a` 與 `libhsdaq.so` 內容相同，都是靜態函式庫，所以執行時不需要另外指定函式庫路徑。

`windows2linux.h` 定義 HSDAQ 標頭檔用到的 Windows 型別名稱，例如 `HANDLE` 與 `DWORD`，必須在 `hsdaql.h` 之前引入。

## 已知的建置問題

commit `bd83184` 把廠商檔案移到 `services/daq/include/`，但下列位置沒有更新：

| 位置 | 問題 |
|---|---|
| `services/daq/Dockerfile` | `COPY` 仍從 `services/daq/` 根層複製四個廠商檔案，檔案已不在那裡 |
| `services/daq/main.cpp` | 引入 `./include/hsdaql/hsdaql.h`，實際目錄是 `hsdaq` |
| `services/daq/main.cpp` | `hsdaql.h` 在 `windows2linux.h` 之前引入，型別尚未定義 |

搬移前的 commit `db45337`，`Dockerfile` 與標頭檔的路徑一致，但沒有重新建置確認。

## 修正後的手動編譯指令

路徑與引入順序修正後，在專案根目錄執行。這個指令尚未驗證：

```bash
g++ -std=c++14 -o main services/daq/main.cpp \
    -I/usr/include/rabbitmq-c \
    -L./services/daq/include/hsdaq \
    -lrabbitmq -lhsdaq -lpthread
```

執行前要設定[所有環境變數](configuration.md)。

## 除錯

| 現象 | 檢查項目 |
|---|---|
| `Failed to connect to device.` | 模組位址、網路，以及 9999 與 10010 埠 |
| 一直出現 `Failed to open RabbitMQ connection. Retrying...` | RabbitMQ 是否啟動、`MQ_HOST` 是否正確 |
| `Failed to set scan parameters.` | 通道數與取樣率是否在模組支援範圍內 |
| 顯示已送出，但佇列沒有訊息 | 佇列是否已建立，名稱是否與 `MQ_QUEUE` 相同 |

`getDATA` 失敗時會印出 `Error code 0x...`，主要服務不會印出錯誤碼。要查原因時，先用 `getDATA` 測試。
