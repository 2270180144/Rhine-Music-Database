# 无第三方 crate。直接编译静态库，隔离宿主、真机和模拟器的标准库。
find_program(RHINE_RUSTC rustc HINTS "$ENV{HOME}/.cargo/bin" REQUIRED)
set(dsp_archs ${CMAKE_OSX_ARCHITECTURES})
if(NOT dsp_archs)
    set(dsp_archs ${CMAKE_SYSTEM_PROCESSOR})
endif()
set(dsp_slices)
foreach(arch IN LISTS dsp_archs)
    if(arch STREQUAL "arm64")
        set(arch aarch64)
    endif()
    set(triple "${arch}-apple-darwin")
    if(IOS)
        set(triple "${arch}-apple-ios")
        if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator" AND arch STREQUAL "aarch64")
            string(APPEND triple "-sim")
        endif()
    endif()
    set(slice "${CMAKE_CURRENT_BINARY_DIR}/librhine_dsp_${triple}.a")
    add_custom_command(
        OUTPUT "${slice}"
        COMMAND "${RHINE_RUSTC}" --edition=2021 --crate-name rhine_dsp --crate-type staticlib
                -C panic=abort -O --target "${triple}" Qt/audio-dsp/lib.rs -o "${slice}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        DEPENDS Qt/audio-dsp/lib.rs vendor/flick/equalizer.rs vendor/flick/crossfeed.rs
                vendor/flick/fx.rs vendor/flick/dynamics.rs
        VERBATIM)
    list(APPEND dsp_slices "${slice}")
endforeach()
set(dsp_archive "${CMAKE_CURRENT_BINARY_DIR}/librhine_dsp.a")
add_custom_command(OUTPUT "${dsp_archive}" COMMAND xcrun lipo -create ${dsp_slices} -output "${dsp_archive}"
                   DEPENDS ${dsp_slices} VERBATIM)
add_custom_target(RhineDspArchive DEPENDS "${dsp_archive}")
add_library(RhineDsp STATIC IMPORTED)
set_target_properties(RhineDsp PROPERTIES IMPORTED_LOCATION "${dsp_archive}"
                                          INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/Qt/audio-dsp")
add_dependencies(RhineDsp RhineDspArchive)
