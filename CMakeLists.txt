cmake_minimum_required(VERSION 3.21)
project(Wavora LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
include(FetchContent)
FetchContent_Declare(wv2 URL https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/1.0.2903.40
  DOWNLOAD_NAME wv2.zip)
FetchContent_MakeAvailable(wv2)
add_executable(Wavora WIN32 src/main.cpp src/app.manifest src/app.rc)
target_include_directories(Wavora PRIVATE ${wv2_SOURCE_DIR}/build/native/include)
target_link_libraries(Wavora PRIVATE ${wv2_SOURCE_DIR}/build/native/x64/WebView2LoaderStatic.lib
  ole32 uuid shell32 user32 advapi32 dwmapi version gdi32 wtsapi32)
foreach(d ui wallpapers)
  # runs on every build, so newly added wallpapers are always copied
  add_custom_target(copy_${d} ALL COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/${d} $<TARGET_FILE_DIR:Wavora>/${d})
  add_dependencies(copy_${d} Wavora)
endforeach()