# Libraries follow the layers in docs/port/architecture.md:
#   core -> assets -> scene -> apps, with gfx and platform as swappable backends;
#   input (the game's actions) sits on core and platform.

add_subdirectory(core)
add_subdirectory(assets)
add_subdirectory(platform)
add_subdirectory(gfx)
add_subdirectory(audio)
add_subdirectory(video)
add_subdirectory(scene)
add_subdirectory(physics)
add_subdirectory(game)
add_subdirectory(input)
add_subdirectory(frontend)
add_subdirectory(net)
add_subdirectory(play)

add_subdirectory(apps/engstrom)
# The developer tools (ENGSTROM_DEV_TOOLS): not in a release.
if(ENGSTROM_DEV_TOOLS)
    add_subdirectory(apps/assetcheck)
    add_subdirectory(apps/careercheck)
    add_subdirectory(apps/challengecheck)
    add_subdirectory(apps/gfxcheck)
    add_subdirectory(apps/inputcheck)
    add_subdirectory(apps/racecheck)
    add_subdirectory(apps/replaycheck)
    add_subdirectory(apps/soundcheck)
    add_subdirectory(apps/viewer)
endif()
