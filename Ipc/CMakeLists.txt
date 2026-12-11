# Ipc — SIDOPAKETET för processer och en lokal kanal mellan program.
#
# UTANFÖR ramverket: `glaze` länkar ALDRIG det här. Paketet beror på
# `glaze_threads` (Result, Worker — händelserna når UI-tråden genom
# trådpaketets UI-brygga) men aldrig på `glaze`. Terminal bygger på det:
# kommandoraden, miljön, PATH-sökningen och Windows-jobbstarten finns här, en
# gång.
#
# PLATTFORMSDELAT som Networking: en fasad (include/glaze_ipc/) och en
# implementation per OS. Bara OS-komponenter:
#
#   Windows  kernel32 + advapi32 (SID, DACL) + user32 (förgrunden)
#   macOS    libc + Security.framework (sessionen)
#   Linux    libc
#
# Bygger också fristående: `cmake -S Ipc -B b` drar in Threads själv.
cmake_minimum_required(VERSION 3.24)
project(GlazeIpc LANGUAGES CXX)

# Delat eller statiskt (GLAZE_SHARED, cmake/GlazeShared.cmake) — FÖRE
# add_subdirectory(../Threads), så att variablerna ärvs nedåt fristående.
include(${CMAKE_CURRENT_LIST_DIR}/../cmake/GlazeShared.cmake)

if(NOT DEFINED CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

if(NOT TARGET glaze_threads)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../Threads
                     ${CMAKE_CURRENT_BINARY_DIR}/Threads)
endif()
glaze_require_same_mode(glaze_threads Ipc)

add_library(glaze_ipc ${_glaze_lib_type}
    src/error.cpp          # ren std — felkategorin
    src/command_line.cpp   # ren std — kommandoradens regler
    src/environment.cpp    # ren std — miljöns sammanslagning
    src/process.cpp        # processens fasad: väntartråden och leveransen
    src/frame.cpp          # ren std — formatet på ledningen
    src/channel_core.cpp   # ren std — kanalens bokföring och mottryck
    src/channel_runner.cpp # en körning: I/O-tråden och leveransen
    src/channel.cpp        # Server, Client och namnets regler
    src/single_instance.cpp # en instans: tävlingen och kvittensen
)
if(GLAZE_SHARED)
    _glaze_shared_library(glaze_ipc glaze_ipc)   # libglaze_ipc.dll/.so/.dylib
endif()
target_include_directories(glaze_ipc PUBLIC include)
target_compile_features(glaze_ipc PUBLIC cxx_std_20)
target_link_libraries(glaze_ipc PUBLIC glaze_threads)
if(MSVC)
    target_compile_options(glaze_ipc PRIVATE /utf-8)
endif()

if(WIN32)
    target_sources(glaze_ipc PRIVATE
        src/os_win.cpp       # UTF-16, systemets feltexter, miljön, jobbstarten
        src/process_win.cpp  # CreateProcessW i ett jobb, argumentlistan citerad
        src/channel_win.cpp  # named pipes, överlappad I/O, DACL och identitet
    )
    # advapi32: SID och säkerhetsbeskrivningar · user32: AllowSetForegroundWindow
    # · shell32: CommandLineToArgvW. Alla tre är OS-komponenter i System32.
    target_link_libraries(glaze_ipc PRIVATE advapi32 user32 shell32)
else()
    target_sources(glaze_ipc PRIVATE
        src/os_posix.cpp     # errno-texter, CLOEXEC, miljön, PATH-sökningen
        src/process_posix.cpp   # posix_spawn i en egen grupp
        src/channel_posix.cpp   # Unix-socket, poll, låset och motpartens uid
    )
endif()
if(APPLE)
    target_link_libraries(glaze_ipc PRIVATE "-framework Security")
endif()
