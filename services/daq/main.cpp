/**
 * @file main.cpp
 * @brief ICP-DAS PET-AR400 資料獲取與 RabbitMQ 傳輸服務
 * @details 此程式連接到 PET-AR400 設備進行資料採集，並將資料透過 RabbitMQ 訊息佇列傳輸
 *          支援透過環境變數進行配置，適合容器化部署
 */

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include <termios.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/select.h>
#include <amqp.h>                        // RabbitMQ C 函式庫
#include <amqp_tcp_socket.h>             // RabbitMQ TCP Socket
#include "./include/hsdaql/hsdaql.h"     // ICP-DAS HSDAQ 函式庫
#include "./include/w2l/windows2linux.h" // Windows 到 Linux 型別轉換

// ============================================================================
// 環境變數配置（從環境變數讀取配置參數）
// ============================================================================

char *MQ_HOST = getenv("MQ_HOST");                                   // RabbitMQ 主機位址
char *MQ_USER = getenv("RABBITMQ_DEFAULT_USER");                     // RabbitMQ 使用者名稱
char *MQ_PASS = getenv("RABBITMQ_DEFAULT_PASS");                     // RabbitMQ 密碼
char *MQ_QUEUE = getenv("MQ_QUEUE");                                 // RabbitMQ 佇列名稱
const char *SENSOR_IP = getenv("SENSOR_IP");                         // PET-AR400 設備 IP 位址
int SENSOR_CHANNEL = atoi(getenv("SENSOR_CHANNEL"));                 // 類比輸入通道數
int SENSOR_SAMPLERATE = atoi(getenv("SENSOR_SAMPLERATE"));           // 取樣率（Hz）
int SENSOR_TARGETCNT = atoi(getenv("SENSOR_TARGETCNT"));             // 目標取樣數量
int SENSOR_GAIN = atoi(getenv("SENSOR_GAIN"));                       // 增益設定
int SENSOR_TRIGGERMODE = atoi(getenv("SENSOR_TRIGGERMODE"));         // 觸發模式
int SENSOR_DATATRANSMETHOD = atoi(getenv("SENSOR_DATATRANSMETHOD")); // 資料傳輸方式
int SENSOR_AUTORUN = atoi(getenv("SENSOR_AUTORUN"));                 // 自動執行模式

#define BUFFERSIZE 1000 // 每次從設備讀取的緩衝區大小

/**
 * @brief 取得格式化的時間字串
 * @param buffer 輸出緩衝區
 * @param buffer_size 緩衝區大小
 * @details 將當前時間格式化為 "YY_MM_DD_HH_MM_SS" 格式
 */
void get_formatted_time(char *buffer, size_t buffer_size)
{
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);

    strftime(buffer, buffer_size, "%y_%m_%d_%H_%M_%S", tm_info);
}

/**
 * @brief 建立 RabbitMQ 連接
 * @return 成功返回連接狀態，失敗則程式終止
 * @details 建立與 RabbitMQ 伺服器的 TCP 連接，包含自動重試機制
 *          連接流程：建立連接 -> 開啟 Socket -> 登入 -> 開啟頻道
 */
amqp_connection_state_t establish_rabbitmq_connection()
{
    const int retry_interval = 1000; // 重試間隔（毫秒）
    amqp_connection_state_t conn;

    // 持續重試直到連接成功
    while (1)
    {
        // 建立新的 RabbitMQ 連接
        conn = amqp_new_connection();
        amqp_socket_t *socket = amqp_tcp_socket_new(conn);
        if (!socket)
        {
            fprintf(stderr, "Failed to create RabbitMQ socket.\n");
            usleep(retry_interval * 1000); // 等待後重試
            continue;
        }

        // 開啟 TCP Socket 連接到 RabbitMQ 伺服器（預設埠 5672）
        int status = amqp_socket_open(socket, MQ_HOST, 5672);
        if (status != AMQP_STATUS_OK)
        {
            fprintf(stderr, "Failed to open RabbitMQ connection. Retrying...\n");
            amqp_destroy_connection(conn);
            usleep(retry_interval * 1000);
            continue;
        }

        // 登入 RabbitMQ 伺服器
        // 參數說明：連接, vhost, channel_max, frame_max, heartbeat, 認證方法, 使用者, 密碼
        amqp_rpc_reply_t login_reply = amqp_login(
            conn, "/", 0, 131072, 0, AMQP_SASL_METHOD_PLAIN, MQ_USER, MQ_PASS);
        if (login_reply.reply_type != AMQP_RESPONSE_NORMAL)
        {
            fprintf(stderr, "Failed to login to RabbitMQ. Retrying...\n");
            amqp_destroy_connection(conn);
            usleep(retry_interval * 1000);
            continue;
        }

        // 開啟頻道 1
        amqp_channel_open(conn, 1);
        amqp_rpc_reply_t channel_reply = amqp_get_rpc_reply(conn);
        if (channel_reply.reply_type != AMQP_RESPONSE_NORMAL)
        {
            fprintf(stderr, "Failed to open channel. Retrying...\n");
            amqp_connection_close(conn, AMQP_REPLY_SUCCESS);
            amqp_destroy_connection(conn);
            usleep(retry_interval * 1000);
            continue;
        }

        fprintf(stderr, "RabbitMQ connection established.\n");
        return conn;
    }

    // 理論上不會執行到此（無限迴圈）
    fprintf(stderr, "Exceeded maximum retries. Exiting...\n");
    exit(EXIT_FAILURE);
}

/**
 * @brief 檢查 RabbitMQ 連接是否仍有效
 * @param conn RabbitMQ 連接狀態
 * @return 1 表示連接有效，0 表示連接已斷開
 * @details 透過嘗試發送一個空訊息來檢測連接狀態
 * @note 目前此函數在程式碼中未被使用（已註解）
 */
int is_rabbitmq_connected(amqp_connection_state_t conn)
{
    // 嘗試發送一個空訊息來測試連接
    int status = amqp_basic_publish(
        conn, 1, amqp_cstring_bytes(""), amqp_empty_bytes, 0, 0, NULL, amqp_empty_bytes);

    if (status != AMQP_STATUS_OK)
    {
        fprintf(stderr, "RabbitMQ connection lost. Status: %d\n", status);
        return 0; // 連接已斷開
    }

    return 1; // 連接仍有效
}

/**
 * @brief 發送資料到 RabbitMQ
 * @param conn RabbitMQ 連接狀態
 * @param data 要發送的浮點數資料陣列
 * @param size_of_data 資料大小（位元組）
 * @param count 資料點數量
 * @details 將資料格式化為 JSON 格式並發送到 RabbitMQ 指定的佇列
 *          JSON 格式：{"data": [{"Channel": 1, "Value": 1.23456}, ...]}
 */
void send_to_rabbitmq(amqp_connection_state_t conn, const float *data, int size_of_data, size_t count)
{
    // 計算所需緩衝區大小（每個 JSON 對象約 64 字節，加上固定部分）
    size_t estimated_size = count * 64 + 20;
    char *json_data = (char *)malloc(estimated_size); // 動態分配記憶體
    if (!json_data)
    {
        fprintf(stderr, "Failed to allocate memory for JSON data.\n");
        return;
    }

    // 構建 JSON 開始部分
    strcpy(json_data, "{ \"data\": [");
    size_t json_len = strlen(json_data);

    // 構建 JSON 資料陣列
    for (size_t i = 0; i < count; i++)
    {
        char buffer[64];
        // 格式化每個資料點：計算通道編號（循環使用通道數）
        int written = snprintf(buffer, sizeof(buffer),
                               "{\"Channel\": %d, \"Value\": %.5f}",
                               (int)(i % SENSOR_CHANNEL) + 1, data[i]);

        // 檢查緩衝區溢位
        if (written < 0 || json_len + written >= estimated_size - 3)
        {
            fprintf(stderr, "Buffer overflow detected while building JSON data.\n");
            free(json_data); // 釋放記憶體
            return;
        }

        strcat(json_data, buffer);
        json_len += written;

        // 只有在不是最後一個項目時才添加逗號
        if (i < count - 1)
        {
            strcat(json_data, ", ");
            json_len += 2;
        }
    }

    // 添加 JSON 結尾部分
    strcat(json_data, "] }");

    // 發佈資料到 RabbitMQ 佇列
    // 參數說明：連接, 頻道, 交換器(空字串=預設), 佇列名稱, 強制, 立即, 屬性, 訊息內容
    amqp_bytes_t body = {.len = strlen(json_data), .bytes = json_data};
    if (amqp_basic_publish(conn, 1, amqp_cstring_bytes(""),
                           amqp_cstring_bytes(MQ_QUEUE), 0, 0, NULL, body) != AMQP_STATUS_OK)
    {
        fprintf(stderr, "Failed to publish data to RabbitMQ.\n");
    }

    // 釋放動態分配的記憶體
    free(json_data);

    // 輸出發送日誌
    char time_str[20];
    get_formatted_time(time_str, sizeof(time_str));
    fprintf(stderr, "%d's of data sent to RabbitMQ at %s\n", size_of_data / 4, time_str);
}

/**
 * @brief 主程式入口
 * @return 0 表示正常結束，-1 表示初始化失敗
 * @details 初始化 RabbitMQ 和 PET-AR400 設備，持續讀取資料並發送到 RabbitMQ
 */
I32 main(void)
{
    // 輸出當前配置參數（用於除錯）
    fprintf(stderr, "MQ_HOST: %s\n", MQ_HOST);
    fprintf(stderr, "MQ_USER: %s\n", MQ_USER);
    fprintf(stderr, "MQ_PASS: %s\n", MQ_PASS);
    fprintf(stderr, "MQ_QUEUE: %s\n", MQ_QUEUE);
    fprintf(stderr, "SENSOR_IP: %s\n", SENSOR_IP);
    fprintf(stderr, "SENSOR_CHANNEL: %d\n", SENSOR_CHANNEL);
    fprintf(stderr, "SENSOR_SAMPLERATE: %d\n", SENSOR_SAMPLERATE);
    fprintf(stderr, "SENSOR_TARGETCNT: %d\n", SENSOR_TARGETCNT);
    fprintf(stderr, "SENSOR_GAIN: %d\n", SENSOR_GAIN);
    fprintf(stderr, "SENSOR_TRIGGERMODE: %d\n", SENSOR_TRIGGERMODE);
    fprintf(stderr, "SENSOR_DATATRANSMETHOD: %d\n", SENSOR_DATATRANSMETHOD);
    fprintf(stderr, "SENSOR_AUTORUN: %d\n", SENSOR_AUTORUN);

    // 變數宣告
    HANDLE hHS;                    // PET-AR400 設備控制代碼
    float fdataBuffer[BUFFERSIZE]; // 從設備讀取的臨時緩衝區
    size_t accumulatedCount = 0;   // 累積的資料點計數
    // 累積資料緩衝區：大小 = 取樣率 × 通道數（可容納一秒的資料）
    float accumulatedData[SENSOR_SAMPLERATE * SENSOR_CHANNEL];

    // ========================================================================
    // RabbitMQ 初始化
    // ========================================================================
    amqp_connection_state_t conn = establish_rabbitmq_connection();

    // ========================================================================
    // PET-AR400 設備初始化
    // ========================================================================
    // 建立連接字串：格式為 "IP位址,控制埠,資料埠"
    char tmp[128] = {0};
    sprintf(tmp, "%s,9999,10010", SENSOR_IP);
    fprintf(stderr, "Connecting to device...\n");
    hHS = HS_Device_Create(tmp);
    if (hHS == false)
    {
        fprintf(stderr, "Failed to connect to device.\n");
        return -1;
    }

    // 設定類比輸入掃描參數
    // 參數說明：通道數, 增益, 觸發模式, 取樣率, 目標取樣數, 資料傳輸方式, 自動執行
    if (!HS_SetAIScanParam(hHS, SENSOR_CHANNEL, SENSOR_GAIN, SENSOR_TRIGGERMODE,
                           SENSOR_SAMPLERATE, SENSOR_TARGETCNT,
                           SENSOR_DATATRANSMETHOD, SENSOR_AUTORUN))
    {
        fprintf(stderr, "Failed to set scan parameters.\n");
        HS_Device_Release(hHS);
        return -1;
    }

    // 開始類比輸入掃描
    if (!HS_StartAIScan(hHS))
    {
        fprintf(stderr, "Failed to start AI scan.\n");
        HS_Device_Release(hHS);
        return -1;
    }

    // 清除類比輸入緩衝區（清除舊資料）
    if (!HS_ClearAIBuffer(hHS))
    {
        fprintf(stderr, "Failed to clear AI buffer.\n");
        HS_Device_Release(hHS);
        return -1;
    }

    fprintf(stderr, "Start Scan\n");

    char time_str[20]; // 時間字串緩衝區

    // ========================================================================
    // 主迴圈：持續讀取資料並發送到 RabbitMQ
    // ========================================================================
    int count = 0; // 發送批次計數器
    while (1)
    {
        WORD BufferStatus = 0; // 緩衝區狀態
        UL32 ulleng = 0;       // 緩衝區中可用資料長度

        // 取得緩衝區狀態與可用資料長度
        if (!HS_GetAIBufferStatus(hHS, &BufferStatus, &ulleng))
        {
            fprintf(stderr, "Failed to get AI buffer status.\n");
            break;
        }

        // 如果有資料可讀
        if (ulleng)
        {
            // 計算實際讀取大小（不超過緩衝區大小）
            UL32 size = (ulleng > BUFFERSIZE) ? BUFFERSIZE : ulleng;
            UL32 readsize = HS_GetAIBuffer(hHS, fdataBuffer, size);

            if (readsize)
            {
                // 將讀取的資料加入累積緩衝區
                for (I32 i = 0; i < readsize; i++)
                {
                    accumulatedData[accumulatedCount++] = fdataBuffer[i];

                    // 當累積的資料達到取樣率（即累積一秒的資料）時，發送到 RabbitMQ
                    if (accumulatedCount >= SENSOR_SAMPLERATE)
                    {
                        // RabbitMQ 連接檢查與重連（目前註解，可啟用以支援自動重連）
                        /*if (!is_rabbitmq_connected(conn)) {
                            fprintf(stderr, "RabbitMQ connection lost. Attempting to reconnect...\n");
                            amqp_connection_close(conn, AMQP_REPLY_SUCCESS);
                            amqp_destroy_connection(conn);
                            conn = establish_rabbitmq_connection();  // 重新建立連接
                            if (conn == NULL) {
                                fprintf(stderr, "Failed to reconnect to RabbitMQ. Exiting...\n");
                                break;
                            }
                        }*/

                        count++;
                        get_formatted_time(time_str, sizeof(time_str));
                        fprintf(stderr, "The %d is Sending data to RabbitMQ at %s\n", count, time_str);

                        // 發送累積的資料到 RabbitMQ
                        send_to_rabbitmq(conn, accumulatedData, sizeof(accumulatedData), accumulatedCount);

                        accumulatedCount = 0; // 清除累積資料計數器
                    }
                }
            }
        }
    }

    // ========================================================================
    // 清理資源
    // ========================================================================
    // 停止類比輸入掃描
    HS_StopAIScan(hHS);
    fprintf(stderr, "Scan stopped\n");

    // 釋放設備連接
    HS_Device_Release(hHS);
    fprintf(stderr, "Device released\n");

    // 關閉 RabbitMQ 連接
    amqp_connection_close(conn, AMQP_REPLY_SUCCESS);
    amqp_destroy_connection(conn);

    return 0;
}
