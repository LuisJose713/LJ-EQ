#pragma once
#include "profile_dialog.hpp"
#include <ljeq/autoeq.hpp>
#include <commdlg.h>

namespace studio_ui {
inline bool read_autoeq_bytes(const std::filesystem::path& path,std::string& raw){
    return read_bounded_bytes<ljeq::autoeq_max_bytes>(path,raw);
}
inline bool import_autoeq(HWND owner,unsigned rate,ljeq_settings_v1& out){
    using ljeq::CalibrationError;
    constexpr auto title=L"Importar AutoEQ";
    try{
        std::vector<wchar_t> path(32768);
        OPENFILENAMEW file{};file.lStructSize=sizeof(file);file.hwndOwner=owner;
        file.lpstrTitle=title;file.lpstrFilter=L"AutoEQ · ParametricEQ o GraphicEQ\0*.txt;*.eqapo\0\0";
        file.lpstrFile=path.data();file.nMaxFile=static_cast<DWORD>(path.size());
        file.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_NODEREFERENCELINKS;
        if(!GetOpenFileNameW(&file))return false;
        const std::filesystem::path selected(path.data());
        const auto type=GetDriveTypeW(selected.root_path().c_str());
        std::string bytes;
        if((type!=DRIVE_FIXED&&type!=DRIVE_REMOVABLE&&type!=DRIVE_RAMDISK)||
           !read_autoeq_bytes(selected,bytes)){
            message(owner,title,L"Elige un archivo de texto local de AutoEQ. No se pudo leer el archivo o supera el tamaño admitido.");
            return false;
        }
        ljeq::AutoEqCurve profile{};
        const auto status=ljeq::import_autoeq_curve(bytes,rate,profile);
        if(status.error!=CalibrationError::ok){
            std::wstring detail=status.line?L"Línea "+std::to_wstring(status.line)+L". ":L"";
            if(status.error==CalibrationError::headroom)detail+=L"La curva necesita más atenuación de la disponible.";
            else if(status.error==CalibrationError::fit)detail+=L"El ajuste a 31 bandas se desvía más de 3 dB de la curva solicitada.";
            else detail+=L"Formato o parámetros incompatibles. Usa filtros PK, LSC o HSC con Q, o una curva GraphicEQ entre 20 y 20 000 Hz.";
            message(owner,title,(detail+L"\r\nLa curva actual se conserva.").c_str());return false;
        }
        const auto& s=profile.settings;
        wchar_t row[180]{};
        std::wstring body=selected.filename().wstring()+L"\r\n";
        if(profile.graphic){
            swprintf_s(row,L"%u puntos GraphicEQ ajustados a 31 bandas. Desviación máxima estimada de la forma de la curva %.2f dB.\r\n",
                       profile.source_count,profile.error_db);
        }else swprintf_s(row,L"%u filtros paramétricos. Las bandas adicionales son neutras.\r\n",profile.source_count);
        body+=row;
        swprintf_s(row,L"Preamp final %+.1f dB con margen estimado.\r\n",s.preamp_db);
        body+=row;
        body+=L"Se reemplazan la curva y el preamp del modo. Se conservan los ajustes estéreo. Baja el volumen antes de aplicar. Puedes deshacer con Ctrl+Z.\r\n";
        for(unsigned i=0;i<s.count;++i){
            const auto& b=s.bands[i];if(!b.gain_db&&b.enabled)continue;
            const auto type_name=b.kind==LJEQ_LOW?L"LSC":b.kind==LJEQ_HIGH?L"HSC":L"PK";
            swprintf_s(row,L"\r\n%ls  %.1f Hz  %+.2f dB  %ls %.3f%ls",type_name,b.hz,b.gain_db,
                b.kind==LJEQ_BELL?L"Q":L"S",b.kind==LJEQ_BELL?b.q:b.slope,b.enabled?L"":L" · inactivo");
            body+=row;
        }
        if(message(owner,title,body.c_str(),L"Aplicar",L"Cancelar",true)!=IDYES)return false;
        out=s;return true;
    }catch(...){
        message(owner,title,L"No se pudo importar el perfil. Se conserva la curva actual.");return false;
    }
}
}
