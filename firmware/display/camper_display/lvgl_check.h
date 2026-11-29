#pragma once
// The display is built and tested against lvgl 9.2.2. Newer lvgl releases changed the API
// (e.g. lv_text_get_width), the build then fails with unclear errors. Arduino IDE: in the library
// manager pick version 9.2.2 for "lvgl" (not the newest) and do not update it later.
#include <lvgl.h>

#define VN_STR2(x) #x
#define VN_STR(x) VN_STR2(x)

#if !defined(LVGL_VERSION_MAJOR) || LVGL_VERSION_MAJOR != 9 || LVGL_VERSION_MINOR != 2
#pragma message("Installed lvgl: " VN_STR(LVGL_VERSION_MAJOR) "." VN_STR(LVGL_VERSION_MINOR) "." VN_STR(LVGL_VERSION_PATCH))
#error "lvgl 9.2.2 needed (Library Manager: lvgl, version 9.2.2). Installed is another version, see the message above."
#endif
