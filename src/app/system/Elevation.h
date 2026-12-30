#pragma once

#include <string>
#include <vector>

namespace Elevation {

    inline constexpr const wchar_t* GUARD_FLAG = L"--elevated-launch";
    inline constexpr const wchar_t* WAIT_FOR_PREFIX = L"--wait-for=";

    std::wstring quoteCommandArg(const std::wstring& arg);
    bool hasGuardArgument(const std::vector<std::wstring>& args);
    std::wstring buildRelaunchParameters(const std::vector<std::wstring>& args);
    std::wstring buildElevatedRestartParameters(unsigned long pid);
    bool shouldAttemptElevation(bool autoElevate, bool isElevated, const std::vector<std::wstring>& args);
}
