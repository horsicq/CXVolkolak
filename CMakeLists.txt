cmake_minimum_required(VERSION 3.21)

project(CXVolkolak
    VERSION 0.1.0
    DESCRIPTION "Identify packed executables and unpack them with emulator scripts"
    LANGUAGES C)

include(GNUInstallDirs)
include(CTest)

# Compile only the optional format streams used by this application.
if(NOT TARGET xxfclib::xxfclib)
    set(XXFC_ENABLE_STREAM_DATASTRUCTS OFF)
    set(XXFC_ENABLE_STREAM_IMPORT OFF)
    set(XXFC_ENABLE_STREAM_EXPORT OFF)
    set(XXFC_ENABLE_STREAM_RESOURCES ON)
    set(XXFC_ENABLE_STREAM_METADATA OFF)
    set(XXFC_ENABLE_STREAM_SYMBOLS OFF)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CXVOLKOLAK_PRIVATE_SAMPLES "" CACHE PATH "Local private fixture root for CXVolkolak CTests")

set(CXVOLKOLAK_ENABLE_PRIVATE_FIXTURES OFF)
if(BUILD_TESTING AND CXVOLKOLAK_PRIVATE_SAMPLES AND EXISTS "${CXVOLKOLAK_PRIVATE_SAMPLES}/volkolak-unpackme-fixtures.json")
    set(CXVOLKOLAK_ENABLE_PRIVATE_FIXTURES ON)
endif()

option(CXVOLKOLAK_BUILD_CONSOLE "Build the command-line frontend" ON)
option(CXVOLKOLAK_BUILD_TUI "Build the interactive terminal frontend" ON)
option(CXVOLKOLAK_BUILD_GUI "Build the native desktop frontend" ON)
if(NOT CXVOLKOLAK_BUILD_CONSOLE AND NOT CXVOLKOLAK_BUILD_TUI AND NOT CXVOLKOLAK_BUILD_GUI)
    message(FATAL_ERROR "Enable at least one CXVolkolak frontend")
endif()

function(cxvolkolak_configure target)
    target_compile_features(${target} PRIVATE c_std_11)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(UNIX)
            target_compile_definitions(${target} PRIVATE _POSIX_C_SOURCE=200809L)
        endif()
    endif()
endfunction()

get_filename_component(_cxv_dependency_root "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.gitmodules")
    set(_cxv_dependency_root "${CMAKE_CURRENT_SOURCE_DIR}/dep")
elseif(IS_DIRECTORY "${_cxv_dependency_root}/_mylibs")
    string(APPEND _cxv_dependency_root "/_mylibs")
endif()

foreach(_dependency cdisasm xxfclib xxbyte xxemul xxdebug xxdebugscript)
    string(TOUPPER "${_dependency}" _dependency_upper)
    set(CXVOLKOLAK_${_dependency_upper}_SOURCE_DIR "${_cxv_dependency_root}/${_dependency}"
        CACHE PATH "Path to the ${_dependency} source checkout")
    if(NOT TARGET ${_dependency}::${_dependency} AND
       NOT EXISTS "${CXVOLKOLAK_${_dependency_upper}_SOURCE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR
            "${_dependency} was not found. Initialize the Git submodules or set CXVOLKOLAK_${_dependency_upper}_SOURCE_DIR to its checkout.")
    endif()
endforeach()
unset(_dependency)
unset(_dependency_upper)

# Keep dependency settings local to this function. Existing targets supplied
# by a parent project are reused, and nothing is downloaded.
function(cxvolkolak_add_dependencies)
    set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)

    # xxfclib also uses cdisasm. Configure the shared decoder target first,
    # including the instruction families needed by xxemul.
    if(NOT TARGET cdisasm::cdisasm)
        set(CDISASM_BUILD_SHARED_LIBS OFF)
        set(CDISASM_BUILD_EXAMPLES OFF)
        set(CDISASM_BUILD_FUZZERS OFF)
        set(CDISASM_BUILD_PACKAGE_TESTS OFF)
        set(CDISASM_VERIFY_GENERATED OFF)
        set(USE_ARCH_X86 ON)
        set(USE_ARCH_ARM ON)
        set(USE_DISASM_FORMAT ON)
        set(USE_EXTRA_OPCODES ON)
        add_subdirectory("${CXVOLKOLAK_CDISASM_SOURCE_DIR}"
            "${CMAKE_CURRENT_BINARY_DIR}/deps/cdisasm" EXCLUDE_FROM_ALL)
    endif()

    if(NOT TARGET xxfclib::xxfclib)
        set(XXFC_BUILD_PROFILE native_emul)
        set(XXFC_EMUL_DEBUGSCRIPT ON)
        set(XXFC_EMUL_WIDGETS ON)
        set(XXFC_EMUL_DIE ON)
        set(XXFC_EMUL_READERS msdos windows win16 elf darwin amigaos)
        set(XXFC_BUILD_BOTH OFF)
        set(XXFC_BUILD_DIE_ENGINE OFF)
        set(XXFC_BUILD_TESTS OFF)
        set(XXFC_BUILD_DISASM_TESTS OFF)
        set(XXFC_BUILD_SCAN_TESTS OFF)
        set(XXFC_BUILD_SAMPLES OFF)
        add_subdirectory("${CXVOLKOLAK_XXFCLIB_SOURCE_DIR}"
            "${CMAKE_CURRENT_BINARY_DIR}/deps/xxfclib" EXCLUDE_FROM_ALL)
    endif()

    # Add xxbyte independently so it is available even when both optional
    # bytecode backends in xxemul are disabled.
    if(NOT TARGET xxbyte::xxbyte)
        if(NOT DEFINED XXBYTE_FAMILIES)
            set(XXBYTE_FAMILIES dex)
        endif()
        set(XXBYTE_BUILD_CLI OFF)
        set(XXBYTE_BUILD_TESTS OFF)
        set(XXBYTE_INSTALL OFF)
        add_subdirectory("${CXVOLKOLAK_XXBYTE_SOURCE_DIR}"
            "${CMAKE_CURRENT_BINARY_DIR}/deps/xxbyte" EXCLUDE_FROM_ALL)
    endif()

    if(NOT TARGET xxemul::xxemul)
        set(XXEMUL_BUILD_CLI OFF)
        set(XXEMUL_BUILD_VIEWER OFF)
        set(XXEMUL_BUILD_TESTS OFF)
        add_subdirectory("${CXVOLKOLAK_XXEMUL_SOURCE_DIR}"
            "${CMAKE_CURRENT_BINARY_DIR}/deps/xxemul" EXCLUDE_FROM_ALL)
    endif()
    if(NOT TARGET xxdebug::xxdebug)
        set(XXDEBUG_BUILD_TOOLS OFF)
        set(XXDEBUG_BUILD_TESTS OFF)
        set(XXDEBUG_WITH_EMUL ON)
        add_subdirectory("${CXVOLKOLAK_XXDEBUG_SOURCE_DIR}"
            "${CMAKE_CURRENT_BINARY_DIR}/deps/xxdebug" EXCLUDE_FROM_ALL)
    endif()
    if(NOT TARGET xxdebugscript::xxdebugscript)
        set(XXDEBUGSCRIPT_BUILD_TOOLS ${CXVOLKOLAK_ENABLE_PRIVATE_FIXTURES})
        set(XXDEBUGSCRIPT_BUILD_TESTS OFF)
        set(XXDEBUGSCRIPT_INSTALL OFF)
        set(XXDEBUGSCRIPT_WITH_XXDEBUG ON)
        set(XXDEBUGSCRIPT_WITH_XXEMUL ON)
        add_subdirectory("${CXVOLKOLAK_XXDEBUGSCRIPT_SOURCE_DIR}"
            "${CMAKE_CURRENT_BINARY_DIR}/deps/xxdebugscript" EXCLUDE_FROM_ALL)
    endif()
endfunction()
cxvolkolak_add_dependencies()

add_library(cxvolkolak_core STATIC src/app.c src/app.h src/workflow.c src/scan_view.c src/scan_view.h src/unpack_summary.c src/unpack_summary.h)
target_include_directories(cxvolkolak_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(cxvolkolak_core PRIVATE CXVOLKOLAK_VERSION="${CXVolkolak_VERSION}")
set(CXVOLKOLAK_DIE_DB "${_cxv_dependency_root}/Detect-It-Easy/db"
    CACHE PATH "Detect It Easy signature database")
if(NOT IS_DIRECTORY "${CXVOLKOLAK_DIE_DB}")
    message(FATAL_ERROR "Set CXVOLKOLAK_DIE_DB to the Detect It Easy db directory")
endif()
target_compile_definitions(cxvolkolak_core PRIVATE
    CXVOLKOLAK_SOURCE_DB="${CXVOLKOLAK_DIE_DB}"
    CXVOLKOLAK_SOURCE_SCRIPTS="${CXVOLKOLAK_XXDEBUGSCRIPT_SOURCE_DIR}/debugscripts"
    CXVOLKOLAK_DATA_DIR="${CMAKE_INSTALL_DATADIR}/CXVolkolak")
target_link_libraries(cxvolkolak_core PUBLIC
    cdisasm::cdisasm
    xxemul::xxemul
    xxbyte::xxbyte
    xxdebug::xxdebug
    xxdebugscript::xxdebugscript
    xxfclib::xxfclib)
cxvolkolak_configure(cxvolkolak_core)

if(BUILD_TESTING)
    add_executable(CXVolkolakRouteTests tests/test_die_routes.c)
    target_link_libraries(CXVolkolakRouteTests PRIVATE xxdebugscript::xxdebugscript)
    cxvolkolak_configure(CXVolkolakRouteTests)
    add_test(NAME CXVolkolak.DieRoutes COMMAND CXVolkolakRouteTests)
    add_executable(CXVolkolakCompanionTests tests/test_companion.c)
    target_link_libraries(CXVolkolakCompanionTests PRIVATE cxvolkolak_core)
    cxvolkolak_configure(CXVolkolakCompanionTests)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/companion-test")
    add_test(NAME CXVolkolak.Companion COMMAND CXVolkolakCompanionTests "${CMAKE_CURRENT_BINARY_DIR}/companion-test")
endif()

set(CXVOLKOLAK_PRIVATE_WIN32 "" CACHE FILEPATH "Optional CXWindowsEmulator for private installer fixtures")
set(CXVOLKOLAK_PRIVATE_WIN16 "" CACHE FILEPATH "Optional CXWindows16Emulator for private installer fixtures")
set(CXVOLKOLAK_PRIVATE_DOS "" CACHE FILEPATH "Optional CXMSDOSEmulator for private DOS SFX fixtures")

set(_cxv_frontends)
if(CXVOLKOLAK_BUILD_CONSOLE)
    add_executable(CXVolkolak src/main.c)
    target_link_libraries(CXVolkolak PRIVATE cxvolkolak_core)
    cxvolkolak_configure(CXVolkolak)
    list(APPEND _cxv_frontends CXVolkolak)
    if(BUILD_TESTING AND CXVOLKOLAK_PRIVATE_SAMPLES)
        find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
        if(EXISTS "${CXVOLKOLAK_PRIVATE_SAMPLES}/os2/hobbes/bzip-1-0-2-os2/bzip2.exe")
            add_test(NAME CXVolkolak.PrivateOS2Scan COMMAND "${CMAKE_COMMAND}"
                "-DPROGRAM=$<TARGET_FILE:CXVolkolak>"
                "-DSAMPLES=${CXVOLKOLAK_PRIVATE_SAMPLES}"
                "-DDIE_DATABASE=${CXVOLKOLAK_DIE_DB}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/private_os2_scan.cmake")
            set_tests_properties(CXVolkolak.PrivateOS2Scan PROPERTIES LABELS "private;os2" TIMEOUT 60)
            if(TARGET xxdebugscript_cli)
                add_dependencies(CXVolkolak xxdebugscript_cli)
                foreach(_cxv_lx_format IN ITEMS auto lx)
                    add_test(NAME CXVolkolak.PrivateOS2Script_${_cxv_lx_format} COMMAND "$<TARGET_FILE:xxdebugscript_cli>"
                        --emul --format ${_cxv_lx_format} --script "${CXVOLKOLAK_XXDEBUGSCRIPT_SOURCE_DIR}/debugscripts/OS2/test_lx_entry.ds"
                        "${CXVOLKOLAK_PRIVATE_SAMPLES}/os2/hobbes/bzip-1-0-2-os2/bzip2.exe")
                    set_tests_properties(CXVolkolak.PrivateOS2Script_${_cxv_lx_format} PROPERTIES
                        LABELS "private;os2" TIMEOUT 30 PASS_REGULAR_EXPRESSION "TEST_PASS: OS/2 LX entry")
                endforeach()
            endif()
        endif()
        if(EXISTS "${CXVOLKOLAK_PRIVATE_SAMPLES}/amiga/aminet/ChsCrunch-fixtures/dfree.chs")
            add_test(NAME CXVolkolak.PrivateAmigaScan COMMAND "${CMAKE_COMMAND}"
                "-DPROGRAM=$<TARGET_FILE:CXVolkolak>"
                "-DSAMPLES=${CXVOLKOLAK_PRIVATE_SAMPLES}"
                "-DDIE_DATABASE=${CXVOLKOLAK_DIE_DB}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/private_amiga_scan.cmake")
            set_tests_properties(CXVolkolak.PrivateAmigaScan PROPERTIES LABELS "private;amiga" TIMEOUT 180)
            if(TARGET xxdebugscript_cli)
                add_dependencies(CXVolkolak xxdebugscript_cli)
                add_test(NAME CXVolkolak.PrivateAmigaScript COMMAND "$<TARGET_FILE:xxdebugscript_cli>"
                    --emul --script "${CXVOLKOLAK_XXDEBUGSCRIPT_SOURCE_DIR}/debugscripts/Amiga/test_hunk_dfree.ds"
                    "${CXVOLKOLAK_PRIVATE_SAMPLES}/amiga/aminet/dfree/dfree")
                set_tests_properties(CXVolkolak.PrivateAmigaScript PROPERTIES
                    LABELS "private;amiga" TIMEOUT 60
                    PASS_REGULAR_EXPRESSION "TEST_PASS: M68K named registers verified")
                add_test(NAME CXVolkolak.PrivateAmigaRun COMMAND "$<TARGET_FILE:xxdebugscript_cli>"
                    --emul --capture --script "${CXVOLKOLAK_XXDEBUGSCRIPT_SOURCE_DIR}/debugscripts/Amiga/test_hunk_dfree_run.ds"
                    "${CXVOLKOLAK_PRIVATE_SAMPLES}/amiga/aminet/dfree/dfree")
                set_tests_properties(CXVolkolak.PrivateAmigaRun PROPERTIES
                    LABELS "private;amiga" TIMEOUT 60
                    PASS_REGULAR_EXPRESSION "USAGE: dfree")
            endif()
        endif()
        set(_cxv_private_emulators)
        if(CXVOLKOLAK_PRIVATE_WIN32)
            list(APPEND _cxv_private_emulators --emulator "windows=${CXVOLKOLAK_PRIVATE_WIN32}")
        endif()
        if(CXVOLKOLAK_PRIVATE_WIN16)
            list(APPEND _cxv_private_emulators --emulator "win16=${CXVOLKOLAK_PRIVATE_WIN16}")
        endif()
        if(CXVOLKOLAK_PRIVATE_DOS)
            list(APPEND _cxv_private_emulators --emulator "dos=${CXVOLKOLAK_PRIVATE_DOS}")
        endif()
        add_test(NAME CXVolkolak.PrivateCorpus COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/private_corpus.py"
            --program "$<TARGET_FILE:CXVolkolak>"
            --database "${CXVOLKOLAK_DIE_DB}"
            --scripts "${CXVOLKOLAK_XXDEBUGSCRIPT_SOURCE_DIR}/debugscripts"
            --samples "${CXVOLKOLAK_PRIVATE_SAMPLES}" ${_cxv_private_emulators}
            --work "${CMAKE_CURRENT_BINARY_DIR}/private-corpus"
            --report "${CMAKE_CURRENT_BINARY_DIR}/private-corpus/results.json")
        set_tests_properties(CXVolkolak.PrivateCorpus PROPERTIES LABELS private TIMEOUT 1500)
        if(CXVOLKOLAK_ENABLE_PRIVATE_FIXTURES AND TARGET xxdebugscript_cli)
            add_dependencies(CXVolkolak xxdebugscript_cli)
            add_test(NAME CXVolkolak.PrivateFixtures COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/private_corpus.py"
                --program "$<TARGET_FILE:CXVolkolak>"
                --database "${CXVOLKOLAK_DIE_DB}"
                --scripts "${CXVOLKOLAK_XXDEBUGSCRIPT_SOURCE_DIR}/debugscripts"
                --samples "${CXVOLKOLAK_PRIVATE_SAMPLES}" ${_cxv_private_emulators}
                --tier fixtures --script-runner "$<TARGET_FILE:xxdebugscript_cli>"
                --work "${CMAKE_CURRENT_BINARY_DIR}/private-fixtures"
                --report "${CMAKE_CURRENT_BINARY_DIR}/private-fixtures/results.json")
            set_tests_properties(CXVolkolak.PrivateFixtures PROPERTIES LABELS "private;fixtures" TIMEOUT 1500)
        endif()
    endif()
    set(_cxv_fixtures "${CXVOLKOLAK_XXDEBUG_SOURCE_DIR}/tests/fixtures/bin")
    if(BUILD_TESTING AND EXISTS "${_cxv_fixtures}/test_trace32_upx.exe" AND
       EXISTS "${_cxv_fixtures}/test_trace32.exe")
        add_test(NAME CXVolkolak.ScanAndUnpack COMMAND "${CMAKE_COMMAND}"
            "-DPROGRAM=$<TARGET_FILE:CXVolkolak>" "-DFIXTURES=${_cxv_fixtures}"
            "-DDIE_DATABASE=${CXVOLKOLAK_DIE_DB}"
            "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/scan_unpack.cmake")
    endif()
    set(_cxv_macho_fixtures "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/macho")
    if(BUILD_TESTING)
        add_test(NAME CXVolkolak.MachOUpxUnpack COMMAND "${CMAKE_COMMAND}"
            "-DPROGRAM=$<TARGET_FILE:CXVolkolak>" "-DFIXTURES=${_cxv_macho_fixtures}"
            "-DDIE_DATABASE=${CXVOLKOLAK_DIE_DB}"
            "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/macho_upx_unpack.cmake")
        set_tests_properties(CXVolkolak.MachOUpxUnpack PROPERTIES LABELS smoke TIMEOUT 600)
    endif()
endif()

if(CXVOLKOLAK_BUILD_TUI OR CXVOLKOLAK_BUILD_GUI)
    set(CXVOLKOLAK_XXWIDGETS_SOURCE_DIR "${_cxv_dependency_root}/xxwidgets"
        CACHE PATH "Path to the xxwidgets source checkout")
    if(NOT TARGET xxwidgets::xxwidgets)
        if(NOT EXISTS "${CXVOLKOLAK_XXWIDGETS_SOURCE_DIR}/CMakeLists.txt")
            message(FATAL_ERROR
                "GUI/TUI require xxwidgets. Set CXVOLKOLAK_XXWIDGETS_SOURCE_DIR to its checkout.")
        endif()
        function(cxvolkolak_add_widgets)
            set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
            set(BUILD_SHARED_LIBS OFF)
            set(XXWIDGETS_BUILD_EXAMPLES OFF)
            set(XXWIDGETS_BUILD_TESTS OFF)
            set(XXWIDGETS_BUILD_SETTINGS OFF)
            set(XXWIDGETS_BUILD_INSPECTORS OFF)
            set(XXWIDGETS_XXFCLIB_DIR "${CXVOLKOLAK_XXFCLIB_SOURCE_DIR}")
            if(NOT CXVOLKOLAK_BUILD_GUI)
                # TUI-only builds do not need AppKit, GTK, or Win32 widgets.
                set(XXWIDGETS_NATIVE_BACKEND none)
            elseif(DEFINED XXWIDGETS_NATIVE_BACKEND)
                string(TOLOWER "${XXWIDGETS_NATIVE_BACKEND}" _native_backend)
                if(_native_backend STREQUAL "none")
                    message(FATAL_ERROR "CXVolkolak GUI requires a native xxwidgets backend")
                endif()
            endif()
            add_subdirectory("${CXVOLKOLAK_XXWIDGETS_SOURCE_DIR}"
                "${CMAKE_CURRENT_BINARY_DIR}/deps/xxwidgets" EXCLUDE_FROM_ALL)
        endfunction()
        cxvolkolak_add_widgets()
    endif()

    # The About picture (Detect It Easy's), embedded for every platform.
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cxvolkolak_about_image.c"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/src/images/about.png"
            "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/cxvolkolak_about_image.c" -DNAME=cxvolkolak_about_png
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/images/about.png" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake"
        VERBATIM)
    set(_cxv_about_sources "${CMAKE_CURRENT_BINARY_DIR}/cxvolkolak_about_image.c" src/about_png.c src/about_png.h)
    # The GUI keeps Recent files in xxfclib settings, which xxfclib's
    # native_emul profile leaves out: build just the settings store here.
    set(_cxv_settings_dir "${CXVOLKOLAK_XXFCLIB_SOURCE_DIR}/src/settings")
    set(_cxv_settings_sources
        "${_cxv_settings_dir}/xx_settings.c"
        "${_cxv_settings_dir}/xx_settings_ini.c"
        "${_cxv_settings_dir}/xx_settings_value.c"
        "${CXVOLKOLAK_XXFCLIB_SOURCE_DIR}/src/global/xx_settings_global.c")
    if(WIN32)
        list(APPEND _cxv_settings_sources "${_cxv_settings_dir}/platforms/xx_settings_file_windows.c" "${_cxv_settings_dir}/platforms/xx_settings_windows.c")
    elseif(APPLE)
        list(APPEND _cxv_settings_sources "${_cxv_settings_dir}/platforms/xx_settings_file_posix.c" "${_cxv_settings_dir}/platforms/xx_settings_macos.c")
    else()
        list(APPEND _cxv_settings_sources "${_cxv_settings_dir}/platforms/xx_settings_file_posix.c" "${_cxv_settings_dir}/platforms/xx_settings_posix.c")
    endif()
    add_library(cxvolkolak_settings STATIC ${_cxv_settings_sources})
    target_link_libraries(cxvolkolak_settings PUBLIC xxfclib::xxfclib)
    if(APPLE)
        target_link_libraries(cxvolkolak_settings PUBLIC "-framework CoreFoundation")
    endif()
    add_library(cxvolkolak_ui STATIC src/ui.c src/ui.h ${_cxv_about_sources})
    target_link_libraries(cxvolkolak_ui PUBLIC cxvolkolak_core xxwidgets::xxwidgets cxvolkolak_settings)
    if(WIN32)
        target_link_libraries(cxvolkolak_ui PUBLIC shell32)
    endif()
    cxvolkolak_configure(cxvolkolak_ui)

    # XVolkolak's application icon: Contents/Resources in the macOS bundle,
    # icon resource 1 in the Windows executables (res/, src/cxvolkolak.rc).
    set(_cxv_icon_icns "${CMAKE_CURRENT_SOURCE_DIR}/res/macos/cxvolkolak.icns")
    set(_cxv_icon_rc)
    if(WIN32)
        set(_cxv_icon_rc src/cxvolkolak.rc)
        set_property(SOURCE src/cxvolkolak.rc APPEND PROPERTY OBJECT_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/res/windows/cxvolkolak.ico")
    endif()

    if(CXVOLKOLAK_BUILD_TUI)
        add_executable(CXVolkolakTUI src/tui.c ${_cxv_icon_rc})
        target_link_libraries(CXVolkolakTUI PRIVATE cxvolkolak_ui)
        cxvolkolak_configure(CXVolkolakTUI)
        list(APPEND _cxv_frontends CXVolkolakTUI)
    endif()
    if(CXVOLKOLAK_BUILD_GUI)
        add_executable(CXVolkolakGUI WIN32 MACOSX_BUNDLE src/gui.c ${_cxv_icon_rc})
        if(APPLE)
            target_sources(CXVolkolakGUI PRIVATE "${_cxv_icon_icns}")
            set_source_files_properties("${_cxv_icon_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        endif()
        target_link_libraries(CXVolkolakGUI PRIVATE cxvolkolak_ui)
        set_target_properties(CXVolkolakGUI PROPERTIES
            MACOSX_BUNDLE_ICON_FILE "cxvolkolak.icns"
            MACOSX_BUNDLE_BUNDLE_NAME "CXVolkolak"
            MACOSX_BUNDLE_GUI_IDENTIFIER "org.horsicq.CXVolkolak"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${CXVolkolak_VERSION}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${CXVolkolak_VERSION}")
        cxvolkolak_configure(CXVolkolakGUI)
        list(APPEND _cxv_frontends CXVolkolakGUI)
        if(BUILD_TESTING AND CXVOLKOLAK_PRIVATE_SAMPLES)
            # Private GUI smoke test. CXVolkolakGUISmoke is a test-only GUI with the
            # driver in ui.c compiled in. It opens the real native window, so it
            # needs a desktop session. Not installed.
            add_executable(CXVolkolakGUISmoke WIN32 MACOSX_BUNDLE src/gui.c src/ui.c src/ui.h ${_cxv_about_sources})
            target_compile_definitions(CXVolkolakGUISmoke PRIVATE CXVOLKOLAK_UI_SMOKE)
            # More GUI scenarios, kept with the private tests: ui.c includes
            # the file into the smoke driver when it is there.
            set(_cxv_gui_scenarios "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/gui_smoke_scenarios.c")
            if(EXISTS "${_cxv_gui_scenarios}")
                target_compile_definitions(CXVolkolakGUISmoke PRIVATE "CXVOLKOLAK_UI_SMOKE_SCENARIOS=\"${_cxv_gui_scenarios}\"")
                set_property(SOURCE src/ui.c TARGET_DIRECTORY CXVolkolakGUISmoke APPEND PROPERTY OBJECT_DEPENDS "${_cxv_gui_scenarios}")
            endif()
            target_link_libraries(CXVolkolakGUISmoke PRIVATE cxvolkolak_core xxwidgets::xxwidgets cxvolkolak_settings)
            if(WIN32)
                target_link_libraries(CXVolkolakGUISmoke PRIVATE shell32)
            endif()
            set_target_properties(CXVolkolakGUISmoke PROPERTIES
                MACOSX_BUNDLE_BUNDLE_NAME "CXVolkolakGUISmoke"
                MACOSX_BUNDLE_GUI_IDENTIFIER "org.horsicq.CXVolkolak.GUISmoke")
            cxvolkolak_configure(CXVolkolakGUISmoke)
            add_test(NAME CXVolkolak.PrivateGUIMachOUpx COMMAND "${CMAKE_COMMAND}"
                "-DPROGRAM=$<TARGET_FILE:CXVolkolakGUISmoke>"
                "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/macho"
                "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/private_gui_macho_upx.cmake")
            set_tests_properties(CXVolkolak.PrivateGUIMachOUpx PROPERTIES
                LABELS "private;gui;macho" TIMEOUT 900 RUN_SERIAL TRUE)
            # The About button and its modal dialog.
            add_test(NAME CXVolkolak.PrivateGUIAbout COMMAND "${CMAKE_COMMAND}"
                "-DPROGRAM=$<TARGET_FILE:CXVolkolakGUISmoke>"
                "-DVERSION=${CXVolkolak_VERSION}"
                "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/private_gui_about.cmake")
            set_tests_properties(CXVolkolak.PrivateGUIAbout PROPERTIES
                LABELS "private;gui" TIMEOUT 300 RUN_SERIAL TRUE)
            # The DIE scan result widget: tree nodes, colours, file information
            # row, report and the scan flags.
            add_test(NAME CXVolkolak.PrivateGUIScanView COMMAND "${CMAKE_COMMAND}"
                "-DPROGRAM=$<TARGET_FILE:CXVolkolakGUISmoke>"
                "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/macho"
                "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/private_gui_scan_view.cmake")
            set_tests_properties(CXVolkolak.PrivateGUIScanView PROPERTIES
                LABELS "private;gui" TIMEOUT 600 RUN_SERIAL TRUE)
            # One test per scenario in gui_smoke_scenarios.c, each with its own
            # script: layout, error paths, shortcuts and busy guards, the
            # Options dialog, the Log and report windows.
            foreach(_cxv_gui_case layout errors keys options log recent autoscan)
                set(_cxv_gui_script "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/private_gui_${_cxv_gui_case}.cmake")
                if(EXISTS "${_cxv_gui_scenarios}" AND EXISTS "${_cxv_gui_script}")
                    string(SUBSTRING "${_cxv_gui_case}" 0 1 _cxv_first)
                    string(SUBSTRING "${_cxv_gui_case}" 1 -1 _cxv_rest)
                    string(TOUPPER "${_cxv_first}" _cxv_first)
                    add_test(NAME CXVolkolak.PrivateGUI${_cxv_first}${_cxv_rest} COMMAND "${CMAKE_COMMAND}"
                        "-DPROGRAM=$<TARGET_FILE:CXVolkolakGUISmoke>"
                        "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/macho"
                        "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}"
                        -P "${_cxv_gui_script}")
                    set_tests_properties(CXVolkolak.PrivateGUI${_cxv_first}${_cxv_rest} PROPERTIES
                        LABELS "private;gui" TIMEOUT 600 RUN_SERIAL TRUE)
                endif()
            endforeach()
            # Private demo of the xxwidgets modal progress dialog (not installed):
            # CXVolkolakProgressDemo [--tui] [--auto] [--cancel-after MS] [FILE].
            # The demo's source is private; without it there is no demo.
            if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/private_tests/xxwidgets_progress_demo.c")
                add_executable(CXVolkolakProgressDemo MACOSX_BUNDLE private_tests/xxwidgets_progress_demo.c)
                target_link_libraries(CXVolkolakProgressDemo PRIVATE cxvolkolak_core xxwidgets::xxwidgets)
                set_target_properties(CXVolkolakProgressDemo PROPERTIES
                    MACOSX_BUNDLE_BUNDLE_NAME "CXVolkolakProgressDemo"
                    MACOSX_BUNDLE_GUI_IDENTIFIER "org.horsicq.CXVolkolak.ProgressDemo")
                cxvolkolak_configure(CXVolkolakProgressDemo)
            endif()
        endif()
    endif()
endif()

install(TARGETS ${_cxv_frontends}
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    BUNDLE DESTINATION .)
install(DIRECTORY "${CXVOLKOLAK_DIE_DB}/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/CXVolkolak/db"
    PATTERN ".vscode" EXCLUDE PATTERN ".git" EXCLUDE)
if(EXISTS "${CXVOLKOLAK_DIE_DB}/../LICENSE")
    install(FILES "${CXVOLKOLAK_DIE_DB}/../LICENSE"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/CXVolkolak" RENAME LICENSE-DIE)
endif()
install(DIRECTORY "${CXVOLKOLAK_XXDEBUGSCRIPT_SOURCE_DIR}/debugscripts/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/CXVolkolak/debugscripts"
    FILES_MATCHING PATTERN "*.ds" PATTERN "test_*.ds" EXCLUDE)
install(FILES README.md DESTINATION "${CMAKE_INSTALL_DOCDIR}")
# Linux and other freedesktop systems: the menu entry and its icons.
if(TARGET CXVolkolakGUI AND NOT WIN32 AND NOT APPLE)
    install(FILES res/linux/cxvolkolak.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    foreach(_cxv_icon_size 16 20 24 32 48 64 128 256 512)
        install(FILES "res/linux/hicolor/${_cxv_icon_size}x${_cxv_icon_size}/apps/cxvolkolak.png"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${_cxv_icon_size}x${_cxv_icon_size}/apps")
    endforeach()
    install(FILES res/linux/hicolor/scalable/apps/cxvolkolak.svg
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
endif()

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME CXVolkolak)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
include(CPack)
