#pragma once
#include <windows.h>
namespace studio_ui {
void show_app_mixer(HWND owner,bool monitor_sessions);
void mixer_theme_changed();
bool mixer_message(MSG& msg);
}
