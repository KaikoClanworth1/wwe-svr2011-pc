// The caller's saved register for a hook (caller_nv.h), for a PC / Android build whose recompiled functions keep
// r14-r31 as locals (CMake option SVR2011_NV_LOCALS; the code generated with the *_as_local options and
// switch/svr2011_codegen.toml's entries). The Switch has its own copy in switch/nx_fast.cpp.
#if defined(SVR2011_NV_LOCALS) && !defined(__SWITCH__)

#include <cstdint>

#include <rex/ppc/context.h>

#include "caller_nv.h"

namespace svr2011 {
thread_local uint32_t t_caller_nv = 0;
}
void NxCallerNv(PPCRegister& r) { svr2011::t_caller_nv = r.u32; }

#endif
