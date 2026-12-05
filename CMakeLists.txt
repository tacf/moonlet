cmake_minimum_required(VERSION 3.18)
project(MOONLET_native_host VERSION 0.2.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_BUILD_RPATH_USE_ORIGIN TRUE)

# Use a single, exact Lua build for the host AND the loadable C modules.
option(MOONLET_USE_SYSTEM_LUA "Link to system Lua 5.5.1 SDK (if available)" OFF)
set(MOONLET_LUA_SOURCE_DIR "" CACHE PATH
    "Offline Lua 5.5.1 source directory (the folder containing src/lua.h)")

if(MOONLET_USE_SYSTEM_LUA AND MOONLET_LUA_SOURCE_DIR)
    message(FATAL_ERROR
        "Select either MOONLET_USE_SYSTEM_LUA=ON or MOONLET_LUA_SOURCE_DIR, not both")
endif()

if(MOONLET_USE_SYSTEM_LUA)
    # CMake's built-in FindLua did not recognize 5.5 until CMake 4.3.
    # Locate it without requiring a newer CMake installation.
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LUA QUIET lua5.5)
        if(NOT LUA_FOUND)
            pkg_check_modules(LUA QUIET lua-5.5)
        endif()
        if(NOT LUA_FOUND)
            pkg_check_modules(LUA QUIET lua)
            if(NOT LUA_VERSION STREQUAL "5.5.1")
                set(LUA_FOUND FALSE)
            endif()
        endif()
        if(LUA_FOUND AND NOT LUA_VERSION STREQUAL "5.5.1")
            message(FATAL_ERROR "Lua pkg-config reports ${LUA_VERSION}; expected 5.5.1")
        endif()
    endif()

    set(LUA_LIBRARY_NAMES lua5.5 lua-5.5 lua55)
    if(LUA_FOUND)
        list(APPEND LUA_LIBRARY_NAMES lua)
    endif()
    find_path(LUA_INCLUDE_DIR NAMES lua.h
        HINTS ${LUA_INCLUDE_DIRS} PATH_SUFFIXES lua5.5 lua-5.5)
    find_library(LUA_LIBRARY NAMES ${LUA_LIBRARY_NAMES}
        HINTS ${LUA_LIBRARY_DIRS})
    if(NOT LUA_INCLUDE_DIR OR NOT LUA_LIBRARY)
        message(FATAL_ERROR
            "Could not find the Lua 5.5.1 SDK. Omit -DMOONLET_USE_SYSTEM_LUA=ON "
            "to download and build it automatically, or specify LUA_INCLUDE_DIR and LUA_LIBRARY.")
    endif()

    add_library(MOONLET_sdk INTERFACE)
    target_include_directories(MOONLET_sdk INTERFACE "${LUA_INCLUDE_DIR}")
    target_link_libraries(MOONLET_sdk INTERFACE "${LUA_LIBRARY}")
    if(UNIX AND NOT APPLE)
        target_link_libraries(MOONLET_sdk INTERFACE ${CMAKE_DL_LIBS} m)
    endif()
    set(LUA_TARGET MOONLET_sdk)
    message(STATUS "Using installed Lua 5.5.1: ${LUA_LIBRARY}")
else()
    if(MOONLET_LUA_SOURCE_DIR)
        set(LUA_SOURCE_DIR "${MOONLET_LUA_SOURCE_DIR}")
    else()
        include(FetchContent)
        FetchContent_Declare(lua
            URL https://www.lua.org/ftp/lua-5.5.1.tar.gz
            URL_HASH SHA256=1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce)
        FetchContent_MakeAvailable(lua)
        set(LUA_SOURCE_DIR "${lua_SOURCE_DIR}")
    endif()
    set(LUA_INCLUDE_DIR "${LUA_SOURCE_DIR}/src")

    # Lua is shipped as plain C sources, with no CMakeLists.txt. Compile the
    # interpreter + standard libraries, excluding its own lua/luac programs.
    set(LUA_SOURCE_NAMES
        lapi.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c
        llex.c lmem.c lobject.c lopcodes.c lparser.c lstate.c lstring.c
        ltable.c ltm.c lundump.c lvm.c lzio.c
        lauxlib.c lbaselib.c lcorolib.c ldblib.c liolib.c lmathlib.c
        loadlib.c loslib.c lstrlib.c ltablib.c lutf8lib.c linit.c)
    foreach(source IN LISTS LUA_SOURCE_NAMES)
        list(APPEND LUA_SOURCE_FILES "${LUA_INCLUDE_DIR}/${source}")
    endforeach()
endif()

# Reject a wrong local source tree or stale manually specified SDK headers.
if(NOT EXISTS "${LUA_INCLUDE_DIR}/lua.h")
    message(FATAL_ERROR "Lua header missing at ${LUA_INCLUDE_DIR}/lua.h")
endif()
foreach(part MAJOR MINOR RELEASE)
    file(STRINGS "${LUA_INCLUDE_DIR}/lua.h" version_line
        REGEX "^#define[ \t]+LUA_VERSION_${part}_N[ \t]+[0-9]+")
    string(REGEX MATCH "[0-9]+$" version_number "${version_line}")
    set(LUA_${part} "${version_number}")
endforeach()
if(NOT LUA_MAJOR STREQUAL "5" OR NOT LUA_MINOR STREQUAL "5" OR
   NOT LUA_RELEASE STREQUAL "1")
    message(FATAL_ERROR
        "Lua headers are ${LUA_MAJOR}.${LUA_MINOR}.${LUA_RELEASE}; expected 5.5.1")
endif()

if(NOT MOONLET_USE_SYSTEM_LUA)
    add_library(MOONLET SHARED ${LUA_SOURCE_FILES})
    target_include_directories(MOONLET PUBLIC "${LUA_INCLUDE_DIR}")
    set_target_properties(MOONLET PROPERTIES
        OUTPUT_NAME lua5.5 VERSION 5.5.1 SOVERSION 5.5
        LIBRARY_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}>"
        RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}>")
    if(WIN32)
        # Export Lua's API from this DLL and import it in the host/modules.
        target_compile_definitions(MOONLET PUBLIC LUA_BUILD_AS_DLL)
    elseif(APPLE)
        target_compile_definitions(MOONLET PRIVATE LUA_USE_MACOSX)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(MOONLET PRIVATE LUA_USE_LINUX)
        target_link_libraries(MOONLET PRIVATE ${CMAKE_DL_LIBS} m)
    elseif(UNIX)
        target_compile_definitions(MOONLET PRIVATE LUA_USE_POSIX LUA_USE_DLOPEN)
        target_link_libraries(MOONLET PRIVATE ${CMAKE_DL_LIBS} m)
    endif()
    set(LUA_TARGET MOONLET)
    message(STATUS "Building bundled Lua 5.5.1 from ${LUA_SOURCE_DIR}")
endif()

add_executable(moonlet src/main.c)
target_link_libraries(moonlet PRIVATE ${LUA_TARGET})
set_target_properties(moonlet PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}>")

foreach(module greeter mathx find)
    add_library(${module} MODULE modules/${module}/${module}.c)
    target_link_libraries(${module} PRIVATE ${LUA_TARGET})
    set_target_properties(${module} PROPERTIES
        PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/modules>"
        RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/modules>")

    if(UNIX)
        # Keep the downloaded Lua library discoverable when moving the build
        # output (build/modules/*.so or *.dylib, build/liblua5.5.*).
        if(APPLE)
            set_target_properties(${module} PROPERTIES BUILD_RPATH "@loader_path/..")
        else()
            set_target_properties(${module} PROPERTIES BUILD_RPATH "$ORIGIN/..")
        endif()
    endif()
endforeach()

enable_testing()
add_test(NAME native_modules
    COMMAND $<TARGET_FILE:moonlet>
        --module-dir $<TARGET_FILE_DIR:greeter>
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration.lua)
add_test(NAME find_module
    COMMAND $<TARGET_FILE:moonlet>
        --module-dir $<TARGET_FILE_DIR:find>
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/find_test.lua
        ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME folder_entrypoint
    COMMAND $<TARGET_FILE:moonlet>
        --module-dir $<TARGET_FILE_DIR:greeter>
        ${CMAKE_CURRENT_SOURCE_DIR}/examples/sample_app)
add_test(NAME lua_release
    COMMAND $<TARGET_FILE:moonlet>
        -e "assert(host.lua_release == 'Lua 5.5.1')")