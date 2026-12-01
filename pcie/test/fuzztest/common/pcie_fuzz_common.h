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

#ifndef PCIE_FUZZ_COMMON_H
#define PCIE_FUZZ_COMMON_H

#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace OHOS {
namespace HDI {
namespace Pcie {
namespace Driver {

inline void RemoveTree(const std::string &path)
{
    DIR *dir = opendir(path.c_str());
    if (dir == nullptr) {
        return;
    }
    struct dirent *entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        std::string name = entry->d_name;
        if (name == "." || name == "..") {
            continue;
        }
        std::string child = path + "/" + name;
        struct stat st;
        if (lstat(child.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
            RemoveTree(child);
        } else {
            unlink(child.c_str());
        }
    }
    closedir(dir);
    rmdir(path.c_str());
}

// Creates a unique writable temp directory so fuzzers can synthesize a sysfs tree.
class PcieFuzzTempDir {
public:
    PcieFuzzTempDir()
    {
        char firstTemplate[] = "/data/local/tmp/pcie_fuzz_XXXXXX";
        char *dir = mkdtemp(firstTemplate);
        if (dir == nullptr) {
            char secondTemplate[] = "/tmp/pcie_fuzz_XXXXXX";
            dir = mkdtemp(secondTemplate);
        }
        if (dir != nullptr) {
            path_ = dir;
        }
    }

    ~PcieFuzzTempDir()
    {
        if (!path_.empty()) {
            RemoveTree(path_);
        }
    }

    bool Valid() const
    {
        return !path_.empty();
    }

    const std::string &Path() const
    {
        return path_;
    }

private:
    std::string path_;
};

inline bool MakeDir(const std::string &path)
{
    return mkdir(path.c_str(), 0700) == 0;
}

inline void WriteTextFile(const std::string &path, const std::string &content)
{
    std::ofstream outputStream(path);
    outputStream << content;
}

} // namespace Driver
} // namespace Pcie
} // namespace HDI
} // namespace OHOS

#endif // PCIE_FUZZ_COMMON_H