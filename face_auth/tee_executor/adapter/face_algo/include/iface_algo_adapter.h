/*
 * Copyright (c) 2026 Hunan OpenValley Digital Industry Development Co., Ltd.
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

#ifndef IFACE_ALGO_ADAPTER_H
#define IFACE_ALGO_ADAPTER_H

#include <memory>
#include <vector>

#include "common_define.h"

namespace OHOS::HDI::FaceAuth {

// Non-owning deleter: the adapter instance lifecycle is managed by the plugin, not by unique_ptr.
struct NoOpDeleter {
    void operator()(class IFaceAlgoAdapter *) const {}
};

class IFaceAlgoAdapter {
public:
    enum class TipCode {
        OK = 0,
        FAIL,
        TOO_BRIGHT,
        TOO_DARK,
        NOT_DETECTED,
        MULTIPLE_FACE_DETECTED,
        HALF_SHADOWED,
        OUT_OF_BOUNDS,
        POOR_GAZE,
        LIVENESS_DETECTION_FAIL
    };

    enum class Format {
        RGBA_8888,
        JPEG
    };

    struct ImageFormat {
        Format format;
        uint32_t width;
        uint32_t height;
    };

    struct Image {
        ImageFormat imageFormat;
        std::vector<uint8_t> data;
    };

    enum class RotationDirection {
        NONE = 0,
        LEFT,
        RIGHT
    };

    static std::unique_ptr<IFaceAlgoAdapter, NoOpDeleter> Create();

    virtual ~IFaceAlgoAdapter() = default;

    virtual ResultCode Init() = 0;
    virtual ResultCode Release() = 0;

    virtual TipCode ComputeFeature(const Image &image, std::vector<uint8_t> &feature) = 0;
    virtual TipCode GetRotationDirection(const Image &image, RotationDirection &direction) = 0;
};

} // namespace OHOS::HDI::FaceAuth

#endif // IFACE_ALGO_ADAPTER_H
