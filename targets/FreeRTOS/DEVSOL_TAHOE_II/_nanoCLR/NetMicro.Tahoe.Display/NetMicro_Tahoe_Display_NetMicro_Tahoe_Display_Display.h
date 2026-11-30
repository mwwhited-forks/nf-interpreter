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

#ifndef NETMICRO_TAHOE_DISPLAY_NETMICRO_TAHOE_DISPLAY_NETMICRO_TAHOE_DISPLAY_DISPLAY_H
#define NETMICRO_TAHOE_DISPLAY_NETMICRO_TAHOE_DISPLAY_NETMICRO_TAHOE_DISPLAY_DISPLAY_H

namespace NetMicro_Tahoe_Display
{
    namespace NetMicro_Tahoe_Display
    {
        struct Display
        {
            // Helper Functions to access fields of managed object
            // Declaration of stubs. These functions are implemented by Interop code developers

            static void Fill( signed int x, signed int y, signed int w, signed int h, uint16_t color, HRESULT &hr );

            static void DrawRect( signed int x, signed int y, signed int w, signed int h, uint16_t color, HRESULT &hr );

            static signed int DrawText( signed int x, signed int y, const char* text, uint16_t color, HRESULT &hr );

            static void Present(  HRESULT &hr );

            static void SetBacklight( bool on, HRESULT &hr );

        };
    }
}

#endif // NETMICRO_TAHOE_DISPLAY_NETMICRO_TAHOE_DISPLAY_NETMICRO_TAHOE_DISPLAY_DISPLAY_H
