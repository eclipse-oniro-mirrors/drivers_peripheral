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
 * @file camera_host_entry.c
 *
 * @brief dlopen entry of the lite camera host HDI service.
 *
 * The single module library libcamera_service_1.0 exports
 * CameraHostImplGetInstance; the caller links the library (or resolves the
 * symbol after loading it) to obtain the host object.
 */

#include "camera_service.h"

struct ICameraHost *CameraHostImplGetInstance(void)
{
    return CameraServiceGetHost();
}

void CameraHostImplRelease(struct ICameraHost *instance)
{
    (void)instance;
}
