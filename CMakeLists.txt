cmake_minimum_required(VERSION 3.24)
project(Hop VERSION 1.2.0 LANGUAGES CXX RC)
if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "Windows et MSVC sont requis")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
configure_file(src/resources/hop.rc.in generated/hop.rc @ONLY)
set(CORE src/core/util.cpp src/core/search.cpp src/core/catalog.cpp src/core/usage.cpp src/core/scan.cpp src/core/settings.cpp)
add_executable(Hop WIN32
  src/main.cpp
  ${CORE}
  src/ui/window.cpp
  src/ui/render.cpp
  src/ui/tray.cpp
  src/ui/workers.cpp
  src/ui/settings_window.cpp
  src/ui/update.cpp
  "${CMAKE_CURRENT_BINARY_DIR}/generated/hop.rc"
  app.manifest
)
add_executable(HopTests tests/tests.cpp ${CORE})
foreach(t Hop HopTests)
  target_compile_features(${t} PRIVATE cxx_std_20)
  target_include_directories(${t} PRIVATE src)
  target_compile_definitions(${t} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00
    HOP_VERSION=L"${PROJECT_VERSION}")
  target_compile_options(${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/EHsc;/utf-8;/MP;/sdl;/guard:cf>
    $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:Release>>:/O2;/GL>)
  # Protections : CFG, pile matérielle (CET), et DLL liées cherchées dans System32 seulement.
  target_link_options(${t} PRIVATE $<$<CONFIG:Release>:/LTCG> /guard:cf /CETCOMPAT /DEPENDENTLOADFLAG:0x800)
  target_link_libraries(${t} PRIVATE d2d1 dwrite ole32 shell32 user32 gdi32
    dwmapi advapi32 shcore comctl32 normaliz uuid powrprof propsys)
endforeach()
target_link_options(Hop PRIVATE /MANIFEST:EMBED /MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/app.manifest
  /DELAYLOAD:winhttp.dll /DELAYLOAD:bcrypt.dll)
target_link_libraries(Hop PRIVATE delayimp)
