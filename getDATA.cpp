/**
 * @file getDATA.cpp
 * @brief ICP-DAS PET-AR400 資料獲取測試程式
 * @details 此程式用於測試連接到 PET-AR400 設備並讀取類比輸入資料
 *          資料會直接輸出到終端，不包含 RabbitMQ 傳輸功能
 */

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <termios.h> // 終端控制，用於設定非標準輸入模式
#include <unistd.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/select.h>

#include "./include/w2l/windows2linux.h" // Windows 到 Linux 型別轉換
#include "./include/hsdaq/hsdaql.h"		 // ICP-DAS HSDAQ 函式庫

/**
 * @brief 改變終端輸入模式
 * @param dir 方向：1 = 設定非標準模式（無緩衝、無回顯），0 = 恢復原始模式
 * @details 用於實現類似 Windows kbhit() 的功能，允許非阻塞鍵盤輸入檢測
 */
void changemode(int dir)
{
	static struct termios oldt, newt;

	if (dir == 1)
	{
		// 儲存當前終端設定並設定為非標準模式
		tcgetattr(STDIN_FILENO, &oldt);
		newt = oldt;
		newt.c_lflag &= ~(ICANON | ECHO); // 關閉標準輸入與回顯
		tcsetattr(STDIN_FILENO, TCSANOW, &newt);
	}
	else
	{
		// 恢復原始終端設定
		tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
	}
}

/**
 * @brief 檢測鍵盤是否有輸入（非阻塞）
 * @return 有輸入返回非零值，否則返回 0
 * @details Linux 版本的 kbhit() 函數，用於檢測標準輸入是否有資料可讀
 */
int kbhit(void)
{
	struct timeval tv;
	fd_set rdfs;

	// 設定超時時間為 0（立即返回）
	tv.tv_sec = 0;
	tv.tv_usec = 0;

	// 設定要檢查的檔案描述符集合
	FD_ZERO(&rdfs);
	FD_SET(STDIN_FILENO, &rdfs);

	// 檢查標準輸入是否有資料可讀
	select(STDIN_FILENO + 1, &rdfs, NULL, NULL, &tv);
	return FD_ISSET(STDIN_FILENO, &rdfs);
}

// 函數宣告（Windows 相容性）
UL32 GetTickCount();
I32 msleep(L32 msec);
#define Sleep msleep // 將 Sleep 定義為 msleep，用於跨平台相容

/**
 * @brief 主程式入口
 * @return 0 表示正常結束
 * @details 連接到 PET-AR400 設備，設定掃描參數，持續讀取並顯示類比輸入資料
 */
I32 main(void)
{
	HANDLE hHS;							// 設備控制代碼
	const char *IPadd = "192.168.9.40"; // PET-AR400 設備 IP 位址

	bool ret = false;		// 函數返回值
	I16 chCnt = 2;			// 類比輸入通道數
	L32 sampleRate = 12800; // 取樣率（Hz）

	// 建立連接字串：格式為 "IP位址,控制埠,資料埠"
	char tmp[128] = {0};
	sprintf(tmp, "%s,9999,10010", IPadd);

	// 步驟 1: 建立與 PET-AR400 的 TCP 連接
	printf("Connecting to device...\n");
	hHS = HS_Device_Create(tmp);
	if (hHS == NULL)
	{
		printf("Failed to connect to device.\n");
		return 0;
	}

	// 設定終端為非標準輸入模式（目前註解，可啟用以支援鍵盤中斷）
	// changemode(1);

	// 步驟 2: 設定類比輸入掃描參數
	// 參數說明：通道數, 增益, 觸發模式, 取樣率, 目標取樣數, 資料傳輸方式, 自動執行
	ret = HS_SetAIScanParam(hHS, chCnt, 0, 0, sampleRate, 0, 0, 0);

	if (ret == false)
	{
		printf("Error code 0x%x\r\n", HS_GetLastError());
		return 0;
	}

	// 步驟 3: 開始類比輸入掃描
	ret = HS_StartAIScan(hHS);
	if (ret == false)
	{
		printf("Error code 0x%x\r\n", HS_GetLastError());
		return 0;
	}

	// 資料緩衝區相關變數
	WORD BufferStatus = 0;		   // 緩衝區狀態
#define BUFFERSIZE 1000			   // 每次讀取的緩衝區大小
	float fdataBuffer[BUFFERSIZE]; // 資料緩衝區
	UL32 ulleng = 0;			   // 緩衝區中可用資料長度
	U32 remChannel = 0;			   // 剩餘通道計數器（用於格式化輸出）

	// 錯誤計數器（預留，目前未使用）
	UL32 CH1checkerror = 0;
	UL32 CH7checkerror = 0;
	UL32 otherCHcheckerror = 0;
	bool quit = false; // 退出標記

	// 步驟 4: 主迴圈 - 持續讀取並顯示資料
	while (quit == false)
	{
		// 取得緩衝區狀態與可用資料長度
		ret = HS_GetAIBufferStatus(hHS, &BufferStatus, &ulleng);
		if (ret == false)
		{
			printf("Error code 0x%x\r\n", HS_GetLastError());
			break;
		}

		// 檢查緩衝區狀態錯誤
		if (BufferStatus >= 2)
		{
			if (BufferStatus >> 1 & 0x1)
				printf("AI buffer overflow\r\n"); // 緩衝區溢位
			else if (BufferStatus >> 2 & 0x1)
				printf("AI scan stop\r\n"); // 掃描已停止
			else
				printf("other error\r\n"); // 其他錯誤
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
				// 格式化輸出資料：依通道順序顯示
				for (I32 i = 0; i < readsize; i++)
				{
					// 判斷是否為新的一組通道資料開始
					if ((remChannel % chCnt) == 0)
					{
						if (i > 0)
						{
							printf("\n"); // 前一組資料結束，換行開始新的一組
						}
						printf("Channel%u: %f", remChannel % chCnt + 1, fdataBuffer[i]);
					}
					else
					{
						// 同一組資料的其他通道，用逗號分隔
						printf(", Channel%u: %f", remChannel % chCnt + 1, fdataBuffer[i]);
					}
					remChannel++;
				}
				printf("\n"); // 輸出完所有資料後換行
			}
			else
			{
				printf("No data read (x)\n");
			}
		}

		// 鍵盤中斷功能（目前註解，可啟用以支援按 'q' 或 'Q' 退出）
		/*if (kbhit())
		{
			char ch = getchar();
			printf("%c", ch);
			if (ch == 'q' || ch == 'Q')
				break;  // 按 'q' 或 'Q' 退出迴圈
		}*/
	}

	// 步驟 5: 停止類比輸入掃描
	HS_StopAIScan(hHS);
	printf("Stop Scan\r\n");

	// 步驟 6: 關閉設備連接
	HS_Device_Release(hHS);
	printf("Device released\r\n");

	return 0;
}
