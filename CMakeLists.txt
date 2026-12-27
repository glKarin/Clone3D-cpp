cmake_minimum_required(VERSION 2.8.12...3.5 FATAL_ERROR) # 2.6

project(Clone3D-cpp C CXX)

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
    "src_generic/debugtools.cpp"
)

set(Sources_vita
        "src_vita/main.cpp"
        "src_vita/platform_vita.cpp"
        "src_vita/display_vita.cpp"
        "src_vita/input_vita.cpp"
        "src_vita/jar_unpack.cpp"
        "src_vita/net_vita.cpp"
)

set(Sources_SDL
        "src_sdl/main.cpp"
        "src_sdl/platform_sdl.cpp"
        "src_sdl/display_sdl.cpp"
        "src_sdl/input_sdl.cpp"
        "src_sdl/jar_unpack.cpp"
        "src_sdl/net_sdl.cpp"
)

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

set(Includes
        "."
        "src"
        "src_generic"
        "third_party/stb"
)

set(LdFlags
        "-Wl,-q"
        "-Wl,-z,nocopyreloc"
)

set(CMAKE_CXX_STANDARD "17")

if(VITA)
    set(Sources ${Sources} ${Sources_vita})
    set(Includes ${Includes} "src_vita")
else()
    set(Sources ${Sources} ${Sources_SDL})
    set(Includes ${Includes} "src_sdl")

    find_package(SDL2 REQUIRED)
    set(SDLx_LIBRARY ${SDL2_LIBRARIES})
    add_definitions(-D_SDL)
    set(Libs ${Libs} ${SDLx_LIBRARY})
    set(Includes ${Includes} ${SDL2_INCLUDE_DIR})
endif()

add_executable(${PROJECT_NAME} WIN32 MACOSX_BUNDLE ${Sources})

target_include_directories(${PROJECT_NAME} PRIVATE ${Includes})

target_link_libraries(${PROJECT_NAME} PRIVATE ${Libs})

if(NOT MSVC)
target_compile_options(${PROJECT_NAME} PRIVATE ${CxxFlags})

set_target_properties(${PROJECT_NAME} PROPERTIES LINK_FLAGS "${LdFlags}")
endif()