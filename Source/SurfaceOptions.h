#pragma once
#include "SurfaceAbi.h"

namespace frelio {
inline bool enabled(const wchar_t *key) {
    wchar_t value[2]{};
    const auto len = GetEnvironmentVariableW(key, value, 2);
    if (len || GetLastError() != ERROR_ENVVAR_NOT_FOUND) return len == 1 && value[0] == L'1';
    // Only this renderer opts into these paths. Explicit 0 always disables.
    return !wcscmp(key, L"FRELIO_GPU_EARLY") || !wcscmp(key, L"FRELIO_GPU_PRIO") ||
           !wcscmp(key, L"FRELIO_MPC_FLIP") || !wcscmp(key, L"FRELIO_MPC_TIMING") ||
           !wcscmp(key, L"FRELIO_MPC_PRECISE") || !wcscmp(key, L"FRELIO_MPC_PULSE");
}
} // namespace frelio
