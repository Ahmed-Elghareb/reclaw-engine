# PlayStation Vita build (VitaSDK) -> reclaw.vpk
#
#   cmake -S platform/vita -B build-vita -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
#   cmake --build build-vita -j
#
# Needs VitaSDK (with zlib) and platform/deps/fetch.sh: SDL2 and its add-ons
# are compiled from source with the game, like on 3DS / Wii U / Android.
# CI: .github/workflows/ports.yml
#
# Install: reclaw.vpk with VitaShell. The first start creates ux0:data/reclaw/
# with data/, movies/, custom/, lang/, save/; CLAW.REZ (+ CLAW.FEC)
# from your copy of the game goes to data/ (config.xml, saves
# and reclaw.log are in save/).

cmake_minimum_required(VERSION 3.16)

if (NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if (DEFINED ENV{VITASDK})
        set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
    else()
        message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
    endif()
endif()

project(ClawVita C CXX)
include("${VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "Captain Claw")
set(VITA_TITLEID  "RCLW00001")
set(VITA_VERSION  "00.30")
# Memory for the game (newlib heap) is set in Engine/Platform/Platform.cpp.
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")   # extended RAM mode

include("${CMAKE_CURRENT_LIST_DIR}/../cmake/OpenClawGame.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/BundledSDL.cmake")

openclaw_add_game(openclaw)
openclaw_bundled_sdl(openclaw)
find_package(ZLIB REQUIRED)
target_link_libraries(openclaw PRIVATE ZLIB::ZLIB)
# Startup trace in reclaw.log (first Vita builds: where a start hangs).
target_compile_definitions(openclaw PRIVATE OPENCLAW_STARTUP_TRACE)
target_compile_options(openclaw PRIVATE -march=armv7-a -mtune=cortex-a9 -mfpu=neon -mfloat-abi=hard)
# Options > Check for updates (OpenClaw/Engine/Update): GitHub's build number and
# where the builds are. Built by hand the number is 0, older than any of them.
set(RECLAW_BUILD "$ENV{RECLAW_BUILD}")
if (NOT RECLAW_BUILD MATCHES "^[0-9]+$")
    set(RECLAW_BUILD 0)
endif()
set(RECLAW_UPDATE_RELEASES "https://github.com/Ahmed-Elghareb/reclaw-engine/releases/" CACHE STRING "where the updates are")
# The certificates the game trusts: the ones of the machine that builds it
set(RECLAW_CA_BUNDLE "/etc/ssl/certs/ca-certificates.crt" CACHE FILEPATH "trusted certificates (PEM)")
if (NOT EXISTS "${RECLAW_CA_BUNDLE}")
    message(FATAL_ERROR "No certificates in ${RECLAW_CA_BUNDLE}: install ca-certificates or set RECLAW_CA_BUNDLE")
endif()
target_compile_definitions(openclaw PRIVATE RECLAW_UPDATER=1 RECLAW_UPDATE_OWN_TRUST=1 RECLAW_BUILD=${RECLAW_BUILD}
    RECLAW_TITLE_ID="${VITA_TITLEID}" RECLAW_UPDATE_RELEASES="${RECLAW_UPDATE_RELEASES}")
find_package(PkgConfig REQUIRED)
pkg_check_modules(libcurl REQUIRED IMPORTED_TARGET libcurl)
target_link_libraries(openclaw PRIVATE PkgConfig::libcurl)
target_link_libraries(openclaw PRIVATE
    SceNet_stub SceNetCtl_stub SceSysmodule_stub SceAppUtil_stub SceAppMgr_stub
    SceCommonDialog_stub ScePower_stub pthread m)

# vita-elf-create puts its import/export tables at the end of the code
# segment; the default linker script starts the data segment at the next
# 64 KB boundary, which can leave less room than they need ("Cannot allocate
# N bytes for SCE data at end of segment 0; segment 1 overlaps", depending on
# the code size). The same script with at least 16 KB in between:
set(_vita_gap_ld "${CMAKE_BINARY_DIR}/vita-gap.ld")
execute_process(COMMAND sh -c "\"$VITASDK/bin/arm-vita-eabi-ld\" --verbose | sed -n '/^=====/,/^=====/p' | sed '1d;$d' | sed -e 's/\\. = DATA_SEGMENT_ALIGN ([^;]*;/. = ALIGN(. + 0x4000, 0x10000);/' -e 's/\\. = DATA_SEGMENT_RELRO_END[^;]*;//' -e 's/\\. = DATA_SEGMENT_END[^;]*;//' > \"${_vita_gap_ld}\"")
file(READ "${_vita_gap_ld}" _vita_ld)
if (_vita_ld MATCHES "ALIGN\\(\\. \\+ 0x4000, 0x10000\\)")
    target_link_options(openclaw PRIVATE "-Wl,-T,${_vita_gap_ld}")
else()
    message(WARNING "Could not adapt the Vita linker script; the default one is used")
endif()

vita_create_self(eboot.bin openclaw UNSAFE)

set(BUNDLE "${CMAKE_BINARY_DIR}/bundle")
openclaw_stage_bundle(openclaw_bundle "${BUNDLE}" "${CMAKE_CURRENT_LIST_DIR}/config.xml")

# Pictures of the home screen and the launch page: platform/vita/branding/ when it
# has them (scripts/vita_branding.py makes them; not in the repository), else
# ReClaw's own from sce_sys/.
set(VITA_BRANDING "${CMAKE_CURRENT_LIST_DIR}/branding")
set(VITA_ICON "${CMAKE_CURRENT_LIST_DIR}/sce_sys/icon0.png")
set(VITA_BG "${CMAKE_CURRENT_LIST_DIR}/sce_sys/livearea/contents/bg.png")
set(VITA_STARTUP "${CMAKE_CURRENT_LIST_DIR}/sce_sys/livearea/contents/startup.png")
if (EXISTS "${VITA_BRANDING}/icon0.png" AND EXISTS "${VITA_BRANDING}/bg.png" AND EXISTS "${VITA_BRANDING}/startup.png")
    set(VITA_ICON "${VITA_BRANDING}/icon0.png")
    set(VITA_BG "${VITA_BRANDING}/bg.png")
    set(VITA_STARTUP "${VITA_BRANDING}/startup.png")
endif()

vita_create_vpk(reclaw.vpk ${VITA_TITLEID} eboot.bin
    VERSION ${VITA_VERSION}
    NAME ${VITA_APP_NAME}
    FILE ${VITA_ICON} sce_sys/icon0.png
    FILE ${VITA_BG} sce_sys/livearea/contents/bg.png
    FILE ${VITA_STARTUP} sce_sys/livearea/contents/startup.png
    FILE ${CMAKE_CURRENT_LIST_DIR}/sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
    FILE ${BUNDLE}/config.xml config.xml
    FILE ${BUNDLE}/ASSETS.ZIP ASSETS.ZIP
    FILE ${RECLAW_CA_BUNDLE} cacert.pem
    FILE ${BUNDLE}/clacon.ttf clacon.ttf
    FILE ${BUNDLE}/console02.tga console02.tga
    FILE ${BUNDLE}/splash.ttf splash.ttf
    FILE ${BUNDLE}/subtitles.ttf subtitles.ttf
    FILE ${BUNDLE}/menufont.ttf menufont.ttf
    FILE ${BUNDLE}/music/soundfont.sf3 music/soundfont.sf3)
