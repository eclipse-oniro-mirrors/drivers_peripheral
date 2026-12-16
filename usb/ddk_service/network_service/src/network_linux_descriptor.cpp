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


#include "network_linux_adapter_state.h"
namespace OHOS {
namespace HDI {
namespace Usb {
namespace NetworkDdk {
namespace V1_0 {
bool FindUsbDeviceDir(uint32_t busNum, uint32_t devAddr, std::string& devDir)
{
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(SYSFS_USB_DEVICES, ec)) {
        if (ec) {
            ec.clear();
            continue;
        }
        if (!entry.is_directory(ec)) {
            if (ec) {
                ec.clear();
            }
            continue;
        }

        std::string name = entry.path().filename().string();
        // 按总线号和端口路径识别设备目录。
        auto colonPos = name.find(':');
        if (colonPos != std::string::npos) {
            continue; // 跳过配置接口子目录。
        }

        // 从目录名称中取得 USB 总线号。
        auto dashPos = name.find('-');
        if (dashPos == std::string::npos) {
            continue;
        }
        std::string busStr = name.substr(0, dashPos);
        if (busStr != std::to_string(busNum)) {
            continue;
        }

        // devnum 使用完整数值比较，避免设备地址的字符串子串误匹配。
        std::string devnumPath = entry.path().string() + "/devnum";
        std::string devnumStr = ReadSysfsFile(devnumPath);
        if (devnumStr.empty()) {
            continue;
        }
        uint32_t parsedDevnum = 0;
        try {
            parsedDevnum = static_cast<uint32_t>(std::stoul(devnumStr));
        } catch (...) {
            continue;
        }
        if (parsedDevnum != devAddr) {
            continue;
        }

        devDir = entry.path().string();
        return true;
    }
    return false;
}

// 扫描给定设备目录的接口项，返回各接口的类别、子类、协议和路径。

static std::vector<InterfaceInfo> ScanInterfaces(const std::string& devDir)
{
    HDF_LOGI("ScanInterfaces: entering, devDir=%{public}s", devDir.c_str());
    std::vector<InterfaceInfo> result;
    std::error_code ec;

    HDF_LOGI("ScanInterfaces: creating directory_iterator...");
    for (const auto& entry : std::filesystem::directory_iterator(devDir, ec)) {
        if (ec) {
            ec.clear();
            continue;
        }
        if (!entry.is_directory(ec)) {
            if (ec) {
                ec.clear();
            }
            continue;
        }

        std::string name = entry.path().filename().string();
        HDF_LOGI("ScanInterfaces: found entry=%{public}s", name.c_str());
        // 接口子目录名称包含总线、端口、配置和接口号。
        if (name.find(':') == std::string::npos) {
            continue;
        }

        InterfaceInfo info = {};
        info.sysfsPath = entry.path().string();

        // sysfs 接口字段以无 0x 前缀的十六进制输出，必须明确按 16 进制解析。
        auto tryStoul = [](const std::string& s, uint8_t& out) {
            if (s.empty()) {
                return;
            }
            try {
                out = static_cast<uint8_t>(std::stoul(s, nullptr, 16));
            } catch (...) {
                HDF_LOGW("ScanInterfaces: stoul failed for input=\"%{public}s\"", s.c_str());
            }
        };

        tryStoul(ReadSysfsFile(info.sysfsPath + "/bInterfaceNumber"), info.intfNumber);
        tryStoul(ReadSysfsFile(info.sysfsPath + "/bInterfaceClass"), info.intfClass);
        tryStoul(ReadSysfsFile(info.sysfsPath + "/bInterfaceSubClass"), info.intfSubClass);
        tryStoul(ReadSysfsFile(info.sysfsPath + "/bInterfaceProtocol"), info.intfProtocol);

        result.push_back(info);
    }
    HDF_LOGI("ScanInterfaces: loop done, found %{public}zu interface dirs", result.size());
    return result;
}

// 扫描当前备用设置的 ep_XX 目录，从目录名及属性取得端点地址和传输类型。

struct EndpointInfo {
    uint8_t address; // 完整端点地址，例如 0x81 为 IN、0x01 为 OUT。
    uint8_t attr;    // 传输类型属性，0x02 为 Bulk、0x03 为 Interrupt。
};

static std::vector<EndpointInfo> ScanEndpoints(const std::string& intfPath)
{
    HDF_LOGI("ScanEndpoints: entering, intfPath=%{public}s", intfPath.c_str());
    std::vector<EndpointInfo> result;
    std::error_code ec;

    HDF_LOGI("ScanEndpoints: creating directory_iterator...");
    for (const auto& entry : std::filesystem::directory_iterator(intfPath, ec)) {
        if (ec) {
            ec.clear();
            continue;
        }
        if (!entry.is_directory(ec)) {
            if (ec) {
                ec.clear();
            }
            continue;
        }

        std::string name = entry.path().filename().string();
        // 读取 ep_XX 端点目录。
        if (name.size() < 4 || name[0] != 'e' || name[1] != 'p' || name[2] != '_') {
            continue;
        }

        std::string hexStr = name.substr(3);
        EndpointInfo epInfo = {};
        try {
            epInfo.address = static_cast<uint8_t>(std::stoul(hexStr, nullptr, 16));
        } catch (...) {
            HDF_LOGW("ScanEndpoints: invalid endpoint name=%{public}s", name.c_str());
            continue;
        }

        std::string attrStr = ReadSysfsFile(entry.path().string() + "/bmAttributes");
        if (!attrStr.empty()) {
            try {
                // bmAttributes 同样按无前缀十六进制解析。
                epInfo.attr = static_cast<uint8_t>(std::stoul(attrStr, nullptr, 16));
            } catch (...) {
                HDF_LOGW("ScanEndpoints: invalid bmAttributes=%{public}s", attrStr.c_str());
            }
        }

        result.push_back(epInfo);
    }
    return result;
}

// 分离原驱动并占用接口；未取得接口时 USB 访问可能被内核占用拒绝。
// 关闭时按占用记录释放控制和数据接口。


static uint32_t DetectProtocol(uint8_t intfClass, uint8_t intfSubClass, uint8_t intfProtocol)
{
    if (intfClass == CDC_CLASS) {
        if (intfSubClass == CDC_ECM_SUBCLASS) { // CDC 以太网控制模型。
            return NET_PROTO_CDC_ECM;
        }
        if (intfSubClass == CDC_NCM_SUBCLASS) { // CDC 网络控制模型。
            return NET_PROTO_CDC_NCM;
        }
        // 其余 CDC 子类保留为未识别协议。
    }
    if (intfClass == WIRELESS_CLASS && intfSubClass == RNDIS_SUBCLASS && intfProtocol == RNDIS_PROTO) {
        return NET_PROTO_RNDIS;
    }
    return 0xFF; // 未识别的协议。
}

// 一个 USB 设备同一时刻只有一套活动配置。
// 适配层解析该活动配置提供的接口和端点。

// RNDIS 的 USB 请求由统一完成线程持有至 usbfs 最终归还。

static void DetectDeviceInterfaces(const std::vector<InterfaceInfo>& interfaces,
                                   AdapterNetDeviceInfo* info,
                                   uint8_t& ctrlIf,
                                   uint8_t& dataIf,
                                   uint32_t& caps)
{
    uint32_t detectedProto = 0xFF;
    ctrlIf = 0xFF;
    dataIf = 0xFF;
    caps = DeviceCapBits::NONE;

    for (const auto& iface : interfaces) {
        if (iface.intfClass == 0x0A) { // CDC 数据接口类别。
            dataIf = iface.intfNumber;
        }
        if (detectedProto == 0xFF) {
            uint32_t proto = DetectProtocol(iface.intfClass, iface.intfSubClass, iface.intfProtocol);
            if (proto != 0xFF) {
                detectedProto = proto;
                ctrlIf = iface.intfNumber;
                // 现有兼容识别按协议给出内部候选能力。
                if (proto == NET_PROTO_CDC_ECM) {
                    caps = DeviceCapBits::STANDARD_CDC_ECM;
                } else if (proto == NET_PROTO_CDC_NCM) {
                    caps = DeviceCapBits::STANDARD_CDC_NCM;
                }
            }
        }
    }

    // 现有兼容识别路径在只发现控制接口时，以后一个编号作为候选数据接口。
    if (dataIf == 0xFF && ctrlIf != 0xFF) {
        dataIf = ctrlIf + 1;
    }

    // 识别失败时保留 UNKNOWN，由调用方返回 NOT_SUPPORTED。

    info->protocol = detectedProto;
    info->controlInterface = ctrlIf;
    info->dataInterface = dataIf;
}

// 现有兼容路径从原始描述符中查找数据接口的 Bulk 端点。
// sysfs 只显示当前备用设置，原始描述符则包含其他备用设置。
// 标准 ECM/NCM 使用独立的活动配置和完整端点对解析。
// 按端点方向记录地址及对应的发现标志。
static void RecordBulkEndpoint(uint8_t epAddr, uint8_t& epOut, uint8_t& epIn, bool& foundOut, bool& foundIn)
{
    if (epAddr & USB_ENDPOINT_IN_MASK) {
        epIn = epAddr;
        foundIn = true;
    } else {
        epOut = epAddr;
        foundOut = true;
    }
}

// 遍历兼容路径的原始描述符，记录首组候选批量端点。
static bool ParseDataEndpointBytes(const std::vector<uint8_t>& buf, uint8_t dataIf, uint8_t& epOut, uint8_t& epIn)
{
    // 线性遍历描述符，只在当前候选数据接口范围收集端点。
    bool foundIn = false;
    bool foundOut = false;
    bool inDataAlt = false;
    int curIfEpLeft = 0;
    size_t off = 0;
    while (off + 2 <= buf.size()) {
        uint8_t bLen = buf[off];
        if (bLen < 2 || off + bLen > buf.size()) {
            break; // 描述符长度或边界异常时停止遍历。
        }
        uint8_t bType = buf[off + 1];
        if (bType == USB_INTERFACE_DESCRIPTOR_TYPE && bLen >= USB_INTERFACE_DESCRIPTOR_SIZE) {
            // 接口描述符给出接口号、备用设置、端点数及功能类别。
            uint8_t ifNum = buf[off + USB_INTERFACE_NUMBER_OFFSET];
            int endpointCount = buf[off + USB_INTERFACE_ENDPOINT_COUNT_OFFSET];
            uint8_t cls = buf[off + USB_INTERFACE_CLASS_OFFSET];
            inDataAlt = (cls == USB_CDC_DATA_CLASS && ifNum == dataIf && endpointCount > 0);
            curIfEpLeft = inDataAlt ? endpointCount : 0;
        } else if (bType == USB_ENDPOINT_DESCRIPTOR_TYPE && bLen >= USB_ENDPOINT_DESCRIPTOR_SIZE && inDataAlt &&
                   curIfEpLeft > 0) {
            // 端点描述符包含地址与传输类型。
            uint8_t epAddr = buf[off + USB_ENDPOINT_ADDRESS_OFFSET];
            uint8_t epAttr = buf[off + USB_ENDPOINT_ATTRIBUTES_OFFSET];
            if (epAttr == USB_TRANSFER_BULK) { // 只收集批量传输端点。
                RecordBulkEndpoint(epAddr, epOut, epIn, foundOut, foundIn);
            }
            curIfEpLeft--;
            if (curIfEpLeft == 0) {
                inDataAlt = false; // 进入下一接口时停止沿用前一接口的候选端点。
            }
        }
        off += bLen;
        if (foundIn && foundOut) {
            break; // 取得第一组候选端点后结束兼容扫描。
        }
    }

    if (foundIn && foundOut) {
        HDF_LOGI("ParseDataEndpointsFromRawDesc: dataIf=%{public}u -> epOut=0x%{public}02x epIn=0x%{public}02x",
                 dataIf,
                 epOut,
                 epIn);
    } else {
        HDF_LOGI("ParseDataEndpointsFromRawDesc: no bulk pair for dataIf=%{public}u "
                 "(foundIn=%{public}d foundOut=%{public}d)",
                 dataIf,
                 foundIn,
                 foundOut);
    }
    return foundIn && foundOut;
}

static bool ParseDataEndpointsFromRawDesc(const std::string& devDir, uint8_t dataIf, uint8_t& epOut, uint8_t& epIn)
{
    std::string descPath = devDir + "/descriptors";
    std::ifstream f(descPath, std::ios::binary);
    if (!f.is_open()) {
        HDF_LOGE("ParseDataEndpointsFromRawDesc: cannot open %{public}s, errno=%{public}d", descPath.c_str(), errno);
        return false;
    }
    f.seekg(0, std::ios::end);
    size_t size = static_cast<size_t>(f.tellg());
    if (size < 2 || size > MAX_DESC_BLOB_SIZE) {
        HDF_LOGE(
            "ParseDataEndpointsFromRawDesc: invalid size=%{public}zu (min=2 max=%{public}u)", size, MAX_DESC_BLOB_SIZE);
        return false;
    }
    std::vector<uint8_t> buf(size);
    f.seekg(0, std::ios::beg);
    f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(size));
    if (f.gcount() < 2) {
        return false;
    }

    return ParseDataEndpointBytes(buf, dataIf, epOut, epIn);
}

// 按接口编号返回对应的 sysfs 路径。
static std::string FindInterfacePath(const std::vector<InterfaceInfo>& interfaces, uint8_t ifNum)
{
    for (const auto& iface : interfaces) {
        if (iface.intfNumber == ifNum) {
            return iface.sysfsPath;
        }
    }
    return {};
}

// 读取当前备用设置的批量端点，并记录发现结果。
void LinuxNetworkOsAdapter::ReadSysfsEndpoints(const std::string& dataIfacePath, const std::shared_ptr<DeviceCtx>& ctx)
{
    auto endpoints = ScanEndpoints(dataIfacePath);
    bool foundBulk = false;
    for (const auto& ep : endpoints) {
        if (ep.attr == USB_TRANSFER_BULK) { // 批量传输端点。
            if (ep.address & USB_ENDPOINT_IN_MASK) {
                ctx->epIn = ep.address; // 设备到主机方向。
            } else {
                ctx->epOut = ep.address; // 主机到设备方向。
            }
            foundBulk = true;
        }
    }
    if (foundBulk) {
        HDF_LOGI("ParseUsbDescriptor: epOut=0x%{public}02x epIn=0x%{public}02x from iface path=%{public}s",
                 ctx->epOut,
                 ctx->epIn,
                 dataIfacePath.c_str());
    } else {
        HDF_LOGW("ParseUsbDescriptor: no bulk endpoints found in iface path=%{public}s, "
                 "using defaults",
                 dataIfacePath.c_str());
    }
}

void LinuxNetworkOsAdapter::DiscoverBulkEndpoints(const std::vector<InterfaceInfo>& interfaces,
                                                  uint8_t dataIf,
                                                  uint8_t ctrlIf,
                                                  const std::string& devDir,
                                                  std::shared_ptr<DeviceCtx>& ctx)
{
    std::string dataIfacePath = FindInterfacePath(interfaces, dataIf);

    // 候选数据接口目录不存在时，现有兼容路径继续使用控制接口目录。
    if (dataIfacePath.empty() && dataIf != ctrlIf) {
        HDF_LOGI("DiscoverBulkEndpoints: dataIf=%{public}u not found in sysfs, "
                 "falling back to ctrlIf=%{public}u",
                 dataIf,
                 ctrlIf);
        dataIfacePath = FindInterfacePath(interfaces, ctrlIf);
        ctx->deviceCaps |= DeviceCapBits::SINGLE_INTERFACE;
    }

    if (!dataIfacePath.empty()) {
        ReadSysfsEndpoints(dataIfacePath, ctx);
    } else {
        HDF_LOGW("ParseUsbDescriptor: cannot read endpoints from sysfs, using defaults");
    }

    // 当前备用设置没有完整 Bulk 端点对时，兼容路径继续读取原始配置描述符。
    uint8_t rawEpOut = ctx->epOut;
    uint8_t rawEpIn = ctx->epIn;
    if (!devDir.empty() && ParseDataEndpointsFromRawDesc(devDir, dataIf, rawEpOut, rawEpIn)) {
        ctx->epOut = rawEpOut;
        ctx->epIn = rawEpIn;
        HDF_LOGI("ParseUsbDescriptor: raw-descriptor endpoint override: "
                 "epOut=0x%{public}02x epIn=0x%{public}02x",
                 ctx->epOut,
                 ctx->epIn);
    }
}

// 从原始描述符提取以太网和 NCM 功能字段，供现有兼容路径使用。
// 独立标志记录描述符是否存在，能力字段保留设备声明的实际值。
struct CdcFuncDescResult {
    bool etherDescFound = false;
    uint8_t iMACAddress = 0;           // MAC 地址对应的 USB 字符串索引。
    uint32_t bmEthernetStatistics = 0; // 设备统计能力位图，0 表示未声明。
    uint16_t wMaxSegmentSize = 0;      // 设备声明的完整以太网帧长。
    uint16_t wNumberMCFilters = 0;     // 组播容量为 0 表示不支持地址表。
    bool ncmDescFound = false;
    uint8_t bmNetworkCapabilities = 0;
};

// 输出接口及端点描述符摘要，便于定位布局。
static void DumpUsbDescriptors(const std::vector<uint8_t>& buf)
{
    // 输出接口和端点描述符摘要，用于定位备用设置与端点布局。
    {
        size_t off = 0;
        while (off + 2 <= buf.size()) {
            uint8_t bLen = buf[off];
            if (bLen < 2) {
                break;
            }
            if (off + bLen > buf.size()) {
                break;
            }
            uint8_t bType = buf[off + 1];
            if (bType == USB_INTERFACE_DESCRIPTOR_TYPE && bLen >= USB_INTERFACE_DESCRIPTOR_SIZE) {
                // 接口描述符摘要。
                HDF_LOGI("DESC_DUMP: INTERFACE @%{public}zu: ifNum=%{public}u alt=%{public}u endpointCount=%{public}u "
                         "cls=0x%{public}02x sub=0x%{public}02x proto=0x%{public}02x",
                         off,
                         buf[off + 2],
                         buf[off + 3],
                         buf[off + 4],
                         buf[off + 5],
                         buf[off + 6],
                         buf[off + 7]);
            } else if (bType == USB_ENDPOINT_DESCRIPTOR_TYPE && bLen >= USB_ENDPOINT_DESCRIPTOR_SIZE) {
                // 端点描述符摘要。
                uint8_t epAddr = buf[off + USB_ENDPOINT_ADDRESS_OFFSET];
                uint8_t epAttr = buf[off + USB_ENDPOINT_ATTRIBUTES_OFFSET];
                uint16_t epMax = buf[off + 4] | (buf[off + 5] << 8);
                HDF_LOGI("DESC_DUMP: ENDPOINT @%{public}zu: addr=0x%{public}02x attr=0x%{public}02x maxPkt=%{public}u",
                         off,
                         epAddr,
                         epAttr,
                         epMax);
            }
            off += bLen;
        }
    }
}

// 提取兼容路径使用的以太网功能字段。
static void ParseEthernetFunction(const std::vector<uint8_t>& buf, size_t offset, CdcFuncDescResult& result)
{
    // 以太网功能描述符：MAC 索引偏移 3、统计位图偏移 4、帧长偏移 8、组播信息偏移 10。
    // 多字节字段使用小端编码，字段读取前已检查最小长度。
    result.iMACAddress = buf[offset + 3];
    result.bmEthernetStatistics =
        static_cast<uint32_t>(buf[offset + 4]) | (static_cast<uint32_t>(buf[offset + 5]) << 8) |
        (static_cast<uint32_t>(buf[offset + 6]) << 16) | (static_cast<uint32_t>(buf[offset + 7]) << 24);
    result.wMaxSegmentSize = static_cast<uint16_t>(buf[offset + 8]) | (static_cast<uint16_t>(buf[offset + 9]) << 8);
    result.wNumberMCFilters = static_cast<uint16_t>(buf[offset + 10]) | (static_cast<uint16_t>(buf[offset + 11]) << 8);
    result.etherDescFound = true;
    HDF_LOGI("ParseCdcFuncDescriptors: Ethernet desc OK, iMAC=%{public}u stats=0x%{public}08x "
             "maxSeg=%{public}u mcFilters=%{public}u",
             result.iMACAddress,
             result.bmEthernetStatistics,
             result.wMaxSegmentSize,
             result.wNumberMCFilters);
}

// 遍历类接口描述符，汇总以太网及 NCM 声明。
static CdcFuncDescResult ParseCdcFunctionBytes(const std::vector<uint8_t>& buf)
{
    CdcFuncDescResult result = {};
    // 按 bLength 前进，只解析类接口描述符，并检查实际文件边界。
    size_t offset = 0;
    int csInterfaceCount = 0;
    while (offset + 2 <= buf.size()) {
        uint8_t bLength = buf[offset];
        if (bLength < 2) {
            break; // 描述符结构异常时停止。
        }

        size_t nextOffset = offset + bLength;
        if (nextOffset > buf.size()) {
            break;
        }

        uint8_t bDescriptorType = buf[offset + 1];

        if (bDescriptorType == USB_DESC_CSINTERFACE && bLength >= 3) {
            uint8_t bDescriptorSubType = buf[offset + 2];
            csInterfaceCount++;
            HDF_LOGI(
                "ParseCdcFuncDescriptors: CS_INTERFACE subtype=0x%{public}02x len=%{public}u at offset=%{public}zu",
                bDescriptorSubType,
                bLength,
                offset);

            if (bDescriptorSubType == CDC_SUBTYPE_ETHERNET && bLength >= ETHER_DESC_MIN_SIZE) {
                ParseEthernetFunction(buf, offset, result);
            }

            if (bDescriptorSubType == CDC_SUBTYPE_NCM && bLength >= NCM_DESC_MIN_SIZE) {
                // NCM 功能描述符的版本位于偏移 3，网络能力位图位于偏移 5。
                result.bmNetworkCapabilities = buf[offset + 5];
                result.ncmDescFound = true;
                HDF_LOGI("ParseCdcFuncDescriptors: NCM desc OK, caps=0x%{public}02x", result.bmNetworkCapabilities);
            }
        }

        offset = nextOffset;
    }

    HDF_LOGI("ParseCdcFuncDescriptors: total CS_INTERFACE descriptors=%{public}d, "
             "etherDesc=%{public}d ncmDesc=%{public}d",
             csInterfaceCount,
             result.etherDescFound,
             result.ncmDescFound);

    return result;
}

static CdcFuncDescResult ParseCdcFuncDescriptors(const std::string& devDir)
{
    CdcFuncDescResult result = {};

    std::string descPath = devDir + "/descriptors";
    std::ifstream f(descPath, std::ios::binary);
    if (!f.is_open()) {
        HDF_LOGE("ParseCdcFuncDescriptors: cannot open %{public}s, errno=%{public}d", descPath.c_str(), errno);
        return result; // 描述符读取失败，交由调用方按现有兼容路径处理。
    }

    // 读取原始二进制描述符数据。
    f.seekg(0, std::ios::end);
    size_t size = static_cast<size_t>(f.tellg());
    HDF_LOGI("ParseCdcFuncDescriptors: %{public}s size=%{public}zu", descPath.c_str(), size);
    if (size < 2 || size > MAX_DESC_BLOB_SIZE) {
        HDF_LOGE("ParseCdcFuncDescriptors: invalid size=%{public}zu (min=2 max=%{public}u)", size, MAX_DESC_BLOB_SIZE);
        return result;
    }
    std::vector<uint8_t> buf(size);
    f.seekg(0, std::ios::beg);
    f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(size));
    size_t bytesRead = static_cast<size_t>(f.gcount());
    HDF_LOGI("ParseCdcFuncDescriptors: read %{public}zu bytes", bytesRead);
    if (bytesRead < 2) {
        return result;
    }

    DumpUsbDescriptors(buf);

    return ParseCdcFunctionBytes(buf);
}

// 读取 sysfs 厂商和产品编号，按原有规则处理数值转换失败。
static void ReadDeviceIdentifiers(const std::string& devDir, AdapterNetDeviceInfo* info)
{
    std::string vidStr = ReadSysfsFile(devDir + "/idVendor");
    std::string pidStr = ReadSysfsFile(devDir + "/idProduct");
    if (!vidStr.empty()) {
        try {
            info->vid = static_cast<uint16_t>(std::stoul(vidStr, nullptr, 16));
        } catch (...) {
            HDF_LOGW("ParseUsbDescriptor: invalid vidStr=%{public}s", vidStr.c_str());
            info->vid = 0;
        }
    }
    if (!pidStr.empty()) {
        try {
            info->pid = static_cast<uint16_t>(std::stoul(pidStr, nullptr, 16));
        } catch (...) {
            HDF_LOGW("ParseUsbDescriptor: invalid pidStr=%{public}s", pidStr.c_str());
            info->pid = 0;
        }
    }
    HDF_LOGI("ParseUsbDescriptor: vid=0x%{public}04x pid=0x%{public}04x", info->vid, info->pid);
}

// 保存兼容路径的功能声明及帧容量。
int32_t LinuxNetworkOsAdapter::ParseCompatibleCapabilities(const std::string& devDir,
                                                           const std::shared_ptr<DeviceCtx>& ctx,
                                                           AdapterNetDeviceInfo* info)
{
    // 现有兼容路径优先使用功能描述符帧长，未取得时保留其既有默认值。
    info->maxFrameSize = DEFAULT_MAX_FRAME;
    info->maxSegmentSize = DEFAULT_MTU;

    // 读取以太网功能描述符中的帧长、组播和统计声明。
    CdcFuncDescResult cdcDesc = ParseCdcFuncDescriptors(devDir);
    if (cdcDesc.etherDescFound && cdcDesc.wMaxSegmentSize > 0) {
        info->maxFrameSize = cdcDesc.wMaxSegmentSize;
        info->maxSegmentSize = cdcDesc.wMaxSegmentSize;
        HDF_LOGI("ParseUsbDescriptor: Ethernet descriptor found, "
                 "wMaxSegmentSize=%{public}u",
                 cdcDesc.wMaxSegmentSize);
    }

    // 保存描述符字段供能力查询使用。
    // 描述符是否存在单独记录，因为组播容量或统计位图为零也可能是合法声明。
    ctx->etherDescFound = cdcDesc.etherDescFound;
    if (cdcDesc.etherDescFound) {
        ctx->etherStatsBitmap = cdcDesc.bmEthernetStatistics;
        ctx->etherMcFilterCount = cdcDesc.wNumberMCFilters;
        ctx->maxSegmentSize = cdcDesc.wMaxSegmentSize;
    } else {
        ctx->maxSegmentSize = 0;
    }
    ctx->ncmNetworkCapabilities = cdcDesc.ncmDescFound ? cdcDesc.bmNetworkCapabilities : 0;

    std::fill_n(info->mac, MAC_ADDR_LEN, 0);
    HDF_LOGI("ParseUsbDescriptor: protocol=%{public}u ctrlIf=%{public}u dataIf=%{public}u "
             "maxFrame=%{public}u maxSeg=%{public}u etherDesc=%{public}d ncmDesc=%{public}d "
             "statsBitmap=0x%{public}08x mcFilters=%{public}u",
             info->protocol,
             info->controlInterface,
             info->dataInterface,
             info->maxFrameSize,
             info->maxSegmentSize,
             cdcDesc.etherDescFound,
             cdcDesc.ncmDescFound,
             cdcDesc.bmEthernetStatistics,
             cdcDesc.wNumberMCFilters);
    return HDF_SUCCESS;
}

// 保持兼容识别顺序，准备接口和端点能力。
int32_t LinuxNetworkOsAdapter::ParseCompatibleLayout(const std::string& devDir,
                                                     const std::vector<InterfaceInfo>& interfaces,
                                                     std::shared_ptr<DeviceCtx>& ctx,
                                                     AdapterNetDeviceInfo* info)
{
    uint8_t ctrlIf = 0;
    uint8_t dataIf = 0;
    HDF_LOGI("ParseUsbDescriptor: calling DetectDeviceInterfaces...");
    uint32_t detectedCaps = DeviceCapBits::NONE;
    DetectDeviceInterfaces(interfaces, info, ctrlIf, dataIf, detectedCaps);
    ctx->deviceCaps = detectedCaps;
    HDF_LOGI("ParseUsbDescriptor: DetectDeviceInterfaces done, proto=%{public}u ctrlIf=%{public}u dataIf=%{public}u "
             "caps=0x%{public}x",
             info->protocol,
             ctrlIf,
             dataIf,
             detectedCaps);

    // 协议必须经实际接口识别，UNKNOWN 表示当前不支持。
    if (info->protocol == 0xFF) {
        HDF_LOGE("ParseUsbDescriptor: protocol not recognized (vid=0x%{public}04x pid=0x%{public}04x)",
                 info->vid,
                 info->pid);
        return NETWORK_DDK_NOT_SUPPORTED;
    }

    HDF_LOGI(
        "ParseUsbDescriptor: calling DiscoverBulkEndpoints dataIf=%{public}u ctrlIf=%{public}u...", dataIf, ctrlIf);
    DiscoverBulkEndpoints(interfaces, dataIf, ctrlIf, devDir, ctx);
    HDF_LOGI("ParseUsbDescriptor: DiscoverBulkEndpoints done, epOut=0x%{public}02x epIn=0x%{public}02x",
             ctx->epOut,
             ctx->epIn);

    ctx->controlInterface = ctrlIf;
    ctx->dataInterface = dataIf;

    return ParseCompatibleCapabilities(devDir, ctx, info);
}

// 将已验证的活动布局发布到设备上下文和打开结果。
int32_t LinuxNetworkOsAdapter::ApplyActiveLayout(
    const EcmLayout& layout, const std::shared_ptr<DeviceCtx>& ctx, AdapterNetDeviceInfo* info, bool isEcm, bool isNcm)
{
    ctx->ecm = layout;
    ctx->controlInterface = layout.controlInterface;
    ctx->dataInterface = layout.dataInterface;
    ctx->epIn = layout.epIn;
    ctx->epOut = layout.epOut;
    ctx->maxSegmentSize = layout.maxFrameSize;
    ctx->etherDescFound = true;
    ctx->etherMcFilterCount = layout.multicastCapacity;
    ctx->etherStatsBitmap = layout.statisticsBitmap;
    ctx->protocol = isEcm ? NET_PROTO_CDC_ECM : (isNcm ? NET_PROTO_CDC_NCM : NET_PROTO_RNDIS);
    info->protocol = ctx->protocol;
    ctx->ncmNetworkCapabilities = layout.ncmCapabilities;
    info->controlInterface = layout.controlInterface;
    info->dataInterface = layout.dataInterface;
    info->maxFrameSize = layout.maxFrameSize;
    info->maxSegmentSize = layout.maxFrameSize - ETHERNET_HEADER_SIZE;
    info->notificationSupported = layout.notifyEndpoint != 0;
    return HDF_SUCCESS;
}

// 读取当前配置并验证网络功能的接口和端点布局。
int32_t LinuxNetworkOsAdapter::ParseActiveLayout(const std::string& devDir,
                                                 const std::shared_ptr<DeviceCtx>& ctx,
                                                 AdapterNetDeviceInfo* info,
                                                 bool isEcm,
                                                 bool isNcm,
                                                 bool isRndis)
{
    std::ifstream descriptors(devDir + "/descriptors", std::ios::binary);
    if (!descriptors) {
        return NETWORK_DDK_IO_ERROR;
    }
    std::vector<uint8_t> bytes(18);
    if (!descriptors.read(reinterpret_cast<char*>(bytes.data()), 18) || bytes[0] != 18 || bytes[1] != 1 ||
        bytes[17] == 0) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    // 按文件实际长度读取全部配置，再检查每个配置的 16 位长度边界。
    const size_t limit = 18 + static_cast<size_t>(bytes[17]) * 65535;
    bytes.resize(limit);
    descriptors.read(reinterpret_cast<char*>(bytes.data() + 18), static_cast<std::streamsize>(limit - 18));
    bytes.resize(18 + static_cast<size_t>(descriptors.gcount()));
    uint32_t config =
        static_cast<uint32_t>(std::strtoul(ReadSysfsFile(devDir + "/bConfigurationValue").c_str(), nullptr, 10));
    double speed = std::strtod(ReadSysfsFile(devDir + "/speed").c_str(), nullptr);
    EcmLayout layout;
    if (ParseEcmConfiguration(bytes.data(),
                              bytes.size(),
                              static_cast<uint8_t>(config),
                              speed >= USB_HIGH_SPEED_MBPS,
                              layout,
                              isEcm ? 6 : (isNcm ? 0x0d : 0xff)) != EcmParseResult::VALID) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    ctx->usbSpeed = static_cast<uint32_t>(speed);
    if (!isEcm && !isNcm && isRndis && !layout.notifyEndpoint) {
        return NETWORK_DDK_PROTOCOL_ERROR;
    }
    return ApplyActiveLayout(layout, ctx, info, isEcm, isNcm);
}

int32_t LinuxNetworkOsAdapter::ParseUsbDescriptor(int32_t netFd, AdapterNetDeviceInfo* info)
{
    if (info == nullptr) {
        return NETWORK_DDK_INVALID_PARAMETER;
    }
    auto ctx = GetCtx(netFd);
    if (ctx == nullptr) {
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }

    std::string devDir;
    if (!FindUsbDeviceDir(ctx->busNum, ctx->devAddr, devDir)) {
        HDF_LOGE("ParseUsbDescriptor: device dir not found, bus=%{public}u addr=%{public}u", ctx->busNum, ctx->devAddr);
        return NETWORK_DDK_DEVICE_NOT_FOUND;
    }
    ReadDeviceIdentifiers(devDir, info);

    HDF_LOGI("ParseUsbDescriptor: devDir=%{public}s, scanning interfaces...", devDir.c_str());
    auto interfaces = ScanInterfaces(devDir);
    HDF_LOGI("ParseUsbDescriptor: ScanInterfaces found %{public}zu interfaces", interfaces.size());

    bool isEcm = std::any_of(interfaces.begin(), interfaces.end(), [](const InterfaceInfo& iface) {
        return iface.intfClass == 2 && iface.intfSubClass == 6 && iface.intfProtocol == 0;
    });
    bool isNcm = std::any_of(interfaces.begin(), interfaces.end(), [](const InterfaceInfo& iface) {
        return iface.intfClass == 2 && iface.intfSubClass == 0x0d && iface.intfProtocol == 0;
    });
    const bool isRndis = std::any_of(interfaces.begin(), interfaces.end(), [](const InterfaceInfo& i) {
        return DetectProtocol(i.intfClass, i.intfSubClass, i.intfProtocol) == NET_PROTO_RNDIS;
    });
    if (isEcm || isNcm || isRndis) {
        return ParseActiveLayout(devDir, ctx, info, isEcm, isNcm, isRndis);
    }

    return ParseCompatibleLayout(devDir, interfaces, ctx, info);
}

}
}
}
}
}
