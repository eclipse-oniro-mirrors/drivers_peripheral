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

#ifndef MOCK_SERIAL_CONTROL_H
#define MOCK_SERIAL_CONTROL_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/*
 * Programming interface of the fake USB serial (ttyUSB) device used by the USB
 * serial DDK service tests.
 *
 * The mock replaces the kernel tty driver with a real pseudo terminal pair:
 * open() on the fake device node returns the pty slave, so tcgetattr(),
 * tcsetattr(), tcdrain(), tcflush(), read() and write() keep their real
 * semantics. The test drives the device through the pty master exposed by
 * WriteToDevice()/ReadFromDevice()/DisconnectDevice(). No /dev/ttyUSB, /sys or
 * /data access is required, so the same binary runs on a PC and on
 * RK3568/RK7885.
 */

namespace mock_serial {

constexpr const char *MOCK_SERIAL_DEFAULT_TTY_PATH = "/dev/mock_ttyUSB0";

/* Restores every knob to its default and closes the fake device. */
void Reset();

/* Device node discovery (SysfsDevNode::FindPath test double). */
void SetSysfsFound(bool found);
void SetSysfsPath(const std::string &path);
bool IsSysfsFound();
std::string GetSysfsPath();

/* AccessToken permission test double (DdkPermissionManager). */
void SetPermissionGranted(bool granted);
bool IsPermissionGranted();

/* Fault injection on the next open() of the fake device node. */
void FailNextOpen(int32_t errorCode, int times = 1);

/* Fake device control through the pty master. */
bool IsDeviceOpen();
int32_t WriteToDevice(const std::vector<uint8_t> &data); /* data the service will read */
std::vector<uint8_t> ReadFromDevice(size_t maxSize);     /* data the service wrote */
void DisconnectDevice();                                 /* simulate an unplugged cable */
void ClearDeviceBuffers();

} // namespace mock_serial

#endif // MOCK_SERIAL_CONTROL_H
