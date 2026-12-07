#pragma once
#include <windows.h>
#include <filesystem>

namespace studio_ui {
int run_editor(HINSTANCE instance,int show,const std::filesystem::path& session_path,bool background_services=true,bool native_lab=false,bool login_start=false);
}
