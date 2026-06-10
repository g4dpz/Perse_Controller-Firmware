#ifndef LV_TICK_CONFIG_H
#define LV_TICK_CONFIG_H

// LVGL tick expression for MissionCtrl builds
// Defined here to avoid shell escaping issues with parentheses in compiler flags
#ifdef CTRL_TYPE_MISSIONCTRL
#include "esp_timer.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (esp_timer_get_time()/1000LL)
#endif

#endif // LV_TICK_CONFIG_H
