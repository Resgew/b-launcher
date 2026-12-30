#include "app/system/Elevation.h"

#include <cstring>

namespace Elevation {

    std::wstring quoteCommandArg(const std::wstring& arg) {
        if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
            return arg;
        }
        std::wstring quoted;
        quoted.push_back(L'"');
        size_t backslashes = 0;
        for (wchar_t ch : arg) {
            if (ch == L'\\') {
                backslashes++;
            } else if (ch == L'"') {
                quoted.append(backslashes * 2 + 1, L'\\');
                quoted.push_back(L'"');
                backslashes = 0;
            } else {
                if (backslashes > 0) {
                    quoted.append(backslashes, L'\\');
                    backslashes = 0;
                }
                quoted.push_back(ch);
            }
        }
        if (backslashes > 0) {
            quoted.append(backslashes * 2, L'\\');
        }
        quoted.push_back(L'"');
        return quoted;
    }

    bool hasGuardArgument(const std::vector<std::wstring>& args) {
        for (const std::wstring& arg : args) {
            if (arg == GUARD_FLAG) {
                return true;
            }
        }
        return false;
    }

    std::wstring buildRelaunchParameters(const std::vector<std::wstring>& args) {
        std::wstring params;
        for (const std::wstring& arg : args) {
            if (arg == GUARD_FLAG || arg.rfind(WAIT_FOR_PREFIX, 0) == 0) {
                continue;
            }
            if (!params.empty()) {
                params.push_back(L' ');
            }
            params += quoteCommandArg(arg);
        }
        if (!params.empty()) {
            params.push_back(L' ');
        }
        params += GUARD_FLAG;
        return params;
    }

    std::wstring buildElevatedRestartParameters(unsigned long pid) {
        if (pid == 0) {
            return GUARD_FLAG;
        }
        return std::wstring(WAIT_FOR_PREFIX) + std::to_wstring(pid) + L" " + GUARD_FLAG;
    }

    bool shouldAttemptElevation(bool autoElevate, bool isElevated, const std::vector<std::wstring>& args) {
        return autoElevate && !isElevated && !hasGuardArgument(args);
    }
}
