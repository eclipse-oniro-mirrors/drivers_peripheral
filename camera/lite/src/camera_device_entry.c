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

/**
 * @file camera_device_entry.c
 *
 * @brief dlopen entry of the lite camera device HDI service.
 *
 * The passthrough proxy loads libcamera_device_service_1.0 and resolves
 * CameraDeviceImplGetInstance to obtain the device object.
 */

#include "camera_service.h"

struct ICameraDevice *CameraDeviceImplGetInstance(void)
{
    return CameraServiceGetDeviceIface();
}

void CameraDeviceImplRelease(struct ICameraDevice *instance)
{
    (void)instance;
}
