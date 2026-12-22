cmake_minimum_required(VERSION 3.21)

# The Linux hosts on ChiaKeyCore, sharing Source/Common:
#   ibus-engine-chiakey   the IBus input method engine (Source/IBus)
#   libchiakey.so         the Fcitx 5 input method addon (Source/Fcitx5)
# and the lexicon they both read, installed once as its own package.
project(chiakey_linux VERSION 2.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ibus-daemon reads components only from /usr/share/ibus/component, and Fcitx
# its addons from its own directories under /usr
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX /usr CACHE PATH "" FORCE)
endif()
include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)

option(CHIAKEY_IBUS "Build the IBus engine" ON)
option(CHIAKEY_FCITX5 "Build the Fcitx 5 addon" ON)
option(CHIAKEY_LINUX_TESTS "Build the unit tests and the fixture lexicon" ON)
# V2 lexicon package (Scripts/fetch-lexicon-v2.sh), installed as the data component
set(CHIAKEY_LEXICON_DIR "" CACHE PATH "V2 lexicon package to install")

get_filename_component(CHIAKEY_CORE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../../Frameworks/ChiaKeyCore" ABSOLUTE)
# the core's own tests need a lexicon; its tools are not part of these packages
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${CHIAKEY_CORE_DIR}" chiakey_core EXCLUDE_FROM_ALL)

set(CHIAKEY_DATA_DIR "${CMAKE_INSTALL_FULL_DATADIR}/chiakey")
set(CHIAKEY_ICON_PATH "${CHIAKEY_DATA_DIR}/icons/chiakey.png")

pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0)
set(CHIAKEY_HOST_WARNINGS -Wall -Wextra -Wno-unused-parameter)

# --- shared by both hosts ----------------------------------------------------

# Key mapping and the Session logic: no framework, so the unit tests use it as is
add_library(chiakey_linux_session STATIC Source/Common/Session.cpp Source/Common/KeyMapping.cpp)
target_link_libraries(chiakey_linux_session PUBLIC chiakey_core)
target_include_directories(chiakey_linux_session PUBLIC Source/Common)
target_compile_options(chiakey_linux_session PRIVATE ${CHIAKEY_HOST_WARNINGS})

# The settings file, data paths and the process's Host: GLib only
add_library(chiakey_linux_config STATIC Source/Common/HostConfig.cpp Source/Common/Host.cpp)
target_link_libraries(chiakey_linux_config PUBLIC chiakey_linux_session chiakey_core PkgConfig::GLIB)
target_include_directories(chiakey_linux_config PUBLIC Source/Common)
target_compile_definitions(chiakey_linux_config PRIVATE CHIAKEY_DATA_DIR="${CHIAKEY_DATA_DIR}")
target_compile_options(chiakey_linux_config PRIVATE ${CHIAKEY_HOST_WARNINGS})
# the Fcitx addon is a shared library and links these in
set_target_properties(chiakey_linux_session chiakey_linux_config PROPERTIES POSITION_INDEPENDENT_CODE ON)
set_target_properties(chiakey_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# the icon both hosts show, with the lexicon in the data package
install(FILES data/chiakey.png DESTINATION "${CMAKE_INSTALL_DATADIR}/chiakey/icons" COMPONENT data)
if(CHIAKEY_LEXICON_DIR)
    foreach(name manifest.json lexicon.db bigrams.ckb chars.ckc trigrams.ckt)
        if(EXISTS "${CHIAKEY_LEXICON_DIR}/${name}")
            install(FILES "${CHIAKEY_LEXICON_DIR}/${name}"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/chiakey/LexiconV2" COMPONENT data)
        endif()
    endforeach()
    if(NOT EXISTS "${CHIAKEY_LEXICON_DIR}/lexicon.db" OR NOT EXISTS "${CHIAKEY_LEXICON_DIR}/bigrams.ckb")
        message(FATAL_ERROR "CHIAKEY_LEXICON_DIR=${CHIAKEY_LEXICON_DIR} has no lexicon.db and bigrams.ckb")
    endif()
else()
    message(WARNING "No CHIAKEY_LEXICON_DIR: the data package will have no lexicon. "
                    "Get one with Scripts/fetch-lexicon-v2.sh <dir>.")
endif()

# --- IBus --------------------------------------------------------------------

if(CHIAKEY_IBUS)
    pkg_check_modules(IBUS REQUIRED IMPORTED_TARGET ibus-1.0)
    set(CHIAKEY_ENGINE_EXEC "${CMAKE_INSTALL_FULL_LIBEXECDIR}/ibus-engine-chiakey")

    add_executable(ibus-engine-chiakey Source/IBus/main.cpp Source/IBus/ChiaKeyIBusEngine.cpp)
    target_link_libraries(ibus-engine-chiakey PRIVATE chiakey_linux_config PkgConfig::IBUS)
    target_compile_definitions(ibus-engine-chiakey PRIVATE CHIAKEY_VERSION="${PROJECT_VERSION}")
    target_compile_options(ibus-engine-chiakey PRIVATE ${CHIAKEY_HOST_WARNINGS})

    configure_file(data/ibus/chiakey.xml.in chiakey.xml @ONLY)
    install(TARGETS ibus-engine-chiakey RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}" COMPONENT ibus)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/chiakey.xml"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/ibus/component" COMPONENT ibus)
endif()

# --- Fcitx 5 -----------------------------------------------------------------

if(CHIAKEY_FCITX5)
    find_package(Fcitx5Core REQUIRED)
    find_package(Fcitx5Utils REQUIRED)
    # where this Fcitx looks for addons: /usr/lib/<multiarch>/fcitx5 or /usr/lib64/fcitx5
    set(CHIAKEY_FCITX5_ADDON_DIR "${FCITX_INSTALL_LIBDIR}/fcitx5")
    set(CHIAKEY_FCITX5_DATA_DIR "${FCITX_INSTALL_PKGDATADIR}")
    if(NOT CHIAKEY_FCITX5_ADDON_DIR MATCHES "^/" OR NOT FCITX_INSTALL_LIBDIR)
        set(CHIAKEY_FCITX5_ADDON_DIR "${CMAKE_INSTALL_FULL_LIBDIR}/fcitx5")
    endif()
    if(NOT CHIAKEY_FCITX5_DATA_DIR)
        set(CHIAKEY_FCITX5_DATA_DIR "${CMAKE_INSTALL_FULL_DATADIR}/fcitx5")
    endif()

    add_library(chiakey-fcitx5 MODULE Source/Fcitx5/ChiaKeyFcitx5.cpp)
    # Fcitx loads Library=libchiakey from its addon directory
    # newer Fcitx headers (5.1.10 and later) use std::span
    set_target_properties(chiakey-fcitx5 PROPERTIES OUTPUT_NAME chiakey PREFIX "lib"
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
    target_link_libraries(chiakey-fcitx5 PRIVATE chiakey_linux_config Fcitx5::Core Fcitx5::Utils)
    target_compile_options(chiakey-fcitx5 PRIVATE ${CHIAKEY_HOST_WARNINGS})
    # export only Fcitx's entry point: the statically linked core (SQLite
    # among it) must not bind to, or be bound by, another copy in the process
    set_target_properties(chiakey-fcitx5 PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    target_link_options(chiakey-fcitx5 PRIVATE -Wl,--exclude-libs,ALL -Wl,-Bsymbolic -Wl,--no-undefined)

    configure_file(data/fcitx5/chiakey-addon.conf.in fcitx5/addon/chiakey.conf @ONLY)
    configure_file(data/fcitx5/chiakey-inputmethod.conf.in fcitx5/inputmethod/chiakey.conf @ONLY)
    install(TARGETS chiakey-fcitx5 LIBRARY DESTINATION "${CHIAKEY_FCITX5_ADDON_DIR}" COMPONENT fcitx5)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/fcitx5/addon/chiakey.conf"
        DESTINATION "${CHIAKEY_FCITX5_DATA_DIR}/addon" COMPONENT fcitx5)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/fcitx5/inputmethod/chiakey.conf"
        DESTINATION "${CHIAKEY_FCITX5_DATA_DIR}/inputmethod" COMPONENT fcitx5)
endif()

# --- tests ---------------------------------------------------------------------

if(CHIAKEY_LINUX_TESTS)
    # GoogleTest from the distribution: libgtest-dev (Debian, Ubuntu), gtest-devel (Fedora)
    find_package(GTest REQUIRED)
    include(GoogleTest)
    enable_testing()

    # the tiny paired lexicon the tests and the end-to-end tests type against
    add_library(chiakey_fixture_lexicon STATIC
        Tests/FixtureLexicon.cpp
        "${CHIAKEY_CORE_DIR}/../Formosa/Source/Mandarin.cpp")
    target_link_libraries(chiakey_fixture_lexicon PUBLIC chiakey_core)
    target_include_directories(chiakey_fixture_lexicon PUBLIC Tests)

    add_executable(chiakey_make_fixture_lexicon Tests/MakeFixtureLexicon.cpp)
    target_link_libraries(chiakey_make_fixture_lexicon PRIVATE chiakey_fixture_lexicon)

    add_executable(chiakey_unit_tests
        Tests/Unit/Utf8Test.cpp
        Tests/Unit/KeyMappingTest.cpp
        Tests/Unit/SessionTest.cpp
        Tests/Unit/HostConfigTest.cpp
        Tests/Unit/RealLexiconTest.cpp)
    target_link_libraries(chiakey_unit_tests PRIVATE
        chiakey_linux_session chiakey_linux_config chiakey_fixture_lexicon
        GTest::gtest GTest::gtest_main)
    target_compile_options(chiakey_unit_tests PRIVATE ${CHIAKEY_HOST_WARNINGS})
    # each test case is its own ctest test; CHIAKEY_TEST_LEXICON_DB in the
    # environment adds the cases that need a release lexicon
    gtest_discover_tests(chiakey_unit_tests DISCOVERY_MODE PRE_TEST)
endif()

# --- packages: .deb on Debian and Ubuntu, .rpm on Fedora ------------------------
# The programs depend on the library versions of the system they were built
# on, so each distribution release gets its own, named for it:
#   ibus-chiakey_2.1.0_ubuntu24.04_amd64.deb, fcitx5-chiakey_2.1.0_fedora45_x86_64.rpm
# `cpack` makes those (components ibus and fcitx5). The lexicon is
# Packaging/make-data-package.sh's: one chiakey-data package for every
# release of a distribution family, versioned by the lexicon.
set(CHIAKEY_PACKAGE_DISTRO "" CACHE STRING
    "Distribution in the package file names (default: ID and VERSION_ID from /etc/os-release)")
set(_distro "${CHIAKEY_PACKAGE_DISTRO}")
if(NOT _distro AND EXISTS /etc/os-release)
    file(STRINGS /etc/os-release _os_id REGEX "^ID=")
    file(STRINGS /etc/os-release _os_version REGEX "^VERSION_ID=")
    string(REGEX REPLACE "^ID=\"?([^\"]*)\"?$" "\\1" _os_id "${_os_id}")
    string(REGEX REPLACE "^VERSION_ID=\"?([^\"]*)\"?$" "\\1" _os_version "${_os_version}")
    set(_distro "${_os_id}${_os_version}")
endif()

# the lexicon the data package carries, which the programs need at least
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../../../Packaging/LexiconV2/bundled-package.env"
    _lexicon_tag REGEX "^LEXICON_V2_TAG=")
string(REGEX REPLACE "^LEXICON_V2_TAG=" "" CHIAKEY_DATA_VERSION "${_lexicon_tag}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/data-version.txt" "${CHIAKEY_DATA_VERSION}\n")

set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_CONTACT "ChiaKey contributors <https://github.com/chiakich/ChiaKey>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "ChiaKey Smart Bopomofo input method")
set(CPACK_PACKAGING_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")
set(_components "")
if(CHIAKEY_IBUS)
    list(APPEND _components ibus)
endif()
if(CHIAKEY_FCITX5)
    list(APPEND _components fcitx5)
endif()
set(CPACK_COMPONENTS_ALL ${_components})

if(EXISTS /etc/debian_version)
    set(CPACK_GENERATOR DEB)
else()
    set(CPACK_GENERATOR RPM)
endif()

# .deb
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_DEBIAN_PACKAGE_SECTION utils)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/chiakich/ChiaKey")
set(CPACK_DEBIAN_IBUS_PACKAGE_NAME ibus-chiakey)
set(CPACK_DEBIAN_IBUS_PACKAGE_DEPENDS "ibus, chiakey-data (>= ${CHIAKEY_DATA_VERSION})")
set(CPACK_DEBIAN_IBUS_DESCRIPTION
    "ChiaKey Smart Bopomofo input method for IBus\n 千秋輸入法：Yahoo! 奇摩輸入法 / KeyKey 的智慧注音引擎，以 IBus 輸入法引擎執行。")
set(CPACK_DEBIAN_FCITX5_PACKAGE_NAME fcitx5-chiakey)
set(CPACK_DEBIAN_FCITX5_PACKAGE_DEPENDS "fcitx5, chiakey-data (>= ${CHIAKEY_DATA_VERSION})")
# what typing in GTK and Qt apps and choosing Fcitx need; skipped where a
# release does not have one
set(CPACK_DEBIAN_FCITX5_PACKAGE_RECOMMENDS
    "fcitx5-frontend-gtk3, fcitx5-frontend-gtk4, fcitx5-frontend-qt5, fcitx5-frontend-qt6, fcitx5-config-qt, im-config")
set(CPACK_DEBIAN_FCITX5_DESCRIPTION
    "ChiaKey Smart Bopomofo input method for Fcitx 5\n 千秋輸入法：Yahoo! 奇摩輸入法 / KeyKey 的智慧注音引擎，以 Fcitx 5 輸入法執行。")
find_program(DPKG_EXECUTABLE dpkg)
set(_deb_arch amd64)
if(DPKG_EXECUTABLE)
    execute_process(COMMAND "${DPKG_EXECUTABLE}" --print-architecture
        OUTPUT_VARIABLE _deb_arch OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()

# .rpm; library dependencies come from rpm's own scan (AUTOREQ)
set(CPACK_RPM_COMPONENT_INSTALL ON)
set(CPACK_RPM_PACKAGE_LICENSE "BSD")
set(CPACK_RPM_PACKAGE_RELEASE 1)
set(CPACK_RPM_PACKAGE_URL "https://github.com/chiakich/ChiaKey")
set(CPACK_RPM_PACKAGE_GROUP "System Environment/Libraries")
set(CPACK_RPM_IBUS_PACKAGE_NAME ibus-chiakey)
set(CPACK_RPM_IBUS_PACKAGE_REQUIRES "ibus, chiakey-data >= ${CHIAKEY_DATA_VERSION}")
set(CPACK_RPM_IBUS_PACKAGE_SUMMARY "ChiaKey Smart Bopomofo input method for IBus")
set(CPACK_RPM_IBUS_PACKAGE_DESCRIPTION
    "千秋輸入法：Yahoo! 奇摩輸入法 / KeyKey 的智慧注音引擎，以 IBus 輸入法引擎執行。")
set(CPACK_RPM_FCITX5_PACKAGE_NAME fcitx5-chiakey)
set(CPACK_RPM_FCITX5_PACKAGE_REQUIRES "fcitx5, chiakey-data >= ${CHIAKEY_DATA_VERSION}")
set(CPACK_RPM_FCITX5_PACKAGE_SUMMARY "ChiaKey Smart Bopomofo input method for Fcitx 5")
set(CPACK_RPM_FCITX5_PACKAGE_DESCRIPTION
    "千秋輸入法：Yahoo! 奇摩輸入法 / KeyKey 的智慧注音引擎，以 Fcitx 5 輸入法執行。")
# directories the filesystem, ibus and fcitx5 packages own
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/libexec /usr/share/ibus /usr/share/ibus/component
    "${CHIAKEY_FCITX5_ADDON_DIR}" "${CHIAKEY_FCITX5_DATA_DIR}"
    "${CHIAKEY_FCITX5_DATA_DIR}/addon" "${CHIAKEY_FCITX5_DATA_DIR}/inputmethod")
set(_rpm_arch "${CMAKE_SYSTEM_PROCESSOR}")

foreach(_component ${_components})
    string(TOUPPER "${_component}" _upper)
    if(_component STREQUAL ibus)
        set(_name ibus-chiakey)
    else()
        set(_name fcitx5-chiakey)
    endif()
    if(_distro)
        set(CPACK_DEBIAN_${_upper}_FILE_NAME "${_name}_${PROJECT_VERSION}_${_distro}_${_deb_arch}.deb")
        set(CPACK_RPM_${_component}_FILE_NAME "${_name}_${PROJECT_VERSION}_${_distro}_${_rpm_arch}.rpm")
        set(CPACK_RPM_${_upper}_FILE_NAME "${_name}_${PROJECT_VERSION}_${_distro}_${_rpm_arch}.rpm")
    else()
        set(CPACK_DEBIAN_${_upper}_FILE_NAME DEB-DEFAULT)
        set(CPACK_RPM_${_upper}_FILE_NAME RPM-DEFAULT)
    endif()
endforeach()
include(CPack)
