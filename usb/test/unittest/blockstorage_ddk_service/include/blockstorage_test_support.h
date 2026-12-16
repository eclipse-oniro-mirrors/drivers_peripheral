/*
 * Copyright (C) 2026 HiHope Open Source Organization .
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include <fcntl.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <scsi/sg.h>
#include <securec.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>

// 系统调用只在测试翻译单元中替换，真实模块源码和发布库不变。
namespace BlockStorageTest
{
struct Environment
{
    int nextFd = 20;
    std::map<int, std::shared_ptr<std::vector<uint8_t>>> files;
    std::map<void*, std::shared_ptr<std::vector<uint8_t>>> maps;
    bool failOpen = false, failCreate = false, failUnlink = false, failDup = false;
    bool failClose = false, failTruncate = false, failMap = false, failUnmap = false, failStat = false;
    bool failCopy = false, failZero = false, permission = true;
    int pid = 100, findResult = 0;
    std::function<int(sg_io_hdr&)> ioctlAction;
    std::vector<uint8_t> command;
    int closeCalls = 0;
};
inline Environment env;
inline void Reset()
{
    env = {};
}
inline int NewFd()
{
    int fd = env.nextFd++;
    env.files[fd] = std::make_shared<std::vector<uint8_t>>();
    return fd;
}
inline int Open(const char*, int)
{
    return env.failOpen ? -1 : NewFd();
}
inline int Mkstemp(char* path)
{
    EXPECT_STREQ("/data/chipset/el1/public/usb/blockstorage_XXXXXX", path);
    return env.failCreate ? -1 : NewFd();
}
inline int Unlink(const char*)
{
    return env.failUnlink ? -1 : 0;
}
inline int Close(int fd)
{
    ++env.closeCalls;
    const bool existed = env.files.erase(fd) != 0;
    if (!existed || env.failClose)
    {
        errno = EBADF;
        return -1;
    }
    return 0;
}
inline int Dup(int fd)
{
    if (env.failDup || env.files.find(fd) == env.files.end())
        return -1;
    int value = env.nextFd++;
    env.files[value] = env.files[fd];
    return value;
}
inline int Fcntl(int fd, int command, int = 0)
{
    if (command == F_GETFD)
        return env.files.count(fd) ? 0 : -1;
    return Dup(fd);
}
inline int Truncate(int fd, off_t size)
{
    auto found = env.files.find(fd);
    if (env.failTruncate || found == env.files.end() || size < 0)
        return -1;
    found->second->resize(static_cast<size_t>(size));
    return 0;
}
inline int Fstat(int fd, struct stat* value)
{
    auto found = env.files.find(fd);
    if (env.failStat || found == env.files.end())
        return -1;
    value->st_size = static_cast<decltype(value->st_size)>(found->second->size());
    return 0;
}
inline void* Map(void*, size_t size, int, int, int fd, off_t)
{
    auto found = env.files.find(fd);
    if (env.failMap || found == env.files.end() || size > found->second->size())
        return MAP_FAILED;
    void* address = found->second->data();
    env.maps[address] = found->second;
    return address;
}
inline int Unmap(void* address, size_t)
{
    if (env.failUnmap)
        return -1;
    return env.maps.erase(address) ? 0 : -1;
}
inline int Ioctl(int, unsigned long, void* value)
{
    auto& completion = *static_cast<sg_io_hdr*>(value);
    env.command.assign(completion.cmdp, completion.cmdp + completion.cmd_len);
    return env.ioctlAction ? env.ioctlAction(completion) : 0;
}
inline errno_t Copy(void* to, size_t capacity, const void* from, size_t length)
{
    return env.failCopy ? 1 : ::memcpy_s(to, capacity, from, length);
}
inline errno_t Zero(void* to, size_t capacity, int value, size_t length)
{
    return env.failZero ? 1 : ::memset_s(to, capacity, value, length);
}
struct TestIPCSkeleton
{
    static int GetCallingPid()
    {
        return env.pid;
    }
};
class TestSysfsDevNode
{
public:
    TestSysfsDevNode(uint32_t, uint32_t, uint8_t, const std::string&) {}
    int FindPath(std::string& path)
    {
        path = "/dev/sg-test";
        return env.findResult;
    }
};
}  // namespace BlockStorageTest

// 先包含系统头，再拦截实现中的边界调用，避免改变系统声明。
#define open BlockStorageTest::Open
#define close BlockStorageTest::Close
#define dup BlockStorageTest::Dup
#define fcntl BlockStorageTest::Fcntl
#define mkstemp BlockStorageTest::Mkstemp
#define unlink BlockStorageTest::Unlink
#define ftruncate BlockStorageTest::Truncate
#define fstat BlockStorageTest::Fstat
#define mmap BlockStorageTest::Map
#define munmap BlockStorageTest::Unmap
#define ioctl BlockStorageTest::Ioctl
#define memcpy_s BlockStorageTest::Copy
#define memset_s BlockStorageTest::Zero
