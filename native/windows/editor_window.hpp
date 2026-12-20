#pragma once
#include <windows.h>
#include <filesystem>

namespace studio_ui {
inline constexpr UINT apply_band_count=WM_APP+73;
int run_editor(HINSTANCE instance,int show,const std::filesystem::path& session_path,bool background_services=true,bool native_lab=false,bool login_start=false);
}
