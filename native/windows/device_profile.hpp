#pragma once
#include "profile_dialog.hpp"
#include <ljeq/system_profile.hpp>

namespace studio_ui {
// Use the exact endpoint GUID, not its mutable friendly name. Keep these
// explicitly saved profiles separate from the shared autosave and manual files.
inline std::filesystem::path device_profile_path(const std::filesystem::path& session,std::string_view guid){
    if(session.empty()||session.parent_path().empty()||!ljeq::endpoint_guid(guid))return {};
    std::wstring filename=L"DeviceProfile-";
    for(char ch:guid)filename+=static_cast<wchar_t>(ch>='A'&&ch<='F'?ch-'A'+'a':ch);
    filename+=L".ljeq";
    return session.parent_path()/filename;
}
}
