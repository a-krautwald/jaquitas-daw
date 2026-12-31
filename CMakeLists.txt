cmake_minimum_required(VERSION 3.22)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(Jaquitas VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(JAQUITAS_BUILD_APP "Build the app (needs JUCE)" ON)
set(JUCE_PATH "" CACHE PATH "Existing JUCE checkout. Downloaded when empty.")

# The sound engine depends on neither JUCE nor the interface, so its tests build in seconds.
add_library(engine STATIC src/engine/Beats.cpp src/engine/Drums.cpp src/engine/Engine.cpp src/engine/Project.cpp)
target_include_directories(engine PUBLIC src)
if(MSVC)
    target_compile_options(engine PRIVATE /W4)
else()
    target_compile_options(engine PRIVATE -Wall -Wextra -Wconversion -Wshadow)
endif()

enable_testing()
add_executable(engine_tests tests/engine_tests.cpp)
target_link_libraries(engine_tests PRIVATE engine)
foreach(name kits timing blocks loops bass waves envelope stages pitch extremes tone samples lead chops echo song shapes levels tempos beats stretch clips)
    add_test(NAME engine_${name} COMMAND engine_tests ${name})
endforeach()

if(JAQUITAS_BUILD_APP)
    if(JUCE_PATH)
        add_subdirectory("${JUCE_PATH}" JUCE EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a # 9.0.7. A tag could be moved to other code
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()

    # JUCE and the window are compiled once and shared by the app and its tests.
    juce_add_binary_data(app_fonts SOURCES
        assets/fonts/BarlowCondensed-SemiBold.ttf
        assets/fonts/DSEG7Classic-Bold.ttf
        assets/fonts/Michroma-Regular.ttf)
    add_library(studio_app STATIC
        src/app/ClipEditor.cpp
        src/app/Controls.cpp
        src/app/Deck.cpp
        src/app/Export.cpp
        src/app/Look.cpp
        src/app/MachineView.cpp
        src/app/MainComponent.cpp
        src/app/Mixer.cpp
        src/app/ProjectFile.cpp
        src/app/Parts.cpp
        src/app/SongView.cpp
        src/app/SoundPanel.cpp
        src/app/Studio.cpp
        src/app/Updater.cpp)
    target_link_libraries(studio_app
        PRIVATE
            app_fonts
            juce::juce_audio_utils
            juce::juce_cryptography
        PUBLIC
            engine
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    target_compile_definitions(studio_app
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_APPLICATION_NAME_STRING="Jaquitas"
            JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
        INTERFACE
            $<TARGET_PROPERTY:studio_app,COMPILE_DEFINITIONS>)
    target_include_directories(studio_app
        INTERFACE $<TARGET_PROPERTY:studio_app,INCLUDE_DIRECTORIES>)

    juce_add_gui_app(Jaquitas
        PRODUCT_NAME "Jaquitas"
        COMPANY_NAME "Jaquitas")
    target_sources(Jaquitas PRIVATE src/app/Main.cpp)
    target_link_libraries(Jaquitas PRIVATE studio_app)
    if(MSVC)
        # Windows' own DLLs come from System32 only, so that a planted one next to the app isn't loaded.
        target_link_options(Jaquitas PRIVATE /DEPENDENTLOADFLAG:0x800)
    endif()

    juce_add_console_app(app_tests)
    target_sources(app_tests PRIVATE tests/app_tests.cpp)
    target_link_libraries(app_tests PRIVATE studio_app)
    add_test(NAME app_tests COMMAND app_tests)
    add_test(NAME app_smoothness COMMAND app_tests smoothness)
    set_tests_properties(app_smoothness PROPERTIES RUN_SERIAL TRUE) # it counts frames, so nothing else should want the processor

    # Has the real app replaced while it's running, by a package as it's published.
    juce_add_console_app(update_tests)
    target_sources(update_tests PRIVATE tests/update_tests.cpp)
    target_link_libraries(update_tests PRIVATE studio_app)

    # Draws the window to a PNG while it plays.
    juce_add_console_app(ui_snapshot)
    target_sources(ui_snapshot PRIVATE tests/ui_snapshot.cpp)
    target_link_libraries(ui_snapshot PRIVATE studio_app)
endif()
