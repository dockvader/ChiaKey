cmake_minimum_required(VERSION 3.21)

project(chiakey_android LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(CHIAKEY_SOURCE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../.." ABSOLUTE)
get_filename_component(CHIAKEY_CORE_DIR
    "${CHIAKEY_SOURCE_DIR}/Frameworks/ChiaKeyCore" ABSOLUTE)

set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CHIAKEY_OPENSSL_VERIFIER OFF CACHE BOOL "" FORCE)

add_subdirectory("${CHIAKEY_CORE_DIR}" chiakey_core EXCLUDE_FROM_ALL)

add_library(chiakey_jni SHARED
    chiakey_jni.cpp
)

target_include_directories(chiakey_jni PRIVATE
    "${CHIAKEY_CORE_DIR}/Headers"
    "${CHIAKEY_SOURCE_DIR}/Frameworks/OpenVanilla/Headers"
    "${CHIAKEY_SOURCE_DIR}/Frameworks/Manjusri/Headers"
    "${CHIAKEY_SOURCE_DIR}/ExternalLibraries/sqlite"
)

target_link_libraries(chiakey_jni PRIVATE
    chiakey_core
    chiakey_third_party
    log
)

target_compile_options(chiakey_jni PRIVATE
    -Wall
    -Wextra
    -Wno-unused-parameter
)
