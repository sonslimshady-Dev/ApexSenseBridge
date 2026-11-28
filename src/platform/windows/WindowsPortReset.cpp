#include "platform/PortReset.h"

#include <windows.h>
#include <initguid.h>
#include <cfgmgr32.h>
#include <devpkey.h>

#include <cstdint>
#include <optional>
#include <thread>

namespace asb::platform {
namespace {

constexpr const wchar_t* kTaskName = L"ApexSenseBridge Port Reset";

bool runSchtasks(const std::wstring& arguments, std::string& error) {
    wchar_t system[MAX_PATH]{};
    const UINT length = GetSystemDirectoryW(system, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        error = "Could not locate the Windows system directory.";
        return false;
    }
    const std::wstring executable = std::wstring(system) + L"\\schtasks.exe";
    std::wstring command = L"\"" + executable + L"\" " + arguments;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        error = "Could not start schtasks.exe (" + std::to_string(GetLastError()) + ").";
        return false;
    }
    DWORD exitCode = 1;
    const bool finished =
        WaitForSingleObject(process.hProcess, 5000) == WAIT_OBJECT_0 &&
        GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (!finished || exitCode != 0) {
        error = "schtasks.exe failed (exit " + std::to_string(exitCode) + ").";
        return false;
    }
    return true;
}

// Time of the device's latest arrival, or nothing while it is not present.
std::optional<std::uint64_t> arrivalTime(const std::wstring& instanceId) {
    DEVINST node = 0;
    std::wstring id = instanceId;
    if (CM_Locate_DevNodeW(&node, id.data(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) {
        return std::nullopt;
    }
    DEVPROPTYPE type = 0;
    FILETIME arrived{};
    ULONG size = sizeof(arrived);
    if (CM_Get_DevNode_PropertyW(node, &DEVPKEY_Device_LastArrivalDate, &type,
                                 reinterpret_cast<PBYTE>(&arrived), &size, 0) != CR_SUCCESS ||
        type != DEVPROP_TYPE_FILETIME) {
        return std::nullopt;
    }
    return (static_cast<std::uint64_t>(arrived.dwHighDateTime) << 32) |
           arrived.dwLowDateTime;
}

} // namespace

bool portResetHelperInstalled() {
    std::string ignored;
    return runSchtasks(std::wstring(L"/query /tn \"") + kTaskName + L"\"", ignored);
}

bool requestControllerPortReset(std::string& error) {
    return runSchtasks(std::wstring(L"/run /tn \"") + kTaskName + L"\"", error);
}

bool resetControllerPort(const std::wstring& instanceId,
                         std::chrono::milliseconds timeout,
                         const std::function<bool()>& stopRequested,
                         std::string& error) {
    const auto before = arrivalTime(instanceId);
    if (!before) {
        error = "The controller is not present; its USB port was not reset.";
        return false;
    }
    if (!requestControllerPortReset(error)) return false;
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (stopRequested && stopRequested()) {
            error = "Stopped while waiting for the controller to reconnect.";
            return false;
        }
        const auto now = arrivalTime(instanceId);
        if (now && *now != *before) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    error = "The controller did not reconnect after the USB port reset request.";
    return false;
}

} // namespace asb::platform
