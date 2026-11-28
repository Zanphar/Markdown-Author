cmake_minimum_required(VERSION 3.16)
project(MarkdownAuthor VERSION 1.0.0 LANGUAGES CXX)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  # The Cocoa backend uses APIs that are current from macOS 11 onwards.
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(MA_SOURCES
  src/main.cpp
  src/app.cpp
  src/ui_render.cpp
  src/preview_render.cpp
  src/font.cpp
  src/markdown.cpp
  src/image.cpp
  src/file_watch.cpp
  src/settings.cpp
)

add_executable(Markdown-Author ${MA_SOURCES})
target_include_directories(Markdown-Author PRIVATE src)

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9)
  # std::filesystem lives in a separate library before GCC 9.
  target_link_libraries(Markdown-Author PRIVATE stdc++fs)
endif()

if(MSVC)
  target_compile_options(Markdown-Author PRIVATE /W4 /permissive- /utf-8 /EHsc)
else()
  target_compile_options(Markdown-Author PRIVATE -Wall -Wextra
    -Wno-unused-parameter -Wno-missing-field-initializers)
endif()

if(WIN32)
  target_sources(Markdown-Author PRIVATE src/platform_win32.cpp)
  target_link_libraries(Markdown-Author PRIVATE user32 gdi32 comdlg32 shell32 advapi32)
  if(MINGW)
    # A single self-contained executable: no libstdc++/libgcc/winpthread DLLs.
    target_link_options(Markdown-Author PRIVATE
      -static -static-libgcc -static-libstdc++)
  endif()
  set_target_properties(Markdown-Author PROPERTIES WIN32_EXECUTABLE TRUE)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/res/app.rc.in")
    enable_language(RC)
    set(MA_RES "${CMAKE_CURRENT_SOURCE_DIR}/res")
    string(REPLACE "\\" "/" MA_RES "${MA_RES}")
    configure_file(res/app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)
    target_sources(Markdown-Author PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
  endif()
elseif(APPLE)
  enable_language(OBJCXX)
  target_sources(Markdown-Author PRIVATE src/platform_mac.mm)
  set_source_files_properties(src/platform_mac.mm PROPERTIES
    COMPILE_OPTIONS "-fobjc-arc")
  # CoreServices provides the LaunchServices calls behind --register/--status.
  target_link_libraries(Markdown-Author PRIVATE
    "-framework Cocoa" "-framework QuartzCore" "-framework CoreGraphics"
    "-framework CoreServices")
  # builder.sh generates res/app.icns from res/Markdown-Author.png; include it
  # whenever it is present so a plain cmake build also gets the icon.
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/res/app.icns")
    set_source_files_properties(res/app.icns PROPERTIES
      MACOSX_PACKAGE_LOCATION Resources)
    target_sources(Markdown-Author PRIVATE res/app.icns)
  endif()
  set_target_properties(Markdown-Author PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/res/Info.plist"
    MACOSX_BUNDLE_BUNDLE_NAME "Markdown Author"
    MACOSX_BUNDLE_GUI_IDENTIFIER "app.markdownauthor.editor"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
else()
  find_package(X11 REQUIRED)
  find_package(Threads REQUIRED)
  target_sources(Markdown-Author PRIVATE src/platform_x11.cpp)
  target_link_libraries(Markdown-Author PRIVATE X11 Threads::Threads)
  target_compile_definitions(Markdown-Author PRIVATE _POSIX_C_SOURCE=200809L)
  # Extended ACLs are copied on save when libacl is available; mode bits are
  # preserved either way, so this stays optional rather than required.
  find_library(MA_ACL_LIBRARY acl)
  if(MA_ACL_LIBRARY)
    target_link_libraries(Markdown-Author PRIVATE ${MA_ACL_LIBRARY})
    target_compile_definitions(Markdown-Author PRIVATE MA_HAVE_LIBACL=1)
  endif()
endif()

if(UNIX AND NOT APPLE)
  install(FILES res/Markdown-Author.desktop
          DESTINATION share/applications)
  install(FILES res/Markdown-Author.png
          DESTINATION share/icons/hicolor/256x256/apps
          RENAME Markdown-Author.png)
endif()

install(TARGETS Markdown-Author RUNTIME DESTINATION bin
        BUNDLE DESTINATION . FRAMEWORK DESTINATION .)
