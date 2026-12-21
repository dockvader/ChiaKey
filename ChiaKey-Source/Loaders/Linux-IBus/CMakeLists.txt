cmake_minimum_required(VERSION 3.21)

# The Linux IBus host: ibus-engine-chiakey, on ChiaKeyCore.
project(ibus_chiakey VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ibus-daemon reads components only from /usr/share/ibus/component
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX /usr CACHE PATH "" FORCE)
endif()
include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(IBUS REQUIRED IMPORTED_TARGET ibus-1.0)

option(CHIAKEY_IBUS_TESTS "Build the session tests and the fixture lexicon" ON)
# V2 lexicon package (Scripts/fetch-lexicon-v2.sh) installed with the engine
set(CHIAKEY_LEXICON_DIR "" CACHE PATH "V2 lexicon package to install")

get_filename_component(CHIAKEY_CORE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Frameworks/ChiaKeyCore" ABSOLUTE)
# the core's own tests need a lexicon; its tools are not part of this package
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${CHIAKEY_CORE_DIR}" chiakey_core EXCLUDE_FROM_ALL)

set(CHIAKEY_DATA_DIR "${CMAKE_INSTALL_FULL_DATADIR}/chiakey")
set(CHIAKEY_ENGINE_EXEC "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ibus-engine-chiakey")
set(CHIAKEY_ICON_PATH "${CHIAKEY_DATA_DIR}/icons/chiakey.png")

# IBus-free: tested on its own
add_library(chiakey_linux_session STATIC Source/Session.cpp)
target_link_libraries(chiakey_linux_session PUBLIC chiakey_core)
target_include_directories(chiakey_linux_session PUBLIC Source)

add_executable(ibus-engine-chiakey
    Source/main.cpp
    Source/ChiaKeyIBusEngine.cpp
    Source/HostConfig.cpp)
target_link_libraries(ibus-engine-chiakey PRIVATE chiakey_linux_session PkgConfig::IBUS)
target_compile_definitions(ibus-engine-chiakey PRIVATE
    CHIAKEY_VERSION="${PROJECT_VERSION}"
    CHIAKEY_DATA_DIR="${CHIAKEY_DATA_DIR}")
target_compile_options(ibus-engine-chiakey PRIVATE -Wall -Wextra -Wno-unused-parameter)

configure_file(data/chiakey.xml.in chiakey.xml @ONLY)

install(TARGETS ibus-engine-chiakey RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/chiakey.xml"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/ibus/component")
install(FILES data/chiakey.png DESTINATION "${CMAKE_INSTALL_DATADIR}/chiakey/icons")

if(CHIAKEY_LEXICON_DIR)
    foreach(name manifest.json lexicon.db bigrams.ckb chars.ckc trigrams.ckt)
        if(EXISTS "${CHIAKEY_LEXICON_DIR}/${name}")
            install(FILES "${CHIAKEY_LEXICON_DIR}/${name}"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/chiakey/LexiconV2")
        endif()
    endforeach()
    if(NOT EXISTS "${CHIAKEY_LEXICON_DIR}/lexicon.db" OR NOT EXISTS "${CHIAKEY_LEXICON_DIR}/bigrams.ckb")
        message(FATAL_ERROR "CHIAKEY_LEXICON_DIR=${CHIAKEY_LEXICON_DIR} has no lexicon.db and bigrams.ckb")
    endif()
else()
    message(WARNING "No CHIAKEY_LEXICON_DIR: the package will have no lexicon. "
                    "Get one with Scripts/fetch-lexicon-v2.sh <dir>.")
endif()

if(CHIAKEY_IBUS_TESTS)
    add_executable(chiakey_session_tests Tests/SessionTests.cpp)
    target_link_libraries(chiakey_session_tests PRIVATE chiakey_linux_session)

    add_executable(chiakey_make_fixture_lexicon
        Tests/MakeFixtureLexicon.cpp
        "${CHIAKEY_CORE_DIR}/../Formosa/Source/Mandarin.cpp")
    target_link_libraries(chiakey_make_fixture_lexicon PRIVATE chiakey_core)
endif()

# --- .deb -----------------------------------------------------------------------
set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME ibus-chiakey)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_CONTACT "ChiaKey contributors <https://github.com/chiakich/ChiaKey>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "ChiaKey Smart Bopomofo input method for IBus")
set(CPACK_PACKAGE_DESCRIPTION
    "千秋輸入法：Yahoo! 奇摩輸入法 / KeyKey 的智慧注音引擎，以 IBus 輸入法引擎執行。")
set(CPACK_PACKAGING_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")
# A .deb depends on the library versions of the system it was built on, so
# each Ubuntu release gets its own, named for it: ibus-chiakey_2.0.0_ubuntu22.04_amd64.deb
set(CHIAKEY_DEB_DISTRO "" CACHE STRING "Distribution in the .deb's file name (default: from /etc/os-release)")
if(NOT CHIAKEY_DEB_DISTRO AND EXISTS /etc/os-release)
    file(STRINGS /etc/os-release _os_id REGEX "^ID=")
    file(STRINGS /etc/os-release _os_version REGEX "^VERSION_ID=")
    string(REGEX REPLACE "^ID=\"?([^\"]*)\"?$" "\\1" _os_id "${_os_id}")
    string(REGEX REPLACE "^VERSION_ID=\"?([^\"]*)\"?$" "\\1" _os_version "${_os_version}")
    set(CHIAKEY_DEB_DISTRO "${_os_id}${_os_version}")
endif()
find_program(DPKG_EXECUTABLE dpkg)
set(_deb_arch amd64)
if(DPKG_EXECUTABLE)
    execute_process(COMMAND "${DPKG_EXECUTABLE}" --print-architecture
        OUTPUT_VARIABLE _deb_arch OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()
if(CHIAKEY_DEB_DISTRO)
    set(CPACK_DEBIAN_FILE_NAME "ibus-chiakey_${PROJECT_VERSION}_${CHIAKEY_DEB_DISTRO}_${_deb_arch}.deb")
else()
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
endif()
set(CPACK_DEBIAN_PACKAGE_SECTION utils)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "ibus")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/chiakich/ChiaKey")
include(CPack)
