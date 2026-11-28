add_executable(causality-browser
    main.c
    appearance/theme.c
    appearance/theme_preferences.c
    browser/address.c
    browser/commands.c
    browser/favicons.c
    browser/passwords.c
    browser/places.c
    browser/session.c
    browser/tabs.c
    browser/window.c
    system/data_path.c
    ui/library.c
    ui/menu.c
    ui/notices.c
    ui/sidebar.c
    ui/site_icon.c
    ui/start_page.c
    ui/toolbar.c
    ui/widgets.c
)

target_link_libraries(causality-browser PRIVATE causality)
target_compile_definitions(causality-browser PRIVATE BROWSER_VERSION="${PROJECT_VERSION}")

if(APPLE)
    set(BROWSER_MAC_SOURCES system/shortcuts_mac.m system/external_url_mac.m
        system/favicon_mac.m
        system/web_platform_mac.m system/credentials_mac.m system/notifications_mac.m)
    target_sources(causality-browser PRIVATE ${BROWSER_MAC_SOURCES})
    set_source_files_properties(${BROWSER_MAC_SOURCES} PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_include_directories(causality-browser SYSTEM PRIVATE "${Vulkan_INCLUDE_DIR}")
    target_link_libraries(causality-browser PRIVATE glfw
        "-framework AppKit"
        "-framework WebKit"
        "-framework CoreFoundation"
        "-framework Foundation"
        "-framework Metal"
        "-framework QuartzCore"
        "-framework CoreGraphics"
        "-framework IOSurface"
        "-framework IOKit"
        "-framework Security"
        "-framework UserNotifications"
    )
elseif(WIN32)
    target_link_libraries(causality-browser PRIVATE advapi32)
    # Causality's public headers otherwise declare DLL imports on Windows.
    target_compile_definitions(causality-browser PRIVATE causality_EXPORTS)
    if(MSVC)
        # Match the CRT used by Causality and the Vulkan SDK's shaderc archive.
        set_property(TARGET causality-browser PROPERTY MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
    endif()
endif()

if(NOT APPLE)
    target_sources(causality-browser PRIVATE system/shortcuts_stub.c system/external_url_stub.c
        system/favicon_stub.c
        system/web_platform_stub.c system/credentials_stub.c
        system/notifications_stub.c)
endif()

# A generator expression suppresses the configuration suffix of multi-config generators.
set_target_properties(causality-browser PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "$<1:${PROJECT_SOURCE_DIR}/bin>"
)

if(APPLE)
    # Camera and microphone access, and a stable website data location, require a signed bundle.
    set(BROWSER_CODESIGN_IDENTITY "-" CACHE STRING "Code signing identity; - signs ad hoc")
    set_target_properties(causality-browser PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/system/Info.plist.in"
    )
    add_custom_command(TARGET causality-browser POST_BUILD
        COMMAND codesign --force --sign "${BROWSER_CODESIGN_IDENTITY}"
                "$<TARGET_BUNDLE_DIR:causality-browser>"
        VERBATIM
    )
endif()
