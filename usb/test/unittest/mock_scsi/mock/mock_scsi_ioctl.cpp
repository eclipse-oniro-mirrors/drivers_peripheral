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
 * Fake SG_IO device.
 *
 * The SCSI DDK service is compiled from source into the test executable, so the
 * open()/ioctl()/mmap()/close()/fdsan_close_with_tag() definitions below take
 * precedence over libc for the production objects. Everything that does not
 * target the fake device is forwarded to the kernel through raw syscalls, so
 * the rest of the test process (gtest, stdio, ...) keeps its normal behaviour.
 *
 * No /sys, /data or /dev/sg access is required: the fake device node is an
 * in-memory descriptor and the mmap window is anonymous memory. The same code
 * therefore runs on a PC and on RK3568/RK7885.
 */

#include "mock_scsi_control.h"

#include <algorithm>
#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <mutex>
#include <scsi/sg.h>
#include <set>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

constexpr uint8_t SCSI_OP_TEST_UNIT_READY = 0x00;
constexpr uint8_t SCSI_OP_REQUEST_SENSE = 0x03;
constexpr uint8_t SCSI_OP_INQUIRY = 0x12;
constexpr uint8_t SCSI_OP_READ_CAPACITY_10 = 0x25;
constexpr uint8_t SCSI_OP_READ_10 = 0x28;
constexpr uint8_t SCSI_OP_WRITE_10 = 0x2A;
constexpr uint8_t SCSI_OP_VERIFY_10 = 0x2F;
constexpr unsigned char SCSI_INTERFACE_ID = 'S';
constexpr uint8_t SCSI_DEFAULT_SENSE_RESPONSE_CODE = 0x70;
constexpr size_t SCSI_SENSE_DATA_LEN = 18;
constexpr size_t SCSI_SENSE_KEY_OFFSET = 2;
constexpr uint8_t SCSI_SENSE_KEY_MASK = 0x0F;
constexpr size_t SCSI_SENSE_ASC_OFFSET = 12;
constexpr size_t SCSI_SENSE_ASCQ_OFFSET = 13;
constexpr size_t SCSI_CAPACITY_DATA_LEN = 8;
constexpr size_t SCSI_CAPACITY_BLOCK_SIZE_OFFSET = 4;
constexpr size_t SCSI_INQUIRY_VENDOR_OFFSET = 8;
constexpr size_t SCSI_INQUIRY_VENDOR_LEN = 8;
constexpr size_t SCSI_INQUIRY_PRODUCT_OFFSET = 16;
constexpr size_t SCSI_INQUIRY_PRODUCT_LEN = 16;
constexpr size_t SCSI_INQUIRY_REVISION_OFFSET = 32;
constexpr size_t SCSI_INQUIRY_REVISION_LEN = 4;
constexpr uint8_t SCSI_DEVICE_TYPE_MASK = 0x1F;
constexpr char SCSI_PAD_CHAR = ' ';
constexpr uint32_t SCSI_PATTERN_MODULUS = 512;
constexpr uint32_t SCSI_PATTERN_MAX = 63;
constexpr uint8_t SCSI_CDB_READ_WRITE_LEN = 10;
constexpr int SCSI_CDB_LBA_OFFSET = 2;
constexpr int SCSI_CDB_TRANSFER_LENGTH_OFFSET = 7;
constexpr int SCSI_CDB_INQUIRY_ALLOCATION_OFFSET = 3;
constexpr uint32_t SCSI_BYTE_MASK = 0xFF;
constexpr uint32_t SCSI_SHIFT_24_BITS = 24;
constexpr uint32_t SCSI_SHIFT_16_BITS = 16;
constexpr uint32_t SCSI_SHIFT_8_BITS = 8;
/* Big-endian byte order: most significant byte first, least significant last. */
constexpr uint32_t SCSI_BYTE_SHIFTS[] = {SCSI_SHIFT_24_BITS, SCSI_SHIFT_16_BITS, SCSI_SHIFT_8_BITS, 0};
constexpr size_t SCSI_BYTE_COUNT = sizeof(SCSI_BYTE_SHIFTS) / sizeof(SCSI_BYTE_SHIFTS[0]);

struct State {
    uint32_t lastLba = mock_scsi::MOCK_SCSI_DEFAULT_LAST_LBA;
    uint32_t blockSize = mock_scsi::MOCK_SCSI_DEFAULT_BLOCK_SIZE;
    uint8_t deviceType = mock_scsi::MOCK_SCSI_DEFAULT_DEVICE_TYPE;
    std::string vendor = mock_scsi::MOCK_SCSI_DEFAULT_VENDOR;
    std::string product = mock_scsi::MOCK_SCSI_DEFAULT_PRODUCT;
    std::string revision = mock_scsi::MOCK_SCSI_DEFAULT_REVISION;
    mock_scsi::DataMode mode = mock_scsi::DataMode::PATTERN;
    std::vector<uint8_t> fixedPayload;
    uint8_t status = 0;
    uint8_t maskedStatus = 0;
    uint16_t hostStatus = 0;
    uint16_t driverStatus = 0;
    uint8_t senseResponseCode = SCSI_DEFAULT_SENSE_RESPONSE_CODE;
    uint8_t senseKey = 0;
    uint8_t senseAsc = 0;
    uint8_t senseAscq = 0;
    int32_t resid = mock_scsi::MOCK_SCSI_AUTO_RESID;
    uint32_t duration = mock_scsi::MOCK_SCSI_DEFAULT_DURATION_MS;
    int32_t ioctlError = 0;
    int ioctlFailTimes = 0;
    int32_t sgOpenError = 0;
    int sgOpenFailTimes = 0;
    int32_t memMapOpenError = 0;
    int memMapOpenFailTimes = 0;
    bool sysfsFound = true;
    std::string sysfsPath = mock_scsi::MOCK_SCSI_DEFAULT_SG_PATH;
    bool permissionGranted = true;
    std::vector<mock_scsi::RecordedRequest> requests;
    std::set<int> sgFds;
    std::set<int> memMapFds;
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

bool StartsWith(const char *text, const char *prefix)
{
    if (text == nullptr || prefix == nullptr) {
        return false;
    }
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

bool IsSgPathLocked(const State &state, const char *path)
{
    return path != nullptr && (strcmp(path, state.sysfsPath.c_str()) == 0 || StartsWith(path, "/dev/sg"));
}

bool IsMemMapPath(const char *path)
{
    return StartsWith(path, mock_scsi::MOCK_SCSI_MEMMAP_PATH_PREFIX);
}

int RealOpen(const char *path, int flags, mode_t mode, bool hasMode)
{
    long result =
        hasMode ? syscall(SYS_openat, AT_FDCWD, path, flags, mode) : syscall(SYS_openat, AT_FDCWD, path, flags);
    return static_cast<int>(result);
}

void WriteBe32(uint8_t *buffer, uint32_t value)
{
    for (size_t i = 0; i < SCSI_BYTE_COUNT; ++i) {
        buffer[i] = static_cast<uint8_t>((value >> SCSI_BYTE_SHIFTS[i]) & SCSI_BYTE_MASK);
    }
}

uint32_t ReadBe32(const uint8_t *buffer)
{
    uint32_t value = 0;
    for (size_t i = 0; i < SCSI_BYTE_COUNT; ++i) {
        value |= static_cast<uint32_t>(buffer[i]) << SCSI_BYTE_SHIFTS[i];
    }
    return value;
}

uint16_t ReadBe16(const uint8_t *buffer)
{
    return static_cast<uint16_t>((static_cast<uint16_t>(buffer[0]) << SCSI_SHIFT_8_BITS) | buffer[1]);
}

void CopyPadded(std::vector<uint8_t> &data, size_t offset, size_t length, const std::string &value)
{
    for (size_t i = 0; i < length; ++i) {
        data[offset + i] = i < value.size() ? static_cast<uint8_t>(value[i]) : static_cast<uint8_t>(SCSI_PAD_CHAR);
    }
}

void FillSenseBytes(uint8_t *sense, const State &state)
{
    std::fill(sense, sense + SCSI_SENSE_DATA_LEN, 0);
    sense[0] = state.senseResponseCode;
    sense[SCSI_SENSE_KEY_OFFSET] = static_cast<uint8_t>(state.senseKey & SCSI_SENSE_KEY_MASK);
    sense[SCSI_SENSE_ASC_OFFSET] = state.senseAsc;
    sense[SCSI_SENSE_ASCQ_OFFSET] = state.senseAscq;
}

void FillSenseBuffer(struct sg_io_hdr *hdr, const State &state)
{
    if (hdr->sbp == nullptr || hdr->mx_sb_len == 0) {
        return;
    }
    uint8_t sense[SCSI_SENSE_DATA_LEN];
    FillSenseBytes(sense, state);
    size_t length = hdr->mx_sb_len < sizeof(sense) ? hdr->mx_sb_len : sizeof(sense);
    std::copy(sense, sense + length, static_cast<uint8_t *>(hdr->sbp));
    hdr->sb_len_wr = static_cast<unsigned char>(length);
}

uint32_t FillInquiry(struct sg_io_hdr *hdr, const State &state, const std::vector<uint8_t> &cdb, uint32_t length)
{
    if (hdr->dxferp == nullptr || length == 0) {
        return 0;
    }
    uint32_t allocation = length;
    if (cdb.size() > static_cast<size_t>(SCSI_CDB_INQUIRY_ALLOCATION_OFFSET + 1)) {
        uint32_t cdbAllocation = ReadBe16(&cdb[SCSI_CDB_INQUIRY_ALLOCATION_OFFSET]);
        if (cdbAllocation < allocation) {
            allocation = cdbAllocation;
        }
    }
    std::vector<uint8_t> data(allocation, 0);
    if (allocation > 0) {
        data[0] = static_cast<uint8_t>(state.deviceType & SCSI_DEVICE_TYPE_MASK);
    }
    if (allocation >= SCSI_INQUIRY_VENDOR_OFFSET + SCSI_INQUIRY_VENDOR_LEN) {
        CopyPadded(data, SCSI_INQUIRY_VENDOR_OFFSET, SCSI_INQUIRY_VENDOR_LEN, state.vendor);
    }
    if (allocation >= SCSI_INQUIRY_PRODUCT_OFFSET + SCSI_INQUIRY_PRODUCT_LEN) {
        CopyPadded(data, SCSI_INQUIRY_PRODUCT_OFFSET, SCSI_INQUIRY_PRODUCT_LEN, state.product);
    }
    if (allocation >= SCSI_INQUIRY_REVISION_OFFSET + SCSI_INQUIRY_REVISION_LEN) {
        CopyPadded(data, SCSI_INQUIRY_REVISION_OFFSET, SCSI_INQUIRY_REVISION_LEN, state.revision);
    }
    std::copy(data.begin(), data.end(), static_cast<uint8_t *>(hdr->dxferp));
    return allocation;
}

uint32_t FillCapacity(struct sg_io_hdr *hdr, const State &state, uint32_t length)
{
    if (hdr->dxferp == nullptr || length < SCSI_CAPACITY_DATA_LEN) {
        return 0;
    }
    uint8_t *buffer = static_cast<uint8_t *>(hdr->dxferp);
    WriteBe32(buffer, state.lastLba);
    WriteBe32(buffer + SCSI_CAPACITY_BLOCK_SIZE_OFFSET, state.blockSize);
    return SCSI_CAPACITY_DATA_LEN;
}

uint32_t FillReadData(struct sg_io_hdr *hdr, const State &state, uint32_t length)
{
    if (hdr->dxferp == nullptr || length == 0) {
        return 0;
    }
    uint8_t *buffer = static_cast<uint8_t *>(hdr->dxferp);
    switch (state.mode) {
        case mock_scsi::DataMode::ZERO:
            std::fill(buffer, buffer + length, 0);
            break;
        case mock_scsi::DataMode::FIXED:
            for (uint32_t i = 0; i < length; ++i) {
                buffer[i] = state.fixedPayload.empty() ? 0 : state.fixedPayload[i % state.fixedPayload.size()];
            }
            break;
        case mock_scsi::DataMode::PATTERN:
        default:
            for (uint32_t i = 0; i < length; ++i) {
                buffer[i] = static_cast<uint8_t>((i % SCSI_PATTERN_MODULUS) % SCSI_PATTERN_MAX);
            }
            break;
    }
    return length;
}

uint32_t FillRequestSense(struct sg_io_hdr *hdr, const State &state, uint32_t length)
{
    if (hdr->dxferp == nullptr || length == 0) {
        return 0;
    }
    uint8_t sense[SCSI_SENSE_DATA_LEN];
    FillSenseBytes(sense, state);
    uint32_t copyLength = length < sizeof(sense) ? length : static_cast<uint32_t>(sizeof(sense));
    std::copy(sense, sense + copyLength, static_cast<uint8_t *>(hdr->dxferp));
    return copyLength;
}

void ParseReadWriteCdb(const std::vector<uint8_t> &cdb, mock_scsi::RecordedRequest &request)
{
    if (cdb.size() < SCSI_CDB_READ_WRITE_LEN) {
        return;
    }
    request.lba = ReadBe32(&cdb[SCSI_CDB_LBA_OFFSET]);
    request.transferLength = ReadBe16(&cdb[SCSI_CDB_TRANSFER_LENGTH_OFFSET]);
}

void RecordRequest(const struct sg_io_hdr *hdr, mock_scsi::RecordedRequest &request)
{
    request.direction = hdr->dxfer_direction;
    request.dxferLen = hdr->dxfer_len;
    request.timeout = hdr->timeout;
    if (hdr->cmdp != nullptr && hdr->cmd_len > 0) {
        request.cdb.assign(hdr->cmdp, hdr->cmdp + hdr->cmd_len);
        request.opcode = hdr->cmdp[0];
    }
    if (hdr->dxferp != nullptr && hdr->dxfer_len > 0 && hdr->dxfer_direction == SG_DXFER_TO_DEV) {
        const uint8_t *payload = static_cast<const uint8_t *>(hdr->dxferp);
        request.outData.assign(payload, payload + hdr->dxfer_len);
        request.hasBuffer = true;
    }
    if (request.opcode == SCSI_OP_READ_10 || request.opcode == SCSI_OP_WRITE_10 ||
        request.opcode == SCSI_OP_VERIFY_10) {
        ParseReadWriteCdb(request.cdb, request);
    }
}

uint32_t DispatchTransfer(State &state, struct sg_io_hdr *hdr, const mock_scsi::RecordedRequest &request,
    uint32_t effectiveLength)
{
    switch (request.opcode) {
        case SCSI_OP_TEST_UNIT_READY:
        case SCSI_OP_VERIFY_10:
            return 0;
        case SCSI_OP_REQUEST_SENSE:
            return FillRequestSense(hdr, state, effectiveLength);
        case SCSI_OP_INQUIRY:
            return FillInquiry(hdr, state, request.cdb, effectiveLength);
        case SCSI_OP_READ_CAPACITY_10:
            return FillCapacity(hdr, state, effectiveLength);
        case SCSI_OP_READ_10:
            return FillReadData(hdr, state, effectiveLength);
        case SCSI_OP_WRITE_10:
        default:
            return effectiveLength;
    }
}

void ApplyResponseHeader(State &state, struct sg_io_hdr *hdr)
{
    hdr->status = state.status;
    hdr->masked_status = state.maskedStatus;
    hdr->msg_status = 0;
    hdr->host_status = state.hostStatus;
    hdr->driver_status = state.driverStatus;
    hdr->duration = state.duration;
    hdr->sb_len_wr = 0;
}

void ApplyResponse(State &state, struct sg_io_hdr *hdr, const mock_scsi::RecordedRequest &request,
    uint32_t effectiveLength)
{
    ApplyResponseHeader(state, hdr);
    uint32_t transferred = DispatchTransfer(state, hdr, request, effectiveLength);
    if (state.status != 0) {
        FillSenseBuffer(hdr, state);
    }
    if (transferred > hdr->dxfer_len) {
        transferred = hdr->dxfer_len;
    }
    hdr->resid = static_cast<int>(hdr->dxfer_len - transferred);
}

int HandleSgIoLocked(State &state, struct sg_io_hdr *hdr)
{
    if (hdr == nullptr || hdr->interface_id != SCSI_INTERFACE_ID) {
        errno = EINVAL;
        return -1;
    }

    mock_scsi::RecordedRequest request;
    RecordRequest(hdr, request);
    state.requests.push_back(request);

    if (state.ioctlFailTimes > 0) {
        --state.ioctlFailTimes;
        errno = state.ioctlError;
        return -1;
    }

    uint32_t resid = state.resid >= 0 ? static_cast<uint32_t>(state.resid) : 0;
    if (resid > hdr->dxfer_len) {
        resid = hdr->dxfer_len;
    }
    ApplyResponse(state, hdr, request, hdr->dxfer_len - resid);
    return 0;
}

int MockOpen(const char *path, int flags, mode_t mode, bool hasMode)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    State &state = GetState();

    if (IsSgPathLocked(state, path)) {
        if (state.sgOpenFailTimes > 0) {
            --state.sgOpenFailTimes;
            errno = state.sgOpenError;
            return -1;
        }
        int fd = RealOpen("/dev/null", O_RDWR, 0, false);
        if (fd >= 0) {
            state.sgFds.insert(fd);
        }
        return fd;
    }

    if (IsMemMapPath(path)) {
        if (state.memMapOpenFailTimes > 0) {
            --state.memMapOpenFailTimes;
            errno = state.memMapOpenError;
            return -1;
        }
        int fd = RealOpen("/dev/null", O_RDWR, 0, false);
        if (fd >= 0) {
            state.memMapFds.insert(fd);
        }
        return fd;
    }

    return RealOpen(path, flags, mode, hasMode);
}

void UnregisterFdLocked(State &state, int fd)
{
    state.sgFds.erase(fd);
    state.memMapFds.erase(fd);
}

using FdsanCloseFn = int (*)(int, uint64_t);
using FdsanGetTagFn = uint64_t (*)(int);

/*
 * The production code tags every device fd with fdsan. Overriding
 * fdsan_close_with_tag() must therefore still reach the libc implementation
 * so the fdsan table entry is cleared; otherwise a later test that reuses the
 * same fd number would trip an owner-tag mismatch (fatal when the system sets
 * musl.debug.fdsan=fatal). On hosts without fdsan the symbol is absent and a
 * plain close is the correct fallback.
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

#if defined(__GLIBC__)
using MockIoctlRequest = unsigned long;
#else
using MockIoctlRequest = int;
#endif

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

extern "C" int MockIoctlEntry(int fd, MockIoctlRequest request, ...) __asm__("ioctl");

extern "C" int MockIoctlEntry(int fd, MockIoctlRequest request, ...)
{
    /*
     * Read the optional third argument unconditionally so the non-SG_IO
     * forwarding path keeps pointer arguments intact. Integer-argument
     * commands only consume the low bits of the register, so passing the
     * value as a pointer-sized word is harmless for them.
     */
    void *arg = nullptr;
    va_list args;
    va_start(args, request);
    arg = va_arg(args, void *);
    va_end(args);

    if (static_cast<long>(request) == static_cast<long>(SG_IO)) {
        std::lock_guard<std::mutex> lock(GetMutex());
        State &state = GetState();
        if (state.sgFds.count(fd) != 0) {
            return HandleSgIoLocked(state, static_cast<struct sg_io_hdr *>(arg));
        }
    }
    return static_cast<int>(syscall(SYS_ioctl, fd, request, arg));
}

extern "C" void *MockMmapEntry(void *addr, size_t length, int prot, int flags, int fd, off_t offset)
    __asm__("mmap");

namespace {
/*
 * 32-bit ARM (armv7 EABI) has no plain mmap syscall, only mmap2 whose offset
 * is expressed in 4096-byte pages. x86_64 and aarch64 provide SYS_mmap.
 */
long RawMmapSyscall(void *addr, size_t length, int prot, int flags, int fd, off_t offset)
{
#if defined(SYS_mmap)
    return syscall(SYS_mmap, addr, length, prot, flags, fd, offset);
#elif defined(SYS_mmap2)
    constexpr int mmap2Shift = 12;
    return syscall(SYS_mmap2, addr, length, prot, flags, fd, static_cast<long>(offset) >> mmap2Shift);
#else
#error "no raw mmap syscall available for this target"
#endif
}
} // namespace

extern "C" void *MockMmapEntry(void *addr, size_t length, int prot, int flags, int fd, off_t offset)
{
    {
        std::lock_guard<std::mutex> lock(GetMutex());
        if (GetState().memMapFds.count(fd) != 0) {
            long result = RawMmapSyscall(addr, length, prot, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            return reinterpret_cast<void *>(result);
        }
    }
    long result = RawMmapSyscall(addr, length, prot, flags, fd, offset);
    return reinterpret_cast<void *>(result);
}

extern "C" int MockCloseEntry(int fd) __asm__("close");

extern "C" int MockCloseEntry(int fd)
{
    {
        std::lock_guard<std::mutex> lock(GetMutex());
        UnregisterFdLocked(GetState(), fd);
    }
    return static_cast<int>(syscall(SYS_close, fd));
}

extern "C" int MockFdsanCloseEntry(int fd, uint64_t tag) __asm__("fdsan_close_with_tag");

extern "C" int MockFdsanCloseEntry(int fd, uint64_t tag)
{
    (void)tag;
    {
        std::lock_guard<std::mutex> lock(GetMutex());
        UnregisterFdLocked(GetState(), fd);
    }
    return CloseFdWithFdsan(fd);
}

namespace mock_scsi {

void Reset()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    State &state = GetState();
    /*
     * A failed Open() may leave the fake /dev/sg or memmap fd registered
     * without the service ever closing it. Release them here so repeated
     * test cases cannot accumulate descriptors.
     */
    for (int fd : state.sgFds) {
        (void)CloseFdWithFdsan(fd);
    }
    for (int fd : state.memMapFds) {
        (void)CloseFdWithFdsan(fd);
    }
    state = State();
}

void SetCapacity(uint32_t lastLba, uint32_t blockSize)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().lastLba = lastLba;
    GetState().blockSize = blockSize;
}

void SetInquiry(uint8_t deviceType, const std::string &vendor, const std::string &product, const std::string &revision)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    State &state = GetState();
    state.deviceType = deviceType;
    state.vendor = vendor;
    state.product = product;
    state.revision = revision;
}

void SetReadDataMode(DataMode mode)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().mode = mode;
}

void SetReadFixedPayload(const std::vector<uint8_t> &payload)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().fixedPayload = payload;
}

void SetStatus(uint8_t status, uint8_t maskedStatus)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().status = status;
    GetState().maskedStatus = maskedStatus;
}

void SetHostStatus(uint16_t hostStatus)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().hostStatus = hostStatus;
}

void SetDriverStatus(uint16_t driverStatus)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().driverStatus = driverStatus;
}

void SetSense(uint8_t responseCode, uint8_t senseKey, uint8_t asc, uint8_t ascq)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    State &state = GetState();
    state.senseResponseCode = responseCode;
    state.senseKey = senseKey;
    state.senseAsc = asc;
    state.senseAscq = ascq;
}

void SetResid(int32_t resid)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().resid = resid;
}

void SetDuration(uint32_t duration)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().duration = duration;
}

void FailNextIoctl(int32_t errorCode, int times)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().ioctlError = errorCode;
    GetState().ioctlFailTimes = times;
}

void FailNextSgOpen(int32_t errorCode, int times)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().sgOpenError = errorCode;
    GetState().sgOpenFailTimes = times;
}

void FailNextMemMapOpen(int32_t errorCode, int times)
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().memMapOpenError = errorCode;
    GetState().memMapOpenFailTimes = times;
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

void ClearRequests()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    GetState().requests.clear();
}

size_t GetRequestCount()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    return GetState().requests.size();
}

RecordedRequest GetLastRequest()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    const auto &requests = GetState().requests;
    return requests.empty() ? RecordedRequest() : requests.back();
}

std::vector<RecordedRequest> GetRequests()
{
    std::lock_guard<std::mutex> lock(GetMutex());
    return GetState().requests;
}

} // namespace mock_scsi
