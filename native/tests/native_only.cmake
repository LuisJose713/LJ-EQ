# The fallback may write only a profile for an existing installation.
# Never distribute, enroll, download or install external audio components.
get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
foreach(path IN ITEMS "../Crear-native-installer.cmd" CMakeLists.txt windows/editor_preview.cpp
                      windows/live_route.hpp windows/studio_resources.rc windows/build_version.hpp.in
                      windows/install-apo-package.ps1 windows/apo_link.hpp windows/default_output.hpp windows/linked_output.hpp)
  file(READ "${root}/${path}" body)
  string(TOLOWER "${body}" lower)
  if(lower MATCHES "install-external-apo|install-vb-cable|installer_offer_|apo_device_enroll|auto_device_enroll|external_helper_sha|dependency_install|output_handoff|room_dialog|route_dialog[.]hpp|cable_playback[.]hpp|vb-cable|vstplugin|deviceselector[.]exe|configurator[.]exe|equalizerapo[.]msi")
    message(FATAL_ERROR "External installer or cable route in ${path}: ${CMAKE_MATCH_0}")
  endif()
  if((path MATCHES "[.]cmd$|[.]ps1$|CMakeLists[.]txt$") AND
      lower MATCHES "install[^\n]*equalizer[ ]?apo|equalizerapo[.]dll")
    message(FATAL_ERROR "Packaging a third-party engine in ${path}")
  endif()
  if(path MATCHES "apo_link[.]hpp$|default_output[.]hpp$|linked_output[.]hpp$" AND
      lower MATCHES "regsetvalue|regcreatekey|shellexecute|createprocess|urldownload|winhttp|pnputil")
    message(FATAL_ERROR "Unexpected system mutation in ${path}")
  endif()
endforeach()
file(READ "${root}/../Crear-native-installer.cmd" setup)
string(FIND "${setup}" "ljeq_apo_preflight.exe\" --lab-ready --summary" probe)
string(FIND "${setup}" "Start-Process -FilePath" launch)
if(probe LESS 0 OR NOT launch GREATER probe)
  message(FATAL_ERROR "Expected native preflight before automatic elevation")
endif()
file(READ "${root}/windows/editor_preview.cpp" editor)
foreach(required "native_trial_ready" "verify_native_lab_endpoint" "native_trial_possible()" "native_route->submit(" "a.linked.submit(" "a.linked.prepare_native()")
  string(FIND "${editor}" "${required}" position)
  if(position LESS 0)
    message(FATAL_ERROR "Missing native route contract: ${required}")
  endif()
endforeach()
