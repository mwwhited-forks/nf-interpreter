//
// Copyright (c) .NET Foundation and Contributors
// See LICENSE file in the project root for full license information.
//
#include <nanoHAL.h>
#include <nanoCLR_Interop.h>
#include <nanoCLR_Runtime.h>
#include <nanoCLR_Checks.h>
#include <nf_rt_native.h>

// The i.MXS RTC is not wired up yet: report failure to the managed caller.
HRESULT Library_nf_rt_native_nanoFramework_Runtime_Native_Rtc::
    Native_RTC_SetSystemTime___STATIC__BOOLEAN__I4__U1__U1__U1__U1__U1__U1(CLR_RT_StackFrame &stack)
{
    NANOCLR_HEADER();
    {
        stack.SetResult_Boolean(false);
    }
    NANOCLR_NOCLEANUP_NOLABEL();
}
