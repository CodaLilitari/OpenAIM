cmake_minimum_required(VERSION 3.18)
project(OpenAIM VERSION 5.9.3861 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(openaim_oscar STATIC
    src/oscar/md5.cpp
    src/oscar/oscar_wire.cpp
    src/oscar/oscar_session.cpp
)
target_include_directories(openaim_oscar PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/oscar
)
if(WIN32)
    target_link_libraries(openaim_oscar PUBLIC ws2_32)
endif()

if(WIN32)
    set(AIM_WIN32_FLAGS "")
    if(MINGW)
        set(AIM_WIN32_FLAGS "-static-libgcc" "-static-libstdc++" "-Wl,-Bstatic" "-lwinpthread" "-Wl,-Bdynamic")
    endif()

    function(add_aim_dll target_name out_name out_suffix src_file def_file)
        add_library(${target_name} SHARED ${src_file} ${def_file})
        set_target_properties(${target_name} PROPERTIES
            PREFIX ""
            OUTPUT_NAME "${out_name}"
            SUFFIX "${out_suffix}"
        )
        target_link_libraries(${target_name} PRIVATE openaim_oscar ole32 uuid user32 kernel32)
        if(MINGW)
            target_link_options(${target_name} PRIVATE "-Wl,--enable-stdcall-fixup" ${AIM_WIN32_FLAGS})
        endif()
    endfunction()

    # 15 rebuilt AIM 5.9.3861 DLLs & OCMs (69/69 exact ordinal+name PE export parity!)
    add_aim_dll(idlemon      "idlemon"      ".dll" src/modules/idlemon.cpp   src/modules/idlemon.def)
    add_aim_dll(chksign      "chksign"      ".dll" src/modules/chksign.cpp   src/modules/chksign.def)
    add_aim_dll(aimapi       "aimapi"       ".dll" src/modules/aimapi.cpp    src/modules/aimapi.def)
    add_aim_dll(aimtoday     "AIMToday"     ".dll" src/modules/aimtoday.cpp  src/modules/aimtoday.def)
    add_aim_dll(proto_ocm    "proto"        ".ocm" src/modules/proto_ocm.cpp src/modules/proto.def)
    add_aim_dll(admin_ocm    "Admin"        ".ocm" src/modules/ocm_basic.cpp src/modules/ocm_basic.def)
    add_aim_dll(oscmain_ocm  "oscmain"      ".ocm" src/modules/ocm_basic.cpp src/modules/ocm_basic.def)
    add_aim_dll(stats_ocm    "stats"        ".ocm" src/modules/ocm_basic.cpp src/modules/ocm_basic.def)
    add_aim_dll(coolbucky    "CoolBucky"    ".DLL" src/modules/cool_com.cpp  src/modules/cool_com.def)
    add_aim_dll(coolbos      "CoolBos"      ".DLL" src/modules/cool_com.cpp  src/modules/cool_com.def)
    add_aim_dll(coolpeer     "CoolPeer"     ".DLL" src/modules/cool_com.cpp  src/modules/cool_com.def)
    add_aim_dll(coolsocket   "CoolSocket"   ".DLL" src/modules/cool_com.cpp  src/modules/cool_com.def)
    add_aim_dll(coolhttp     "CoolHttp"     ".DLL" src/modules/cool_com.cpp  src/modules/cool_com.def)
    add_aim_dll(coolsos      "CoolSos"      ".DLL" src/modules/cool_com.cpp  src/modules/cool_com.def)
    add_aim_dll(aimcoresvcs  "AimCoreSvcs"  ".DLL" src/modules/cool_com.cpp  src/modules/cool_com.def)

    # Interactive classic AIM 5.9.3861 Win32 client (aim.exe)
    add_executable(aim WIN32 src/aim/aim.cpp src/aim/desktop.cpp src/aim/art.cpp src/aim/local_art.cpp
        src/aim/buddy_files.cpp src/aim/preferences.cpp src/aim/roster.rc src/aim/preferences.rc)
    target_link_libraries(aim PRIVATE openaim_oscar ws2_32 comctl32 user32 gdi32 shell32 ole32 windowscodecs uuid crypt32 comdlg32 advapi32)
    target_link_options(aim PRIVATE ${AIM_WIN32_FLAGS})
else()
    enable_testing()
    find_package(Threads REQUIRED)

    add_executable(openaim_cli src/cli/openaim_cli.cpp)
    target_link_libraries(openaim_cli PRIVATE openaim_oscar)

    add_executable(test_oscar tests/test_oscar.cpp)
    target_link_libraries(test_oscar PRIVATE openaim_oscar Threads::Threads)
    add_test(NAME test_oscar COMMAND test_oscar)
endif()

# Optional interactive regression fixture. No original media required.
if(WIN32)
    add_executable(test_art_setup EXCLUDE_FROM_ALL tests/test_art_setup.cpp)
    target_include_directories(test_art_setup PRIVATE src/aim)
    target_link_libraries(test_art_setup PRIVATE user32 comdlg32 advapi32)
    if(MINGW)
        # This per-user dialog fixture needs no installer privileges.
        target_sources(test_art_setup PRIVATE tests/test_art_setup.rc)
        target_include_directories(test_art_setup PRIVATE tests)
        target_link_options(test_art_setup PRIVATE -static)
    endif()
endif()
