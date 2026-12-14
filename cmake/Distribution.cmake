include_guard(GLOBAL)

# 渠道决定允许的组合。正式版本号、优化等级、预装插件清单各自独立。
set(RHINE_DISTRIBUTION "community" CACHE STRING "Distribution profile")
set_property(CACHE RHINE_DISTRIBUTION PROPERTY STRINGS community)
if(NOT RHINE_DISTRIBUTION STREQUAL "community")
    message(FATAL_ERROR "Unsupported RHINE_DISTRIBUTION: '${RHINE_DISTRIBUTION}'")
endif()

option(RHINE_ENABLE_UPDATER "Build the GitHub release updater" ON)
option(RHINE_ENABLE_SENTRY "Build the official Sentry SDK on supported platforms" ON)
option(RHINE_ENABLE_SQL_CACHE "Enable the QSQLITE disk cache when available" ON)
option(RHINE_ENABLE_D3D12_BACKEND "Build the Windows D3D12 backend and FidelityFX DX12" ${WIN32})
option(RHINE_ENABLE_FIDELITYFX "Build the vendored FidelityFX SDK (FSR3 host components and backends)" ON)

# 防止拼错的关闭值被 CMake 当作真值。
foreach(feature UPDATER SENTRY)
    string(TOUPPER "${RHINE_ENABLE_${feature}}" value)
    if(NOT value MATCHES "^(ON|YES|TRUE|Y|1|OFF|NO|FALSE|N|0)$")
        message(FATAL_ERROR "RHINE_ENABLE_${feature} must be ON or OFF")
    endif()
endforeach()
if(NOT (WIN32 OR APPLE))
    set(RHINE_ENABLE_SENTRY OFF)
endif()

# 打包只消费当前构建目录的有效值，不从环境或 CMakeCache 二次推断。
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/rhine-distribution.json"
     CONTENT "{
    \"profile\": \"${RHINE_DISTRIBUTION}\",
    \"updater\": $<IF:$<BOOL:${RHINE_ENABLE_UPDATER}>,true,false>,
    \"sentry\": $<IF:$<BOOL:${RHINE_ENABLE_SENTRY}>,true,false>
}
")
message(STATUS "Rhine ${RHINE_DISTRIBUTION}: updater=${RHINE_ENABLE_UPDATER}, sentry=${RHINE_ENABLE_SENTRY}")
