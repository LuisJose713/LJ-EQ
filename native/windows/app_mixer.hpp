#pragma once
#include <windows.h>
#include <vector>
#include <ljeq/session_mixer.hpp>
namespace studio_ui {
// Volume of each application that is playing: a panel drawn like the design,
// opened beside the Mezclador button. Nothing else in the window moves.
// `anchor` is the screen point of its top-left corner, `scale` the pixels per
// design unit and `button` the control that toggles it (may be null).
void toggle_app_mixer(HWND owner,bool monitor_sessions,POINT anchor,double scale,HWND button);
void close_app_mixer();
HWND app_mixer_window();
void mixer_theme_changed();
// Offline tests and previews only: ignored while real sessions are monitored.
void mixer_show_rows(std::vector<ljeq::mixer::Row> rows);
std::vector<ljeq::mixer::Row> mixer_rows();
// Client rectangle of a row's volume track or mute button, empty if hidden.
RECT mixer_control_rect(unsigned row,bool mute);
}
