cmake_minimum_required(VERSION 2.8.12...3.5 FATAL_ERROR) # 2.6

project(Clone3D-cpp C CXX)

option(C3D_BUILD_SERVER "Build Clone3D server" ON)
option(C3D_CLIENT_ADD_SERVER "Build Clone3D server on client" ON)

set(CMAKE_CXX_STANDARD "17")

if(C3D_BUILD_SERVER)
    if(WIN32 OR LINUX)
        add_subdirectory(server)
    endif()
endif()

if(ANDROID)
	set(DIII4A True)
endif()

set(Sources
    "src/engine.cpp"
    "src/gfx.cpp"
    "src/assets.cpp"
    "src/resource_manager.cpp"
    "src/audio.cpp"
    "src/midi_synth.cpp"
    "src/bitmap_font.cpp"
    "src/world_state.cpp"
    "src/portal_clipper.cpp"
    "src/collision_physics.cpp"
    "src/unit_animation.cpp"
    "src/rasterizer.cpp"
    "src/unit_ai.cpp"
    "src/level_loader.cpp"
    "src/scene_renderer.cpp"
    "src/combat_world.cpp"
    "src/level_mechanics.cpp"
    "src/cutscene_engine.cpp"
    "src/invaders_minigame.cpp"
    "src/menu_ui.cpp"
    "src/loc.cpp"
    "third_party/stb/stb_image_impl.cpp"
    "third_party/cJSON/cJSON.c"
    "src_platform/generic/debugtools.cpp"
    "src_platform/generic/cvar.cpp"
    "src_platform/generic/common.cpp"
    "src_platform/generic/json.cpp"
)

set(Sources_vita
        "src_platform/vita/main.cpp"
        "src_platform/vita/platform_vita.cpp"
        "src_platform/vita/display_vita.cpp"
        "src_platform/vita/input_vita.cpp"
        "src_platform/vita/jar_unpack.cpp"
        "src_platform/vita/net_vita.cpp"
)

set(Sources_SDL
        "src_platform/sdl/main.cpp"
        "src_platform/sdl/platform_sdl.cpp"
        "src_platform/sdl/display_sdl.cpp"
        "src_platform/sdl/input_sdl.cpp"
        "src_platform/sdl/jar_unpack.cpp"
        "src_platform/sdl/net_sdl.cpp"
)

set(Includes
        "."
        "src"
        "src_generic"
        "third_party"
        "third_party/stb"
)

set(LdFlags
        "-Wl,-q"
        "-Wl,-z,nocopyreloc"
)

if(MSVC)
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(CxxFlags ${CxxFlags} "/Ob0")
    endif()
else()
    set(CxxFlags
            #"-std=c++17"
            #"-O2"
            "-Wall"
            "-Wextra"
            "-fwrapv"
            "-fno-strict-aliasing"
            "-Wno-unused-variable"
            "-Wno-unused-but-set-variable"
    )
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(CxxFlags ${CxxFlags} "-fno-inline")
    endif()
endif()


if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_definitions(-D_CHEATS)
endif()

if(C3D_CLIENT_ADD_SERVER)
    add_definitions(-D_BUILD_SERVER)
    set(Sources_SDL ${Sources_SDL}
            "src_platform/sdl/server.cpp"
    )
endif()

if(WIN32)
    set(Libs ${Libs} ws2_32)
endif()

set(Includes ${Includes} "src_platform" "src_platform/generic")
if(VITA)
    set(Sources ${Sources} ${Sources_vita})
elseif(DIII4A)
	set(ANDROID_STL c++_static)
	link_directories(.)
	link_directories(../libs)
	include_directories(../deplibs/SDL2/include)
    set(Sources ${Sources} ${Sources_SDL})
	add_definitions(-D_DIII4A)

    add_definitions(-D_SDL)
	set(Libs ${Libs} SDL2 android log) # c++_static dl c++abi c++experimental)
	set(Includes ${Includes} ../deplibs/SDL2/include)
else()
    set(Sources ${Sources} ${Sources_SDL})

    find_package(SDL2 REQUIRED)
    set(SDLx_LIBRARY ${SDL2_LIBRARIES})
    add_definitions(-D_SDL)
    set(Libs ${Libs} ${SDLx_LIBRARY})
    set(Includes ${Includes} ${SDL2_INCLUDE_DIR})
endif()

if(ANDROID)
	add_library(${PROJECT_NAME} SHARED ${Sources})
else()
add_executable(${PROJECT_NAME} WIN32 MACOSX_BUNDLE ${Sources})
endif()

target_include_directories(${PROJECT_NAME} PRIVATE ${Includes})

target_link_libraries(${PROJECT_NAME} PRIVATE ${Libs})

target_compile_options(${PROJECT_NAME} PRIVATE ${CxxFlags})

if(VITA)
set_target_properties(${PROJECT_NAME} PROPERTIES LINK_FLAGS "${LdFlags}")
endif()

if(NOT DIII4A)
ADD_CUSTOM_COMMAND(
        TARGET ${PROJECT_NAME}
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/clone3d.jar" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/clone3d.jar"
        COMMENT "Copy Clone 3D jar"
        VERBATIM
)
endif()