# Run the actual post-package decision in cmd.exe. Substitute only the
# external commands, so tests never request elevation, open Setup or touch PnP.
cmake_minimum_required(VERSION 3.20)
file(READ "${CMAKE_CURRENT_LIST_DIR}/../../Crear-native-installer.cmd" script)
# The non-packaging entry point must bypass all of the normal build setup.
string(FIND "${script}" "if /i \"%~1\"==\"--verify-only\" goto :verify_only" dispatch)
string(FIND "${script}" "call :ensure_nsis" nsis)
string(FIND "${script}" "\n:verify_only" verify)
if(dispatch LESS 0 OR dispatch GREATER nsis OR verify LESS 0)
  message(FATAL_ERROR "Missing isolated verify-only path")
endif()
string(SUBSTRING "${script}" ${verify} -1 qa)
if(NOT qa MATCHES "ljeq_regression_tests" OR NOT qa MATCHES "ctest --test-dir" OR
   qa MATCHES "\n(cpack|start |call |powershell|.*ljeq_editor_preview|.*INSTALLER_CANDIDATE=ON)")
  message(FATAL_ERROR "Verification must only build and run the tests")
endif()
string(FIND "${script}" "if defined LJEQ_BUILD_ONLY (" begin)
string(FIND "${script}" "\n:ensure_nsis" end)
if(begin LESS 0 OR NOT end GREATER begin)
  message(FATAL_ERROR "Missing post-package setup flow")
endif()
math(EXPR length "${end}-${begin}")
string(SUBSTRING "${script}" ${begin} ${length} flow)
foreach(command IN ITEMS "install-apo-package.ps1" "ljeq_apo_preflight.exe" "Start-Process -FilePath")
  if(command STREQUAL "install-apo-package.ps1")
    set(stub "echo EXPECT_USB\ncall :result %2")
  elseif(command STREQUAL "ljeq_apo_preflight.exe")
    set(stub "echo EXPECT_PROBE\ncall :result %3")
  else()
    set(stub "echo EXPECT_SETUP\ncall :result %4")
  endif()
  string(REGEX MATCH "\n\"[^\n]*${command}[^\n]*" matches "${flow}")
  if(NOT matches)
    message(FATAL_ERROR "Expected one call to ${command}")
  endif()
  string(REPLACE "${matches}" "\n${stub}" flow "${flow}")
endforeach()
if(flow MATCHES "[.](exe|ps1)|Start-Process")
  message(FATAL_ERROR "Unexpected command in setup test")
endif()
if(NOT CMAKE_HOST_WIN32)
  return()
endif()
set(test "@echo off
setlocal DisableDelayedExpansion
set \"LJEQ_BUILD_ONLY=\"
set \"LJEQ_APO_USB=\"
if \"%1\"==\"build\" set \"LJEQ_BUILD_ONLY=1\"
if \"%1\"==\"usb\" set \"LJEQ_APO_USB=1\"
${flow}
:result
exit /b %1
")
string(RANDOM LENGTH 12 id)
set(filename "studio-launch-${id}.cmd")
file(CONFIGURE OUTPUT "${filename}" CONTENT "${test}" @ONLY NEWLINE_STYLE CRLF)
function(check_launch mode usb audio setup expected markers)
  execute_process(COMMAND "$ENV{ComSpec}" /D /C "${filename}" ${mode} ${usb} ${audio} ${setup}
    RESULT_VARIABLE result OUTPUT_VARIABLE output TIMEOUT 10)
  string(REGEX MATCHALL "EXPECT_[A-Z]+" actual "${output}")
  if(NOT "${result}" STREQUAL "${expected}" OR NOT "${actual}" STREQUAL "${markers}")
    file(REMOVE "${filename}")
    message(FATAL_ERROR "Unexpected setup flow for ${mode} ${usb} ${audio} ${setup} -> ${result}\n${output}")
  endif()
endfunction()
check_launch(build 0 0 0 0 "")
# Including no output (2), missing CAPX (3), device change (5), denied trial (6).
foreach(code IN ITEMS 0 2 3 4 5 6)
  check_launch(normal 0 ${code} 0 0 "EXPECT_PROBE;EXPECT_SETUP")
endforeach()
check_launch(normal 0 3 2 2 "EXPECT_PROBE;EXPECT_SETUP")
check_launch(usb 9 0 0 9 "EXPECT_USB")
check_launch(usb 0 3 0 1 "EXPECT_USB;EXPECT_PROBE")
check_launch(usb 0 0 0 0 "EXPECT_USB;EXPECT_PROBE;EXPECT_SETUP")
file(REMOVE "${filename}")
