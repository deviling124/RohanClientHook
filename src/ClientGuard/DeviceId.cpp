#include "DeviceId.h"
#include "../../shared/NovaChannel.h"
#include <windows.h>
#include <winioctl.h>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#pragma comment(lib, "advapi32.lib")

namespace ClientGuard {
namespace {

std::string ReadMachineGuid() {
    char value[128] = {};
    DWORD bytes = sizeof value;
    // The client is 32-bit; the value only exists in the 64-bit registry view.
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Cryptography", "MachineGuid",
                     RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, value, &bytes) != ERROR_SUCCESS) return {};
    return value;
}

DeviceIdWire::SmbiosValues ReadFirmware() {
    constexpr DWORD provider = 0x52534D42; // 'RSMB'
    const UINT needed = GetSystemFirmwareTable(provider, 0, nullptr, 0);
    if (needed <= 8 || needed > (1u << 20)) return {};
    std::vector<std::uint8_t> raw(needed);
    if (GetSystemFirmwareTable(provider, 0, raw.data(), needed) != needed) return {};
    // RawSMBIOSData: 4 bytes of version fields, a DWORD table length, then the table.
    std::uint32_t length = 0;
    std::memcpy(&length, raw.data() + 4, 4);
    if (length > needed - 8) return {};
    return DeviceIdWire::ReadSmbios(raw.data() + 8, length);
}

std::string ReadSystemDriveSerial() {
    wchar_t windows[MAX_PATH] = {};
    const UINT got = GetSystemWindowsDirectoryW(windows, MAX_PATH);
    if (!got || got >= MAX_PATH || windows[1] != L':') return {};
    const wchar_t volume[] = {L'\\', L'\\', L'.', L'\\', windows[0], L':', 0};
    // Zero access rights: enough for a property query, and allowed for a normal user.
    HANDLE drive = CreateFileW(volume, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (drive == INVALID_HANDLE_VALUE) return {};
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceProperty;
    query.QueryType = PropertyStandardQuery;
    std::uint8_t buffer[1024] = {};
    DWORD bytes = 0;
    const BOOL ok = DeviceIoControl(drive, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof query, buffer, sizeof buffer,
                                    &bytes, nullptr);
    CloseHandle(drive);
    if (!ok || bytes < sizeof(STORAGE_DEVICE_DESCRIPTOR)) return {};
    STORAGE_DEVICE_DESCRIPTOR descriptor{};
    std::memcpy(&descriptor, buffer, sizeof descriptor);
    const DWORD offset = descriptor.SerialNumberOffset;
    if (!offset || offset >= bytes) return {};
    const char* text = reinterpret_cast<const char*>(buffer) + offset;
    return std::string(text, strnlen(text, bytes - offset));
}

void Store(DeviceIdWire::Device& device, DeviceIdWire::Kind kind, const std::string& raw) {
    const std::vector<std::uint8_t> input = DeviceIdWire::HashInput(kind, raw);
    std::uint8_t digest[NovaChannel::HashBytes] = {};
    if (input.empty() || !NovaChannel::Crypto::Sha256(input.data(), input.size(), digest)) return;
    std::memcpy(device.hash[kind - 1].data(), digest, DeviceIdWire::HashBytes);
}

} // namespace

const DeviceIdWire::Device& LocalDevice() {
    static DeviceIdWire::Device device;
    static std::once_flag once;
    std::call_once(once, [] {
        Store(device, DeviceIdWire::MachineGuid, ReadMachineGuid());
        const DeviceIdWire::SmbiosValues firmware = ReadFirmware();
        Store(device, DeviceIdWire::SystemUuid, firmware.systemUuid);
        Store(device, DeviceIdWire::BoardSerial, firmware.boardSerial);
        Store(device, DeviceIdWire::DriveSerial, ReadSystemDriveSerial());
    });
    return device;
}

} // namespace ClientGuard
