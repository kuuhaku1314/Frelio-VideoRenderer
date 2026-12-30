#pragma once
#include "SurfaceOptions.h"

namespace frelio {
// Private to MPCVR. The AX continues to use the original ISample and IFrame.
struct __declspec(uuid("3e7d80e0-20ab-4602-ac55-3e007462980c")) IPulse : IUnknown {
    virtual void STDMETHODCALLTYPE Notify(int stage) noexcept = 0;
    virtual bool STDMETHODCALLTYPE Begin(int frameUs, int refreshUs) noexcept = 0;
};
using TimingFn = int (__stdcall *)(INT64, int, int) noexcept;
using PulseFn = int (__stdcall *)(INT64, int) noexcept;
inline bool pulseEnabled() {
    static const bool value = enabled(L"FRELIO_MPC_PULSE");
    return value;
}
} // namespace frelio
