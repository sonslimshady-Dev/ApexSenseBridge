#pragma once

#include <chrono>
#include <functional>
#include <string>

namespace asb::platform {

// Re-enumerating the receiver's USB port is the only way to take the physical
// controller away from processes (Steam, a running game) that opened it before
// HidHide hid it. The IOCTL needs elevation, so it is delegated to a scheduled
// task that an administrator installs once. Without that task the bridge keeps
// its stock behaviour.
[[nodiscard]] bool portResetHelperInstalled();

// Asks the helper to cycle the port and waits until Windows reports that the
// given device instance has arrived again.
bool resetControllerPort(const std::wstring& instanceId,
                         std::chrono::milliseconds timeout,
                         const std::function<bool()>& stopRequested,
                         std::string& error);

// Fire-and-forget variant used once the controller is visible again, so that
// applications rediscover it.
bool requestControllerPortReset(std::string& error);

} // namespace asb::platform
