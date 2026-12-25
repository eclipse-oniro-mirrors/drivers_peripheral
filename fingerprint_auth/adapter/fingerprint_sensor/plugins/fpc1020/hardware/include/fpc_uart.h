/*
 * Copyright (c) 2024-2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef FPC_UART_H
#define FPC_UART_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <termios.h>
#include <sysexits.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <ctype.h>
#include <malloc.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/file.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    UART_DATA_BITS_7 = 7,
    UART_DATA_BITS_8 = 8,
    UART_STOP_BITS_1 = 1,
    UART_STOP_BITS_2 = 2,
    UART_CHAR_READ_TIMEOUT_UNIT = 1,
    UART_MIN_READ_BYTES = 0,
    UART_BAUD_115200 = 115200,
    UART_BAUD_921600 = 921600,
    UART_BAUD_1000000 = 1000000,
    UART_BAUD_2000000 = 2000000,
    UART_BAUD_3000000 = 3000000,
    UART_STATUS_PRESENT_FLAG = 1,
    UART_STATUS_TX_QUEUE_FLAG = (1 << 1),
    UART_STATUS_RX_DATA_FLAG = (1 << 2),
};

#define UART_PARITY_NONE 'N'
#define UART_PARITY_ODD 'O'
#define UART_PARITY_EVEN 'E'

int UartOpen(char *serialName);
int UartClose(int fd);
int UartSetConfig(int fd, int speed, int bits, char parity, int stopBits);
int UartWrite(int fd, uint8_t *buffer, unsigned int length);
int UartRead(int fd, uint8_t *buffer, unsigned int length,
    unsigned int msTimeout, unsigned int msIntervalTimeout);
int UartStatus(int fd, unsigned int *status, unsigned int msTimeout);
int UartFlush(int fd);

#ifdef __cplusplus
}
#endif

#endif // FPC_UART_H
