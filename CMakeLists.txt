cmake_minimum_required(VERSION 3.20)
project(Salvus VERSION 0.1.0 LANGUAGES C CXX)

option(SALVUS_BUILD_APP "Build the 3D viewer (needs a graphics stack)" ON)
option(SALVUS_BUILD_TESTS "Build the tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)  # so the core can later go into a Python module
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
foreach(config RELEASE DEBUG RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config} ${CMAKE_BINARY_DIR}/bin)
endforeach()
if(MSVC)
    add_compile_options(/utf-8 "$<$<COMPILE_LANGUAGE:CXX>:/permissive->")
    add_compile_definitions(_USE_MATH_DEFINES NOMINMAX _CRT_SECURE_NO_WARNINGS)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no redistributable needed
endif()

find_package(Threads REQUIRED)
include(FetchContent)

function(salvus_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W3)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endfunction()

# The simulation. Depends on nothing but the standard library.
add_library(salvus_core STATIC
    core/src/planet.cpp core/src/weather.cpp core/src/guesses.cpp core/src/design.cpp core/src/vehicle.cpp core/src/sim.cpp core/src/mixer.cpp core/src/propulsion.cpp
    core/src/aero.cpp core/src/damage.cpp core/src/crew.cpp core/src/gauges.cpp core/src/panel.cpp core/src/sensors.cpp core/src/systems.cpp core/src/strike.cpp core/src/procedures.cpp core/src/autopilot.cpp core/src/scenarios.cpp core/src/station.cpp core/src/rendezvous.cpp core/src/choices.cpp core/src/timeline.cpp core/src/navigation.cpp core/src/flex.cpp core/src/landing.cpp
    core/src/worlds.cpp core/src/voyage.cpp
    core/src/rocket_parts.cpp core/src/rocket_shelf.cpp core/src/rocket_build.cpp core/src/engine_inside.cpp core/src/rocket_real.cpp core/src/testflight.cpp)
target_include_directories(salvus_core PUBLIC core/include)
salvus_warnings(salvus_core)

add_executable(salvus_cli tools/salvus_cli.cpp)
target_link_libraries(salvus_cli PRIVATE salvus_core Threads::Threads)
salvus_warnings(salvus_cli)

# What Python opens to train the AI. Put next to the scripts in train/, where they look for it
add_library(salvus_python SHARED core/src/python.cpp)
target_link_libraries(salvus_python PRIVATE salvus_core Threads::Threads)
set_target_properties(salvus_python PROPERTIES PREFIX "" CXX_VISIBILITY_PRESET hidden)
if(WIN32)
    set_target_properties(salvus_python PROPERTIES SUFFIX ".dll")
else()
    set_target_properties(salvus_python PROPERTIES SUFFIX ".so")
endif()
add_custom_command(TARGET salvus_python POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:salvus_python> ${CMAKE_SOURCE_DIR}/train/)
salvus_warnings(salvus_python)

add_executable(salvus_lines EXCLUDE_FROM_ALL tools/voices/lines.cpp app/talk.cpp)      # what has to be recorded
target_include_directories(salvus_lines PRIVATE app)
target_link_libraries(salvus_lines PRIVATE salvus_core Threads::Threads)
salvus_warnings(salvus_lines)

if(SALVUS_BUILD_APP)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
        URL https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
        URL_HASH SHA256=df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee
        SYSTEM)
    FetchContent_MakeAvailable(raylib)

    file(GLOB assets CONFIGURE_DEPENDS app/shaders/*.vs app/shaders/*.fs app/shaders/*.glsl app/assets/*.ttf app/assets/*.png)
    set(generated ${CMAKE_BINARY_DIR}/generated/assets.cpp)
    list(JOIN assets "," asset_list)
    add_custom_command(OUTPUT ${generated}
        COMMAND ${CMAKE_COMMAND} -DOUT=${generated} "-DFILES=${asset_list}" -P ${CMAKE_SOURCE_DIR}/app/embed.cmake
        DEPENDS ${assets} app/embed.cmake VERBATIM)
    # The planet maps take longest to compile and never change, so they get a file of their own.
    file(GLOB maps CONFIGURE_DEPENDS app/assets/worlds/*.jpg app/assets/voices/*.pack)
    set(generated_maps ${CMAKE_BINARY_DIR}/generated/maps.cpp)
    list(JOIN maps "," map_list)
    add_custom_command(OUTPUT ${generated_maps}
        COMMAND ${CMAKE_COMMAND} -DOUT=${generated_maps} "-DFILES=${map_list}" -P ${CMAKE_SOURCE_DIR}/app/embed.cmake
        DEPENDS ${maps} app/embed.cmake VERBATIM)
    target_compile_definitions(raylib PRIVATE SUPPORT_FILEFORMAT_JPG=1)
    add_library(salvus_app OBJECT      # everything but main, so that the tests can use it too
        app/player.cpp app/talk.cpp app/voices.cpp app/menu.cpp app/home.cpp app/renderer.cpp app/models.cpp app/station_model.cpp app/scene.cpp app/particles.cpp app/director.cpp app/cabin.cpp app/cockpit.cpp app/room.cpp app/crew.cpp app/hud.cpp app/synth.cpp app/soundscape.cpp app/speaker.cpp app/ground.cpp app/voyage_view.cpp app/rocket_model.cpp app/ui.cpp app/builder.cpp app/workshop.cpp app/beside.cpp app/hall.cpp app/flight_view.cpp app/attempts.cpp ${generated} ${generated_maps})
    target_include_directories(salvus_app PUBLIC app)
    target_include_directories(salvus_app SYSTEM PUBLIC ${raylib_SOURCE_DIR}/src)  # for the OpenGL loader inside raylib
    target_link_libraries(salvus_app PUBLIC salvus_core raylib Threads::Threads)
    salvus_warnings(salvus_app)
    add_executable(salvus app/main.cpp)
    target_link_libraries(salvus PRIVATE salvus_app)
    salvus_warnings(salvus)
endif()

if(SALVUS_BUILD_TESTS)
    FetchContent_Declare(doctest
        URL https://github.com/doctest/doctest/archive/refs/tags/v2.5.3.tar.gz
        URL_HASH SHA256=174ebc4e769928959614789c5b4e9c3d0a0f81a62bb608756b127bfebfb21331
        SOURCE_SUBDIR do_not_configure)
    FetchContent_MakeAvailable(doctest)
    enable_testing()
    add_executable(salvus_tests tests/test_core.cpp tests/test_physics.cpp tests/test_apollo.cpp tests/test_rocket.cpp tests/test_nature.cpp tests/test_controls.cpp tests/test_mission.cpp tests/test_strike.cpp tests/test_voyage.cpp tests/test_landing.cpp
        tests/test_player.cpp tests/test_shelf.cpp tests/test_station.cpp tests/test_work.cpp app/player.cpp tests/test_talk.cpp app/talk.cpp tests/test_sound.cpp app/synth.cpp app/soundscape.cpp)
    target_include_directories(salvus_tests PRIVATE app)
    target_include_directories(salvus_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR}/doctest)
    target_link_libraries(salvus_tests PRIVATE salvus_core)
    salvus_warnings(salvus_tests)
    add_test(NAME core COMMAND salvus_tests)
    if(TARGET salvus_app)              # the cockpit's pages and switches, without a window
        add_executable(salvus_cockpit_tests tests/test_main.cpp tests/test_cockpit.cpp tests/test_voices.cpp tests/test_attempts.cpp)
        target_include_directories(salvus_cockpit_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR}/doctest)
        target_link_libraries(salvus_cockpit_tests PRIVATE salvus_app)
        salvus_warnings(salvus_cockpit_tests)
        add_test(NAME cockpit COMMAND salvus_cockpit_tests)
    endif()
endif()
