/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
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

/*
 * Fake USB serial device backed by a pseudo terminal pair.
 *
 * Only open() needs to be intercepted: the pty slave returned for the fake
 * device node supports the termios and data path used by
 * UsbSerialDdkService/LinuxUsbSerialOsAdapter natively, so no ioctl/read/write
 * interposition is required. Everything else is forwarded to the kernel through
 * raw syscalls.
 */

#include "mock_serial_control.h"

#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <pty.h>
#include <mutex>
#include <poll.h>
#include <sys/syscall.h>
#include <termios.h>
#include <unistd.h>

namespace {

constexpr int MOCK_SERIAL_POLL_TIMEOUT_MS = 0;
constexpr nfds_t MOCK_SERIAL_POLL_FD_COUNT = 1;
constexpr size_t MOCK_SERIAL_DRAIN_BUFFER_SIZE = 64;
constexpr char MOCK_SERIAL_TTY_PREFIX[] = "/dev/ttyUSB";

struct State {
    bool sysfsFound = true;
    std::string sysfsPath = mock_serial::MOCK_SERIAL_DEFAULT_TTY_PATH;
    bool permissionGranted = true;
    int32_t openError = 0;
    int openFailTimes = 0;
    int masterFd = -1;
    int slaveFd = -1;
};

State &GetState()
{
    static State state;
    return state;
}

std::mutex &GetMutex()
{
    static std::mutex mutex;
    return mutex;
}

int RealOpen(const char *path, int flags, mode_t mode, bool hasMode)
{
    long result =
        hasMode ? syscall(SYS_openat, AT_FDCWD, path, flags, mode) : syscall(SYS_openat, AT_FDCWD, path, flags);
    return static_cast<int>(result);
}

bool IsTtyPathLocked(const State &state, const char *path)
{
    return path != nullptr && (strcmp(path, state.sysfsPath.c_str()) == 0 ||
        strncmp(path, MOCK_SERIAL_TTY_PREFIX, sizeof(MOCK_SERIAL_TTY_PREFIX) - 1) == 0);
}

using FdsanCloseFn = int (*)(int, uint64_t);
using FdsanGetTagFn = uint64_t (*)(int);

/*
 * The service tags the tty fd with fdsan, so closing it must go through the
 * libc implementation to clear the fdsan table entry. A raw close would leave
 * a stale owner tag behind and the next test reusing that fd number would hit
 * an owner-tag mismatch (fatal when musl.debug.fdsan=fatal). Hosts without
 * fdsan fall back to a plain close.
 */
FdsanCloseFn GetRealFdsanClose()
{
    static FdsanCloseFn fn = reinterpret_cast<FdsanCloseFn>(dlsym(RTLD_NEXT, "fdsan_close_with_tag"));
    return fn;
}

FdsanGetTagFn GetRealFdsanGetTag()
{
    static FdsanGetTagFn fn = reinterpret_cast<FdsanGetTagFn>(dlsym(RTLD_NEXT, "fdsan_get_owner_tag"));
    return fn;
}

int CloseFdWithFdsan(int fd)
{
    FdsanCloseFn closeFn = GetRealFdsanClose();
    FdsanGetTagFn getTagFn = GetRealFdsanGetTag();
    if (closeFn != nullptr && getTagFn != nullptr) {
        return closeFn(fd, getTagFn(fd));
    }
    return static_cast<int>(syscall(SYS_close, fd));
}

void CloseFd(int &fd)
{
    if (fd >= 0) {
        (void)CloseFdWithFdsan(fd);
        fd = -1;
    }
}

void ConfigureRawSlave(int slaveFd)
{
    struct termios tty;
    if (tcgetattr(slaveFd, &tty) != 0) {
        return;
    }
    cfmakeraw(&tty);
    /* Non-blocking reads by default so a test can never hang the runner. */
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 0;
    (void)tcsetattr(slaveFd, TCSANOW, &tty);
}

/*
 * The skeleton emulates a single USB serial device: every open() of a fake
 * /dev/ttyUSB* node replaces the current pty pair. Tests must therefore keep
 * at most one device open at a time; a second concurrent Open() would close
 * the pty still referenced by the first handle.
 */
int CreatePtyLocked(State &state)
{
    CloseFd(state.masterFd);
    CloseFd(state.slaveFd);

    int master = -1;
    int slave = -1;
    if (openpty(&master, &slave, nullptr, nullptr, nullptr) != 0) {
        return -1;
    }
    /* The test side polls or drains the master, so it must never block. */
    int masterFlags = fcntl(master, F_GETFL);
    if (masterFlags >= 0) {
        (void)fcntl(master, F_SETFL, masterFlags | O_NONBLOCK);
    }
    ConfigureRawSlave(slave);
    state.masterFd = master;
    state.slaveFd = slave;
    return slave;
}

/*
 * openpty() may call open() internally. If that internal call is interposed on
 * some libc implementations it would re-enter MockOpen() while the state mutex
 * is held, so re-entrant calls are forwarded to the kernel.
 */
thread_local bool g_inMockOpen = false;

struct MockOpenGuard {
    MockOpenGuard()
    {
        g_inMockOpen = true;
    }
    ~MockOpenGuard()
    {
        g_inMockOpen = false;
    }
};

int MockOpen(const char *path, int flags, mode_t mode, bool hasMode)
{
    if (g_inMockOpen) {
        return RealOpen(path, flags, mode, hasMode);
    }
    std::lock_guard<std::mutex> lock(GetMutex());
    MockOpenGuard guard;
    State &state = GetState();

    if (IsTtyPathLocked(state, path)) {
        if (state.openFailTimes > 0) {
            --state.openFailTimes;
            errno = state.openError;
            return -1;
        }
        return CreatePtyLocked(state);
    }

    return RealOpen(path, flags, mode, hasMode);
}

} // namespace

/*
 * The C++ identifiers below are CamelCase to satisfy the naming rule, while the
 * assembler labels keep the exact libc symbol names that production code
 * resolves at link time.
 */
extern "C" int MockOpenEntry(const char *path, int flags, ...) __asm__("open");

extern "C" int MockOpenEntry(const char *path, int flags, ...)
{
    mode_t mode = 0;
    bool hasMode = (flags & O_CREAT) != 0;
    if (hasMode) {
        va_list args;
        va_start(args, flags);
        mode = static_cast<mode_t>(va_arg(args, int));
        va_end(args);
    }
    return MockOpen(path, flags, mode, hasMode);
}

extern "C" int MockCloseEntry(int fd) __asm__("close");

extern "C" int MockCloseEntry(int fd)
{
    {
        std::lock_guard<std::mutex> lock(GetMutex());
        State &state = GetState();
        if (state.slaveFd == fd) {
            state.slaveFd = -1;
        }
        if (state.masterFd == fd) {
            state.masterFd = -1;
        }
    }
    return static_cast<int>(syscall(SYS_close, fd));
}

extern "C" int MockFdsanCloseEntry(int fd, uint64_t tag) __asm__("fdsan_close_with_tag");

extern "C" int MockFdsanCloseEntry(int fd, uint64_t tag)
{
    (void)tag;
    {
        std::lock_guard<std::mutex> lock(GetMutex());
        State &state = GetState();
        if (state.slaveFd == fd) {
            state.slaveFd = -1;
        }
        if (state.masterFd == fd) {
            state.masterFd = -1;
        }
    }
    return CloseFdWithFdsan(fd);
}

namespace mock_serial {

void Reset()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    State &state = GetState();
    CloseFd(state.masterFd);
    CloseFd(state.slaveFd);
    state = State();
}

void SetSysfsFound(bool found)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().sysfsFound = found;
}

void SetSysfsPath(const std::string &path)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().sysfsPath = path;
}

bool IsSysfsFound()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    return GetState().sysfsFound;
}

std::string GetSysfsPath()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    return GetState().sysfsPath;
}

void SetPermissionGranted(bool granted)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().permissionGranted = granted;
}

bool IsPermissionGranted()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    return GetState().permissionGranted;
}

void FailNextOpen(int32_t errorCode, int times)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().openError = errorCode;
    GetState().openFailTimes = times;
}

bool IsDeviceOpen()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    return GetState().masterFd >= 0 && GetState().slaveFd >= 0;
}

int32_t WriteToDevice(const std::vector<uint8_t> &data)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    State &state = GetState();
    if (state.masterFd < 0 || data.empty()) {
        return 0;
    }
    ssize_t written = write(state.masterFd, data.data(), data.size());
    if (written < 0) {
        return -errno;
    }
    return static_cast<int32_t>(written);
}

std::vector<uint8_t> ReadFromDevice(size_t maxSize)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    State &state = GetState();
    std::vector<uint8_t> result;
    if (state.masterFd < 0 || maxSize == 0) {
        return result;
    }
    struct pollfd pfd = {state.masterFd, POLLIN, 0};
    if (poll(&pfd, MOCK_SERIAL_POLL_FD_COUNT, MOCK_SERIAL_POLL_TIMEOUT_MS) <= 0 || (pfd.revents & POLLIN) == 0) {
        return result;
    }
    result.resize(maxSize);
    ssize_t bytesRead = read(state.masterFd, result.data(), maxSize);
    if (bytesRead <= 0) {
        result.clear();
        return result;
    }
    result.resize(static_cast<size_t>(bytesRead));
    return result;
}

void DisconnectDevice()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    CloseFd(GetState().masterFd);
}

void ClearDeviceBuffers()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    State &state = GetState();
    if (state.masterFd < 0) {
        return;
    }
    uint8_t buffer[MOCK_SERIAL_DRAIN_BUFFER_SIZE];
    ssize_t bytesRead = read(state.masterFd, buffer, sizeof(buffer));
    while (bytesRead > 0) {
        bytesRead = read(state.masterFd, buffer, sizeof(buffer));
    }
}

} // namespace mock_serial
