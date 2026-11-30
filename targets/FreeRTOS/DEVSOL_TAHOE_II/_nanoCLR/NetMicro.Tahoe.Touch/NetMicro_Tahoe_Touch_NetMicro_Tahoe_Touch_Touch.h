//-----------------------------------------------------------------------------
//
//                   ** WARNING! ** 
//    This file was generated automatically by a tool.
//    Re-running the tool will overwrite this file.
//    You should copy this file to a custom location
//    before adding any customization in the copy to
//    prevent loss of your changes when the tool is
//    re-run.
//
//-----------------------------------------------------------------------------

#ifndef NETMICRO_TAHOE_TOUCH_NETMICRO_TAHOE_TOUCH_NETMICRO_TAHOE_TOUCH_TOUCH_H
#define NETMICRO_TAHOE_TOUCH_NETMICRO_TAHOE_TOUCH_NETMICRO_TAHOE_TOUCH_TOUCH_H

namespace NetMicro_Tahoe_Touch
{
    namespace NetMicro_Tahoe_Touch
    {
        struct Touch
        {
            // Helper Functions to access fields of managed object
            // Declaration of stubs. These functions are implemented by Interop code developers

            static void Initialize(  HRESULT &hr );

            static bool IsPenDown(  HRESULT &hr );

            static bool Sample(  HRESULT &hr );

            static signed int GetRaw( signed int param0, HRESULT &hr );

            static signed int PenDownCount(  HRESULT &hr );

        };
    }
}

#endif // NETMICRO_TAHOE_TOUCH_NETMICRO_TAHOE_TOUCH_NETMICRO_TAHOE_TOUCH_TOUCH_H
