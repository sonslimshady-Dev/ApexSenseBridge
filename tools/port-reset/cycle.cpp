// Prototype: ask the parent USB hub to re-enumerate the port of the Flydigi APEX
// (the software equivalent of unplugging and replugging its receiver).
// Without --cycle it only reports what it found and touches nothing.
#include <windows.h>
#include <initguid.h>
#include <setupapi.h>
#include <cfgmgr32.h>
#include <usbiodef.h>
#include <usbioctl.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

int wmain(int argc, wchar_t** argv) {
    const bool cycle = argc > 1 && std::wstring(argv[1]) == L"--cycle";
    // Composite parent only: interface nodes carry "&MI_" before the backslash.
    const wchar_t* prefix = L"USB\\VID_37D7&PID_2502\\";

    HDEVINFO set = SetupDiGetClassDevsW(nullptr, L"USB", nullptr,
                                        DIGCF_ALLCLASSES | DIGCF_PRESENT);
    if (set == INVALID_HANDLE_VALUE) {
        std::wprintf(L"Device enumeration failed: %lu\n", GetLastError());
        return 1;
    }
    std::vector<DEVINST> matches;
    for (DWORD i = 0;; ++i) {
        SP_DEVINFO_DATA info{sizeof(info)};
        if (!SetupDiEnumDeviceInfo(set, i, &info)) break;
        wchar_t id[MAX_DEVICE_ID_LEN]{};
        if (CM_Get_Device_IDW(info.DevInst, id, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS) continue;
        if (_wcsnicmp(id, prefix, wcslen(prefix)) == 0) {
            std::wprintf(L"Device : %ls\n", id);
            matches.push_back(info.DevInst);
        }
    }
    SetupDiDestroyDeviceInfoList(set);
    if (matches.size() != 1) {
        std::wprintf(L"Expected exactly one APEX receiver, found %zu.\n", matches.size());
        return 2;
    }

    ULONG port = 0;
    ULONG size = sizeof(port);
    if (CM_Get_DevNode_Registry_PropertyW(matches[0], CM_DRP_ADDRESS, nullptr, &port,
                                          &size, 0) != CR_SUCCESS || port == 0) {
        std::wprintf(L"Could not read the port number.\n");
        return 3;
    }
    DEVINST parent = 0;
    wchar_t hubId[MAX_DEVICE_ID_LEN]{};
    if (CM_Get_Parent(&parent, matches[0], 0) != CR_SUCCESS ||
        CM_Get_Device_IDW(parent, hubId, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS) {
        std::wprintf(L"Could not find the parent hub.\n");
        return 3;
    }
    GUID hubGuid = GUID_DEVINTERFACE_USB_HUB;
    wchar_t paths[2048]{};
    if (CM_Get_Device_Interface_ListW(&hubGuid, hubId, paths, 2048,
                                      CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS ||
        paths[0] == L'\0') {
        std::wprintf(L"Parent %ls exposes no hub interface.\n", hubId);
        return 3;
    }
    std::wprintf(L"Hub    : %ls\nPort   : %lu\n", hubId, port);
    if (!cycle) {
        std::wprintf(L"Dry run. Pass --cycle to re-enumerate this port.\n");
        return 0;
    }

    HANDLE hub = CreateFileW(paths, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, 0, nullptr);
    if (hub == INVALID_HANDLE_VALUE) {
        std::wprintf(L"Opening the hub failed: %lu\n", GetLastError());
        return 4;
    }
    USB_CYCLE_PORT_PARAMS params{};
    params.ConnectionIndex = port;
    DWORD returned = 0;
    const BOOL ok = DeviceIoControl(hub, IOCTL_USB_HUB_CYCLE_PORT, &params, sizeof(params),
                                    &params, sizeof(params), &returned, nullptr);
    const DWORD code = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(hub);
    std::wprintf(L"Cycle  : %ls (error %lu, status %lu)\n", ok ? L"OK" : L"FAILED", code,
                 params.StatusReturned);
    return ok ? 0 : 5;
}
