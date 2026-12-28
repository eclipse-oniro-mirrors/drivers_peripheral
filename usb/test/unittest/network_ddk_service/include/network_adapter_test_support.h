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
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <mutex>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <thread>
#include <type_traits>
#include <unistd.h>
#include <vector>
#ifndef ESHUTDOWN
#define ESHUTDOWN 108
#endif
#ifndef ENODATA
#define ENODATA 61
#endif
// 在系统文件边界映射 sysfs 到测试临时目录，保持完整目录遍历和文件解析。
namespace NetworkAdapterTest {
inline std::string root;
inline std::string MapPath(std::string p) {
    if (p.rfind("/sys/", 0) == 0)
        p = root + p;
#ifdef _WIN32
    std::replace(p.begin() + std::min<size_t>(2, p.size()), p.end(), ':', '~');
#endif
    return p;
}
struct Environment {
    std::function<int(unsigned long, void *)> ioctl;
    std::function<int(pollfd *, unsigned long, int)> poll;
    std::function<int()> select;
    std::function<ssize_t(void *, size_t)> recv;
    int openResult = 20, eventResult = 21, socketResult = -1, bindResult = 0, closeResult = 0;
    int writeResult = 8, closed = 0;
    std::vector<std::string> opened;
};
inline Environment env;
inline int Ioctl(int, unsigned long request, void *arg) {
    return env.ioctl ? env.ioctl(request, arg) : 0;
}
inline int Open(const char *path, int) {
    env.opened.push_back(path);
    return env.openResult;
}
inline int Close(int) {
    ++env.closed;
    return env.closeResult;
}
inline int Eventfd(unsigned int, int) {
    return env.eventResult;
}
inline ssize_t Read(int, void *, size_t n) {
    return n;
}
inline ssize_t Write(int, const void *, size_t) {
    return env.writeResult;
}
inline int Poll(pollfd *f, unsigned long n, int t) {
    if (env.poll)
        return env.poll(f, n, t);
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if (n > 1)
        f[1].revents = POLLIN;
    return 1;
}
inline int Socket(int, int, int) {
    return env.socketResult;
}
inline int Bind(int, const sockaddr *, unsigned int) {
    return env.bindResult;
}
inline ssize_t Recv(int, void *p, size_t n, int) {
    return env.recv ? env.recv(p, n) : -1;
}
inline int Select(int, fd_set *, fd_set *, fd_set *, timeval *) {
    return env.select ? env.select() : -1;
}
inline int Sleep(unsigned int) {
    std::this_thread::yield();
    return 0;
}
inline void Put(const std::string &name, const std::string &value) {
    auto p = MapPath(name);
    std::filesystem::create_directories(std::filesystem::path(p).parent_path());
    std::ofstream(p, std::ios::binary).write(value.data(), value.size());
}
inline void PutBytes(const std::string &name, const std::vector<uint8_t> &bytes) {
    Put(name, std::string(bytes.begin(), bytes.end()));
}
} // namespace NetworkAdapterTest
namespace NetworkAdapterTest {
class TestPath {
    std::filesystem::path value;

  public:
    TestPath(const std::filesystem::path &p) : value(p) {}
    TestPath filename() const {
        return TestPath(value.filename());
    }
    std::string string() const {
        auto s = value.string();
#ifdef _WIN32
        std::replace(s.begin(), s.end(), '~', ':');
#endif
        return s;
    }
};
class TestDirectoryEntry {
    std::filesystem::directory_entry value;

  public:
    TestDirectoryEntry(const std::filesystem::directory_entry &p) : value(p) {}
    auto path() const -> TestPath {
        return TestPath(value.path());
    }
    bool is_directory(std::error_code &ec) const {
        return value.is_directory(ec);
    }
};
class TestDirectoryIterator {
    std::vector<TestDirectoryEntry> entries;

  public:
    TestDirectoryIterator(const std::string &p, std::error_code &ec) {
        for (auto &e : std::filesystem::directory_iterator(MapPath(p), ec))
            entries.emplace_back(e);
    }
    auto begin() const {
        return entries.begin();
    }
    auto end() const {
        return entries.end();
    }
};
struct TestFilesystem {
    using directory_iterator = TestDirectoryIterator;
    static bool is_directory(const std::string &p, std::error_code &ec) {
        return std::filesystem::is_directory(MapPath(p), ec);
    }
};
class TestIfstream : public std::ifstream {
  public:
    std::istream &NetworkRead(char *p, std::streamsize n) {
        return std::ifstream::read(p, n);
    }
    explicit TestIfstream(const std::string &p, std::ios::openmode mode = std::ios::in)
        : std::ifstream(MapPath(p), mode) {}
};
} // namespace NetworkAdapterTest

inline ssize_t NetworkRead(int f, void *p, size_t n) {
    return NetworkAdapterTest::Read(f, p, n);
}
