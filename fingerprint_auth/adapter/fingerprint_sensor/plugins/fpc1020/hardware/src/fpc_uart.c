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

#include "fpc_uart.h"
#include "fingerprint_log.h"

#undef LOG_TAG
#define LOG_TAG "FPC1020_SENSOR"

#include "securec.h"

#include <stdbool.h>
#include <string.h>

enum {
    MS_PER_SEC = 1000,
    US_PER_MS = 1000,
    NS_PER_MS = 1000000,
    MAX_UART_READ_ITERATIONS = 100000,
};

typedef struct {
    unsigned int bytesRead;
    unsigned int endTimeMs;
    unsigned int msTimeout;
    unsigned int msIntervalTimeout;
} UartReadContext;

static unsigned int UartGetTickCountMs(void)
{
    struct timespec timeSpec;
    clock_gettime(CLOCK_MONOTONIC_RAW, &timeSpec);
    return (unsigned int)(timeSpec.tv_sec * MS_PER_SEC + timeSpec.tv_nsec / NS_PER_MS);
}

static void UartLogError(const char *operation)
{
    LOG_ERROR("Uart %" LOG_PUBLIC "s failed, errno=%" LOG_PUBLIC "d, msg=%" LOG_PUBLIC "s",
        operation, errno, strerror(errno));
}

int UartOpen(char *serialName)
{
    int fd;

    //LOG_INFO("UartOpen enter, serialName=%" LOG_PUBLIC "s", serialName == NULL ? "(null)" : serialName);
    if (serialName == NULL) {
        LOG_ERROR("UartOpen serialName is null");
        return -EINVAL;
    }

    do {
        fd = open(serialName, O_RDWR | O_NOCTTY | O_NDELAY | O_CLOEXEC | O_NONBLOCK);
    } while (fd < 0 && errno == EINTR);

    if (fd < 0) {
        UartLogError("open");
        return -errno;
    }

    //LOG_INFO("UartOpen success, serialName=%" LOG_PUBLIC "s, fd=%" LOG_PUBLIC "d", serialName, fd);
    return fd;
}

int UartClose(int fd)
{
    if (close(fd) < 0) {
        UartLogError("close");
        return -errno;
    }

    return 0;
}

static void UartSetDataBits(struct termios *newTermios, int bits)
{
    switch (bits) {
        case UART_DATA_BITS_7:
            newTermios->c_cflag |= CS7;
            break;
        case UART_DATA_BITS_8:
            newTermios->c_cflag |= CS8;
            break;
        default:
            break;
    }
}

static void UartSetParity(struct termios *newTermios, char parity)
{
    switch (parity) {
        case UART_PARITY_ODD:
            newTermios->c_cflag |= PARENB;
            newTermios->c_cflag |= PARODD;
            newTermios->c_iflag |= (INPCK | ISTRIP);
            break;
        case UART_PARITY_EVEN:
            newTermios->c_iflag |= (INPCK | ISTRIP);
            newTermios->c_cflag |= PARENB;
            newTermios->c_cflag &= ~PARODD;
            break;
        case UART_PARITY_NONE:
            newTermios->c_cflag &= ~PARENB;
            break;
        default:
            break;
    }
}

static speed_t UartGetBaudRate(int speed)
{
    switch (speed) {
        case UART_BAUD_921600:
            return B921600;
        case UART_BAUD_1000000:
            return B1000000;
        case UART_BAUD_2000000:
            return B2000000;
        case UART_BAUD_3000000:
            return B3000000;
        case UART_BAUD_115200:
        default:
            return B115200;
    }
}

static void UartSetSpeed(struct termios *newTermios, int speed)
{
    speed_t baud = UartGetBaudRate(speed);
    cfsetispeed(newTermios, baud);
    cfsetospeed(newTermios, baud);
}

static void UartSetStopBits(struct termios *newTermios, int stopBits)
{
    switch (stopBits) {
        case UART_STOP_BITS_1:
            newTermios->c_cflag &= ~CSTOPB;
            break;
        case UART_STOP_BITS_2:
            newTermios->c_cflag |= CSTOPB;
            break;
        default:
            break;
    }
}

int UartSetConfig(int fd, int speed, int bits, char parity, int stopBits)
{
    struct termios newTermios;
    struct termios oldTermios;

    //LOG_INFO("UartSetConfig enter, fd=%" LOG_PUBLIC "d, speed=%" LOG_PUBLIC "d, bits=%" LOG_PUBLIC "d, "
    //    "parity=%" LOG_PUBLIC "c, stopBits=%" LOG_PUBLIC "d", fd, speed, bits, parity, stopBits);

    if (tcgetattr(fd, &oldTermios) != 0) {
        UartLogError("tcgetattr");
        return -errno;
    }

    if (memset_s(&newTermios, sizeof(newTermios), 0, sizeof(newTermios)) != EOK) {
        return -EFAULT;
    }

    newTermios.c_cflag |= CLOCAL | CREAD;
    newTermios.c_cflag &= ~CSIZE;
    UartSetDataBits(&newTermios, bits);
    UartSetParity(&newTermios, parity);
    UartSetSpeed(&newTermios, speed);
    UartSetStopBits(&newTermios, stopBits);
    newTermios.c_cc[VTIME] = UART_CHAR_READ_TIMEOUT_UNIT;
    newTermios.c_cc[VMIN] = UART_MIN_READ_BYTES;

    tcflush(fd, TCIOFLUSH);
    if (tcsetattr(fd, TCSANOW, &newTermios) != 0) {
        UartLogError("tcsetattr");
        return -errno;
    }

    //LOG_INFO("UartSetConfig success, fd=%" LOG_PUBLIC "d", fd);
    return 0;
}

int UartWrite(int fd, uint8_t *buffer, unsigned int length)
{
    ssize_t ret;
    unsigned int written = 0;

    //LOG_INFO("UartWrite enter, fd=%" LOG_PUBLIC "d, length=%" LOG_PUBLIC "u", fd, length);
    if (fd < 0) {
        LOG_ERROR("UartWrite invalid fd=%" LOG_PUBLIC "d", fd);
        return -EINVAL;
    }
    if (buffer == NULL) {
        LOG_ERROR("UartWrite buffer is null");
        return -EINVAL;
    }

    while (written < length) {
        ret = write(fd, buffer + written, length - written);
        if (ret < 0) {
            int err = errno;
            if (err == EINTR || err == EAGAIN) {
                continue;
            }
            UartLogError("write");
            return -err;
        }
        if (ret == 0) {
            UartLogError("write");
            return written > 0 ? (int)written : -EIO;
        }
        written += (unsigned int)ret;
    }

    //LOG_INFO("UartWrite success, fd=%" LOG_PUBLIC "d, written=%" LOG_PUBLIC "u", fd, written);
    return (int)written;
}

/*
 * Returns >0 bytes read, 0 to wait for select, or <0 on fatal error.
 */
static int UartPerformRead(int fd, uint8_t *buffer, unsigned int length, unsigned int bytesRead)
{
    int ret;

    do {
        ret = read(fd, buffer + bytesRead, length - bytesRead);
    } while (ret < 0 && errno == EINTR);

    if (ret < 0 && errno != EAGAIN) {
        UartLogError("read");
        return bytesRead > 0 ? (int)bytesRead : -errno;
    }
    if (ret > 0) {
        return ret;
    }

    return 0;
}

/*
 * Fills select timeout. Returns true when the caller should return bytesRead.
 */
static bool UartPrepareSelectTimeout(struct timeval *timeout, const UartReadContext *ctx)
{
    if (ctx->bytesRead == 0) {
        unsigned int now = UartGetTickCountMs();
        if (now >= ctx->endTimeMs) {
            return true;
        }
        unsigned int remain = ctx->endTimeMs - now;
        timeout->tv_sec = (long)(remain / MS_PER_SEC);
        timeout->tv_usec = (long)((remain % MS_PER_SEC) * US_PER_MS);
        return false;
    }

    if (ctx->msTimeout == 0) {
        return true;
    }

    timeout->tv_sec = (long)(ctx->msIntervalTimeout / MS_PER_SEC);
    timeout->tv_usec = (long)((ctx->msIntervalTimeout % MS_PER_SEC) * US_PER_MS);
    return false;
}

/*
 * Returns 1 if data is available, 0 on timeout, -EINTR to retry, or other negative errno.
 */
static int UartWaitSelect(int fd, struct timeval *timeout)
{
    fd_set readSet;
    int ret;

    FD_ZERO(&readSet);
    FD_SET(fd, &readSet);
    ret = select(fd + 1, &readSet, NULL, NULL, timeout);
    if (ret < 0) {
        int err = errno;
        UartLogError("select");
        if (err == EINTR) {
            return -EINTR;
        }
        return -err;
    }
    if (!FD_ISSET(fd, &readSet)) {
        return 0;
    }

    return 1;
}

/*
 * UartRead timeout behavior:
 * - Uses msTimeout when no data has been received yet.
 * - Uses msIntervalTimeout after the first byte is received.
 * Returns <0 on error, otherwise the number of bytes read.
 */
int UartRead(int fd, uint8_t *buffer, unsigned int length,
    unsigned int msTimeout, unsigned int msIntervalTimeout)
{
    //LOG_INFO("UartRead enter, fd=%" LOG_PUBLIC "d, length=%" LOG_PUBLIC "u, "
    //   "msTimeout=%" LOG_PUBLIC "u, msIntervalTimeout=%" LOG_PUBLIC "u",
    //    fd, length, msTimeout, msIntervalTimeout);

    unsigned int bytesRead = 0;
    UartReadContext ctx = {
        .bytesRead = 0,
        .endTimeMs = UartGetTickCountMs() + msTimeout,
        .msTimeout = msTimeout,
        .msIntervalTimeout = msIntervalTimeout,
    };

    unsigned int iteration = 0;
    while (bytesRead < length && iteration < MAX_UART_READ_ITERATIONS) {
        ++iteration;

        int ret = UartPerformRead(fd, buffer, length, bytesRead);
        if (ret < 0) {
            LOG_ERROR("UartRead UartPerformRead failed, ret=%" LOG_PUBLIC "d, bytesRead=%" LOG_PUBLIC "u",
                ret, bytesRead);
            return ret;
        }
        if (ret > 0) {
            bytesRead += (unsigned int)ret;
            continue;
        }

        struct timeval timeout;
        ctx.bytesRead = bytesRead;
        if (UartPrepareSelectTimeout(&timeout, &ctx)) {
            LOG_WARN("UartRead timeout, fd=%" LOG_PUBLIC "d, bytesRead=%" LOG_PUBLIC "u, length=%" LOG_PUBLIC "u",
                fd, bytesRead, length);
            return (int)bytesRead;
        }

        ret = UartWaitSelect(fd, &timeout);
        if (ret < 0) {
            if (ret == -EINTR) {
                continue;
            }
            LOG_ERROR("UartRead UartWaitSelect failed, ret=%" LOG_PUBLIC "d", ret);
            return ret;
        }
        if (ret == 0 && bytesRead > 0) {
            LOG_WARN("UartRead interval timeout, fd=%" LOG_PUBLIC "d, bytesRead=%" LOG_PUBLIC "u",
                fd, bytesRead);
            return (int)bytesRead;
        }
    }

    if (bytesRead < length && iteration >= MAX_UART_READ_ITERATIONS) {
        LOG_ERROR("Uart read exceeded max iterations %" LOG_PUBLIC "u", MAX_UART_READ_ITERATIONS);
    }

    //LOG_INFO("UartRead done, fd=%" LOG_PUBLIC "d, bytesRead=%" LOG_PUBLIC "u, length=%" LOG_PUBLIC "u", fd, bytesRead, length);
    return (int)bytesRead;
}

int UartFlush(int fd)
{
    int ret;

    if (fd < 0) {
        return -EINVAL;
    }

    ret = tcflush(fd, TCIOFLUSH);
    if (ret < 0) {
        return -errno;
    }

    return 0;
}

int UartStatus(int fd, unsigned int *status, unsigned int msTimeout)
{
    int ret;
    int txQueueLen = 0;
    unsigned int statusFlags = 0;
    struct timeval timeout;
    fd_set readSet;

    ret = ioctl(fd, TIOCOUTQ, &txQueueLen);
    if (ret < 0) {
        UartLogError("ioctl");
        return -errno;
    }

    statusFlags = UART_STATUS_PRESENT_FLAG;
    if (txQueueLen) {
        statusFlags |= UART_STATUS_TX_QUEUE_FLAG;
    }

    if (msTimeout == 0) {
        int rxReadableLen = 0;
        ret = ioctl(fd, FIONREAD, &rxReadableLen);
        if (ret < 0) {
            UartLogError("ioctl");
            return -errno;
        }
        if (rxReadableLen) {
            statusFlags |= UART_STATUS_RX_DATA_FLAG;
        }
        *status = statusFlags;
        return 0;
    }

    timeout.tv_sec = (long)(msTimeout / MS_PER_SEC);
    timeout.tv_usec = (long)((msTimeout % MS_PER_SEC) * US_PER_MS);

    FD_ZERO(&readSet);
    FD_SET(fd, &readSet);

    do {
        ret = select(fd + 1, &readSet, NULL, NULL, &timeout);
    } while (ret < 0 && errno == EINTR);

    if (ret < 0) {
        return -errno;
    }

    if (FD_ISSET(fd, &readSet)) {
        statusFlags |= UART_STATUS_RX_DATA_FLAG;
    }

    *status = statusFlags;
    return 0;
}
