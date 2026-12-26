cmake_minimum_required(VERSION 3.20)
project(warppulse_host_contract_recon CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/W4 /permissive-)
endif()

set(WARPPULSE_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../warppulse_core/include")
set(WARPPULSE_METHODS "${CMAKE_CURRENT_SOURCE_DIR}/../warppulse_core/methods")

add_library(warppulse_host_contract STATIC
    "${WARPPULSE_METHODS}/Matrix4_InverseRigid.cpp"
    "${WARPPULSE_METHODS}/Matrix4_MatrixMultiply.cpp"
    "${WARPPULSE_METHODS}/Matrix4_MatrixTranspose.cpp"
    "${WARPPULSE_METHODS}/Matrix4_BuildEqualityMask.cpp"
    "${WARPPULSE_METHODS}/Matrix4_IsAllEqualMask.cpp"
    "${WARPPULSE_METHODS}/Matrix4_CopyRowsFromFloat4.cpp"
    "${WARPPULSE_METHODS}/Matrix4_ExtractProjectionScale_General.cpp"
    "${WARPPULSE_METHODS}/Matrix4_TryExtractProjectionScale_Fast.cpp"
    "${WARPPULSE_METHODS}/Helper_VectorAssignFill.cpp"
    "${WARPPULSE_METHODS}/WarpPulseCore_ctor.cpp"
    "${WARPPULSE_METHODS}/FeatureState_ctor.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_SetupShaderDescriptor.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_Init.cpp"
    "${WARPPULSE_METHODS}/FeatureRegistry_LookupOrCreate.cpp"
    "${WARPPULSE_METHODS}/FeatureRegistry_Grow.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_CreateFeature.cpp"
    "${WARPPULSE_METHODS}/Helper_GetOrCreateAppKey.cpp"
    "${WARPPULSE_METHODS}/HandleRegistry_Insert.cpp"
    "${WARPPULSE_METHODS}/AppRegistry_LookupOrCreate.cpp"
    "${WARPPULSE_METHODS}/FeatureRegistry_FindByHandle.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_ReleaseFeature.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_DisposeFeatureState.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_SanitizeResourceExtent.cpp"
    "${WARPPULSE_METHODS}/AppRegistry_Grow.cpp"
    "${WARPPULSE_METHODS}/HandleRegistry_Grow.cpp"
    "${WARPPULSE_METHODS}/WP_InitWorker.cpp"
    "${WARPPULSE_METHODS}/Helper_VectorTailFill.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_EvaluateFeature.cpp"
    "${WARPPULSE_METHODS}/String_ClearFree.cpp"
    "${WARPPULSE_METHODS}/String_Assign.cpp"
    "${WARPPULSE_METHODS}/Helper_StringMoveConcat.cpp"
    "${WARPPULSE_METHODS}/String_Format.cpp"
    "${WARPPULSE_METHODS}/Helper_IntToString.cpp"
    "${WARPPULSE_METHODS}/String_Concat.cpp"
    "${WARPPULSE_METHODS}/Helper_FeatureRegistry_Destroy.cpp"
    "${WARPPULSE_METHODS}/Helper_WarpPulseCore_dtor.cpp"
    "${WARPPULSE_METHODS}/Helper_FeatureRegistry_Clear.cpp"
    "${WARPPULSE_METHODS}/Helper_WarpPulse_ShutdownCore.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_ReleaseFeatureResources.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_PreLaunchStep.cpp"
    "${WARPPULSE_METHODS}/WPShaderParameterStruct_vtable_slot2.cpp"
    "${WARPPULSE_METHODS}/WPShaderParameterStruct_vtable_slot3.cpp"
    "${WARPPULSE_METHODS}/CFG_guard_stub.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_InitLogging.cpp"
    "${WARPPULSE_METHODS}/Logger_Initialize.cpp"
    "${WARPPULSE_METHODS}/WP_LogError.cpp"
    "${WARPPULSE_METHODS}/WP_LogWarn.cpp"
    "${WARPPULSE_METHODS}/WP_LaunchService_Create.cpp"
    "${WARPPULSE_METHODS}/Helper_TelemetryName_Init.cpp"
    "${WARPPULSE_METHODS}/Helper_TelemetryPrefix_Extract.cpp"
    "${WARPPULSE_METHODS}/Helper_WPShaderGeneric_ctor.cpp"
    "${WARPPULSE_METHODS}/Telemetry_ReportEvent.cpp"
    "${WARPPULSE_METHODS}/Telemetry_ReportEvaluate.cpp"
    "${WARPPULSE_METHODS}/Helper_IsTrustedCertificate.cpp"
    "${WARPPULSE_METHODS}/Helper_StringCchCatW_Safe.cpp"
    "${WARPPULSE_METHODS}/Helper_PreloadSystemCryptoLibraries.cpp"
    "${WARPPULSE_METHODS}/Helper_LoadSystemLibraryExW.cpp"
    "${WARPPULSE_METHODS}/Helper_QueryRegistryValueAllocW.cpp"
    "${WARPPULSE_METHODS}/Helper_IsWindowsBuildAtLeast.cpp"
    "${WARPPULSE_METHODS}/Helper_IsPathInTrustedSystemFolder.cpp"
    "${WARPPULSE_METHODS}/Helper_GetModuleDirAndNameW.cpp"
    "${WARPPULSE_METHODS}/Helper_EnsureWinTrustApisLoaded.cpp"
    "${WARPPULSE_METHODS}/Helper_VerifyEmbeddedSignature.cpp"
    "${WARPPULSE_METHODS}/Helper_VerifyFileTrustAndSignature.cpp"
    "${WARPPULSE_METHODS}/Helper_SecureLoadLibraryExW.cpp"
    "${WARPPULSE_METHODS}/WarpPulse_GetFeatureRequirements_Impl.cpp"
    "${WARPPULSE_METHODS}/strncasecmp_wrapper.cpp"
    "${WARPPULSE_METHODS}/WP_D3D11_InitWorker.cpp"
    "${WARPPULSE_METHODS}/WP_Vulkan_InitWorker.cpp"
    "${WARPPULSE_METHODS}/WP_D3D12_ShutdownWorker.cpp"
    "${WARPPULSE_METHODS}/Export_WP_D3D12_CreateFeature.cpp"
    "${WARPPULSE_METHODS}/Export_WP_D3D12_EvaluateFeature.cpp"
    "${WARPPULSE_METHODS}/Export_WP_GetFeatureRequirements.cpp"
    "${WARPPULSE_METHODS}/Export_WP_D3D12_Init_Ext.cpp"
    "${WARPPULSE_METHODS}/Export_WP_D3D12_ReleaseFeature.cpp"
    "${WARPPULSE_METHODS}/Export_WP_PopulateParameters_Impl.cpp"
    "${WARPPULSE_METHODS}/Export_WP_GetDriverVersionEx.cpp"
    "${WARPPULSE_METHODS}/Export_WP_SetTelemetryEvaluateCallback.cpp"
    "${WARPPULSE_METHODS}/AppState_Teardown.cpp"
    stubs/logging_stubs.cpp
)
target_include_directories(warppulse_host_contract PUBLIC "${WARPPULSE_INCLUDE}")
target_link_libraries(warppulse_host_contract PUBLIC version)

add_executable(matrix_math_tests tests/matrix_math_tests.cpp)
target_link_libraries(matrix_math_tests PRIVATE warppulse_host_contract)

add_executable(host_contract_tests tests/host_contract_tests.cpp)
target_link_libraries(host_contract_tests PRIVATE warppulse_host_contract)

set(SL_WARPPULSE_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../warppulse_warp/include")
set(SL_WARPPULSE_METHODS "${CMAKE_CURRENT_SOURCE_DIR}/../warppulse_warp/methods")

add_library(warppulse_warp_recon STATIC
    "${SL_WARPPULSE_METHODS}/Plugin_Dispatch.cpp"
    "${SL_WARPPULSE_METHODS}/Plugin_OnLoad.cpp"
    "${SL_WARPPULSE_METHODS}/Plugin_OnStartup.cpp"
    "${SL_WARPPULSE_METHODS}/Plugin_OnShutdown.cpp"
    "${SL_WARPPULSE_METHODS}/Plugin_SetData.cpp"
    "${SL_WARPPULSE_METHODS}/WarpPulse_SetOptions.cpp"
    "${SL_WARPPULSE_METHODS}/WarpPulse_PreSubmit.cpp"
    "${SL_WARPPULSE_METHODS}/Plugin_IsSupported.cpp"
    "${SL_WARPPULSE_METHODS}/WarpPulse_ShouldSkipRender.cpp"
    "${SL_WARPPULSE_METHODS}/Plugin_FreeResources.cpp"
    "${SL_WARPPULSE_METHODS}/WarpPulse_Evaluate.cpp"
    "${SL_WARPPULSE_METHODS}/WarpPulse_UpdateEmbeddedJson.cpp"
    "${SL_WARPPULSE_METHODS}/WarpPulse_FlushThreads.cpp"
    "${SL_WARPPULSE_METHODS}/WarpPulse_BeginEvaluation.cpp"
    "${SL_WARPPULSE_METHODS}/WarpPulse_AsyncMatrixWatchdogTick.cpp"
    "${SL_WARPPULSE_METHODS}/DllMain.cpp"
    stubs/warppulse_warp_stubs.cpp
)
target_include_directories(warppulse_warp_recon PUBLIC "${SL_WARPPULSE_INCLUDE}")

add_executable(warppulse_warp_tests tests/warppulse_warp_tests.cpp)
target_link_libraries(warppulse_warp_tests PRIVATE warppulse_warp_recon)

set(SL_PREDICT_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../warppulse_predict/include")
set(SL_PREDICT_METHODS "${CMAKE_CURRENT_SOURCE_DIR}/../warppulse_predict/methods")

add_library(warppulse_predict_recon STATIC
    "${SL_PREDICT_METHODS}/Plugin_Dispatch.cpp"
    "${SL_PREDICT_METHODS}/Plugin_OnLoad.cpp"
    "${SL_PREDICT_METHODS}/Plugin_OnStartup.cpp"
    "${SL_PREDICT_METHODS}/Plugin_OnShutdown.cpp"
    "${SL_PREDICT_METHODS}/Plugin_SetData.cpp"
    "${SL_PREDICT_METHODS}/Plugin_GetData.cpp"
    "${SL_PREDICT_METHODS}/Predict_GetState.cpp"
    "${SL_PREDICT_METHODS}/Predict_SetMarker.cpp"
    "${SL_PREDICT_METHODS}/Predict_Sleep.cpp"
    "${SL_PREDICT_METHODS}/Predict_SetOptions.cpp"
    "${SL_PREDICT_METHODS}/Predict_SetCameraData.cpp"
    "${SL_PREDICT_METHODS}/Predict_GetPredictedCameraData.cpp"
    "${SL_PREDICT_METHODS}/Predict_GetInternalSharedData.cpp"
    "${SL_PREDICT_METHODS}/Predict_MatrixMultiply4x4.cpp"
    "${SL_PREDICT_METHODS}/Predict_ExtrapolateCameraData.cpp"
    "${SL_PREDICT_METHODS}/Predict_CameraRingInsert.cpp"
    "${SL_PREDICT_METHODS}/Predict_PredictedCameraRing.cpp"
    "${SL_PREDICT_METHODS}/Predict_CameraRingGet.cpp"
    "${SL_PREDICT_METHODS}/Predict_GetCameraDataInternal.cpp"
    "${SL_PREDICT_METHODS}/Predict_SharedDataCallbacks.cpp"
    "${SL_PREDICT_METHODS}/Predict_UpdateEmbeddedJson.cpp"
    stubs/warppulse_predict_stubs.cpp
)
target_include_directories(warppulse_predict_recon PUBLIC "${SL_PREDICT_INCLUDE}")

add_executable(warppulse_predict_tests tests/warppulse_predict_tests.cpp)
target_link_libraries(warppulse_predict_tests PRIVATE warppulse_predict_recon)

set(WARPPULSE_KERNELS "${CMAKE_CURRENT_SOURCE_DIR}/../warppulse_core/kernels")
add_executable(warp_kernel_tests tests/warp_kernel_tests.cpp)
target_include_directories(warp_kernel_tests PRIVATE "${WARPPULSE_KERNELS}")
target_link_libraries(warp_kernel_tests PRIVATE warppulse_host_contract)

add_executable(pipeline_e2e_tests tests/pipeline_e2e_tests.cpp)
target_include_directories(pipeline_e2e_tests PRIVATE "${WARPPULSE_KERNELS}")
target_link_libraries(pipeline_e2e_tests PRIVATE warppulse_warp_recon warppulse_predict_recon warppulse_wrapper)
add_dependencies(pipeline_e2e_tests warppulse_shaders)
target_compile_definitions(pipeline_e2e_tests PRIVATE
    WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders")

set(WARPPULSE_WRAPPER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../warppulse")
find_path(VULKAN_INCLUDE_DIR vulkan/vulkan.h
    HINTS "C:/VulkanSDK/1.4.341.0/Include" "$ENV{VULKAN_SDK}/Include"
    REQUIRED)
find_library(VULKAN_LIBRARY NAMES vulkan-1
    HINTS "C:/VulkanSDK/1.4.341.0/Lib" "$ENV{VULKAN_SDK}/Lib"
    REQUIRED)

add_library(warppulse_wrapper STATIC
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_arch.cpp"
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_runtime_adapter.cpp"
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_backend_d3d11.cpp"
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_backend_d3d12.cpp"
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_backend_vulkan.cpp"
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_exports.cpp"
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_sdk.cpp"
)
target_include_directories(warppulse_wrapper PUBLIC
    "${WARPPULSE_WRAPPER_DIR}/include"
    "${WARPPULSE_KERNELS}"
    "${WARPPULSE_INCLUDE}"
    "${VULKAN_INCLUDE_DIR}"
)
target_link_libraries(warppulse_wrapper PUBLIC warppulse_host_contract d3d11 d3d12 dxgi "${VULKAN_LIBRARY}")

add_library(warppulse SHARED
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_exports.cpp"
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_sdk.cpp"
)
target_compile_definitions(warppulse PRIVATE WARPPULSE_DLL_EXPORTS)
target_link_libraries(warppulse PRIVATE warppulse_wrapper)

add_library(warppulse_amd SHARED "${WARPPULSE_WRAPPER_DIR}/src/warppulse_amd.cpp")
target_link_libraries(warppulse_amd PRIVATE warppulse_wrapper)

add_executable(emulate_tests tests/emulate_tests.cpp)
target_link_libraries(emulate_tests PRIVATE warppulse_wrapper)
add_dependencies(emulate_tests warppulse_shaders)
target_compile_definitions(emulate_tests PRIVATE WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders")

add_executable(amd_dll_tests tests/amd_dll_tests.cpp)
add_dependencies(amd_dll_tests warppulse_amd warppulse_shaders)
target_compile_definitions(amd_dll_tests PRIVATE
    WARPPULSE_AMD_DLL_PATH="$<TARGET_FILE:warppulse_amd>"
    WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders")

add_library(warppulse_predict_plugin SHARED
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_predict_plugin_exports.cpp"
)
target_compile_definitions(warppulse_predict_plugin PRIVATE WP_PREDICT_DLL_EXPORTS)
target_include_directories(warppulse_predict_plugin PRIVATE "${WARPPULSE_WRAPPER_DIR}/include")
target_link_libraries(warppulse_predict_plugin PRIVATE warppulse_predict_recon)

add_library(warppulse_warp_plugin SHARED
    "${WARPPULSE_WRAPPER_DIR}/src/warppulse_warp_plugin_exports.cpp"
)
target_compile_definitions(warppulse_warp_plugin PRIVATE WP_WARPPULSE_DLL_EXPORTS)
target_include_directories(warppulse_warp_plugin PRIVATE "${WARPPULSE_WRAPPER_DIR}/include")
target_link_libraries(warppulse_warp_plugin PRIVATE warppulse_warp_recon)

add_executable(_dll_tests tests/_dll_tests.cpp)
target_include_directories(_dll_tests PRIVATE
    "${WARPPULSE_WRAPPER_DIR}/include"
    "${WARPPULSE_KERNELS}"
    "${WARPPULSE_INCLUDE}"
    "${VULKAN_INCLUDE_DIR}"
)
target_link_libraries(_dll_tests PRIVATE d3d12 dxgi "${VULKAN_LIBRARY}")
add_dependencies(_dll_tests warppulse warppulse_shaders)
target_compile_definitions(_dll_tests PRIVATE
    WARPPULSE_CLEANROOM_DLL_PATH="$<TARGET_FILE:warppulse>"
    WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders")

add_executable(wrapper_adapter_tests tests/wrapper_adapter_tests.cpp)
target_link_libraries(wrapper_adapter_tests PRIVATE warppulse_wrapper)

add_executable(gpu_parity_tests tests/gpu_parity_tests.cpp)
target_link_libraries(gpu_parity_tests PRIVATE warppulse_wrapper)
add_dependencies(gpu_parity_tests warppulse_shaders)
target_compile_definitions(gpu_parity_tests PRIVATE
    WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders")

add_executable(gpu_bench_tests tests/gpu_bench_tests.cpp)
target_link_libraries(gpu_bench_tests PRIVATE warppulse_wrapper)
add_dependencies(gpu_bench_tests warppulse_shaders)
target_compile_definitions(gpu_bench_tests PRIVATE
    WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders")

add_executable(d3d11_interop_tests tests/d3d11_interop_tests.cpp)
target_link_libraries(d3d11_interop_tests PRIVATE warppulse_wrapper d3d11)
add_dependencies(d3d11_interop_tests warppulse warppulse_shaders)
target_compile_definitions(d3d11_interop_tests PRIVATE
    WARPPULSE_CLEANROOM_DLL_PATH="$<TARGET_FILE:warppulse>"
    WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders")

add_executable(warppulse_demo_app tests/warppulse_demo_app.cpp)
target_include_directories(warppulse_demo_app PRIVATE
    "${WARPPULSE_WRAPPER_DIR}/include"
    "${WARPPULSE_KERNELS}"
    "${WARPPULSE_INCLUDE}"
)
add_dependencies(warppulse_demo_app warppulse warppulse_shaders)
target_compile_definitions(warppulse_demo_app PRIVATE
    WARPPULSE_CLEANROOM_DLL_PATH="$<TARGET_FILE:warppulse>"
    WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders"
    WARPPULSE_DEMO_OUT_DIR="${CMAKE_BINARY_DIR}/demo")

add_executable(warppulse_swapchain_demo tests/warppulse_swapchain_demo.cpp)
target_include_directories(warppulse_swapchain_demo PRIVATE
    "${WARPPULSE_WRAPPER_DIR}/include"
    "${WARPPULSE_KERNELS}"
    "${WARPPULSE_INCLUDE}"
    "${VULKAN_INCLUDE_DIR}"
)
target_link_libraries(warppulse_swapchain_demo PRIVATE d3d11 d3d12 dxgi user32 "${VULKAN_LIBRARY}")
add_dependencies(warppulse_swapchain_demo warppulse_predict_plugin warppulse_warp_plugin warppulse warppulse_shaders)
target_compile_definitions(warppulse_swapchain_demo PRIVATE
    SL_PREDICT_CLEANROOM_DLL_PATH="$<TARGET_FILE:warppulse_predict_plugin>"
    SL_WARPPULSE_CLEANROOM_DLL_PATH="$<TARGET_FILE:warppulse_warp_plugin>"
    WARPPULSE_CLEANROOM_DLL_PATH="$<TARGET_FILE:warppulse>"
    WARPPULSE_DIST_DIR="${CMAKE_BINARY_DIR}/dist"
    WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders")

add_executable(warplink_stack_dll_tests tests/warplink_stack_dll_tests.cpp)
target_include_directories(warplink_stack_dll_tests PRIVATE
    "${WARPPULSE_WRAPPER_DIR}/include"
    "${WARPPULSE_KERNELS}"
    "${WARPPULSE_INCLUDE}"
    "${SL_WARPPULSE_INCLUDE}"
    "${SL_PREDICT_INCLUDE}"
    "${VULKAN_INCLUDE_DIR}"
)
target_link_libraries(warplink_stack_dll_tests PRIVATE d3d12 dxgi "${VULKAN_LIBRARY}")
add_dependencies(warplink_stack_dll_tests warppulse_predict_plugin warppulse_warp_plugin warppulse warppulse_shaders)
target_compile_definitions(warplink_stack_dll_tests PRIVATE
    SL_PREDICT_CLEANROOM_DLL_PATH="$<TARGET_FILE:warppulse_predict_plugin>"
    SL_WARPPULSE_CLEANROOM_DLL_PATH="$<TARGET_FILE:warppulse_warp_plugin>"
    WARPPULSE_CLEANROOM_DLL_PATH="$<TARGET_FILE:warppulse>"
    WARPPULSE_SHADER_DIR="${CMAKE_BINARY_DIR}/shaders"
    WARPPULSE_DIST_DIR="${CMAKE_BINARY_DIR}/dist")

find_program(DXC_EXECUTABLE dxc
    HINTS "C:/VulkanSDK/1.4.341.0/Bin" "$ENV{VULKAN_SDK}/Bin"
    REQUIRED)

set(WARPPULSE_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../warppulse_core/kernels/shaders")
set(WARPPULSE_SHADER_OUT_DIR "${CMAKE_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${WARPPULSE_SHADER_OUT_DIR}")

set(WARPPULSE_SHADER_NAMES
    pass0_depth_scatter
    pass1_gather_inpaint_composite
    pass2_passthrough_composite
    pass3_fast_single_gather
)
set(WARPPULSE_SHADER_OUTPUTS "")
set(WARPPULSE_ARCH_VARIANTS gfx12 gfx11 gfx10 gfx9)
set(WARPPULSE_GENERIC_OUTPUTS "")
foreach(ARCH ${WARPPULSE_ARCH_VARIANTS})
    string(TOUPPER ${ARCH} ARCH_UP)
    set(ARCH_OUT_DIR "${WARPPULSE_SHADER_OUT_DIR}/${ARCH}")
    file(MAKE_DIRECTORY "${ARCH_OUT_DIR}")
    set(ARCH_CS "cs_6_6")
    if(ARCH STREQUAL "gfx12" OR ARCH STREQUAL "gfx11")
        set(ARCH_VK "vulkan1.3")
    else()
        set(ARCH_VK "vulkan1.2")
    endif()
    foreach(SNAME ${WARPPULSE_SHADER_NAMES})
        set(SH_SRC "${WARPPULSE_SHADER_DIR}/${SNAME}.hlsl")
        set(SH_DXIL "${ARCH_OUT_DIR}/${SNAME}.dxil")
        set(SH_SPV  "${ARCH_OUT_DIR}/${SNAME}.spv")
        add_custom_command(
            OUTPUT "${SH_DXIL}"
            COMMAND "${DXC_EXECUTABLE}" -O3 -T ${ARCH_CS} -E main -D WARPPULSE_ARCH_${ARCH_UP} -D WARPPULSE_WG=16 -I "${WARPPULSE_SHADER_DIR}" -Fo "${SH_DXIL}" "${SH_SRC}"
            DEPENDS "${SH_SRC}" "${WARPPULSE_SHADER_DIR}/warppulse_common.hlsli"
            COMMENT "Compiling ${SNAME}.hlsl -> DXIL ${ARCH_CS} (${ARCH})"
            VERBATIM
        )
        add_custom_command(
            OUTPUT "${SH_SPV}"
            COMMAND "${DXC_EXECUTABLE}" -O3 -spirv -fspv-use-unknown-image-format -fspv-target-env=${ARCH_VK} -fvk-b-shift 0 0 -fvk-t-shift 1 0 -fvk-u-shift 8 0 -T ${ARCH_CS} -E main -D WARPPULSE_ARCH_${ARCH_UP} -D WARPPULSE_WG=16 -I "${WARPPULSE_SHADER_DIR}" -Fo "${SH_SPV}" "${SH_SRC}"
            DEPENDS "${SH_SRC}" "${WARPPULSE_SHADER_DIR}/warppulse_common.hlsli"
            COMMENT "Compiling ${SNAME}.hlsl -> SPIR-V ${ARCH_VK} (${ARCH})"
            VERBATIM
        )
        list(APPEND WARPPULSE_SHADER_OUTPUTS "${SH_DXIL}" "${SH_SPV}")
        if(ARCH STREQUAL "gfx12")
            list(APPEND WARPPULSE_GENERIC_OUTPUTS "${SH_DXIL}" "${SH_SPV}")
        endif()
    endforeach()
endforeach()
foreach(SNAME ${WARPPULSE_SHADER_NAMES})
    set(SH_SRC "${WARPPULSE_SHADER_DIR}/${SNAME}.hlsl")
    set(SH_DXIL "${WARPPULSE_SHADER_OUT_DIR}/${SNAME}.dxil")
    set(SH_SPV  "${WARPPULSE_SHADER_OUT_DIR}/${SNAME}.spv")
    add_custom_command(
        OUTPUT "${SH_DXIL}"
        COMMAND "${DXC_EXECUTABLE}" -O3 -T cs_6_6 -E main -D WARPPULSE_ARCH_GENERIC -D WARPPULSE_WG=16 -I "${WARPPULSE_SHADER_DIR}" -Fo "${SH_DXIL}" "${SH_SRC}"
        DEPENDS "${SH_SRC}" "${WARPPULSE_SHADER_DIR}/warppulse_common.hlsli"
        COMMENT "Compiling ${SNAME}.hlsl -> DXIL cs_6_6 (generic)"
        VERBATIM
    )
    add_custom_command(
        OUTPUT "${SH_SPV}"
        COMMAND "${DXC_EXECUTABLE}" -O3 -spirv -fspv-use-unknown-image-format -fspv-target-env=vulkan1.2 -fvk-b-shift 0 0 -fvk-t-shift 1 0 -fvk-u-shift 8 0 -T cs_6_6 -E main -D WARPPULSE_ARCH_GENERIC -D WARPPULSE_WG=16 -I "${WARPPULSE_SHADER_DIR}" -Fo "${SH_SPV}" "${SH_SRC}"
        DEPENDS "${SH_SRC}" "${WARPPULSE_SHADER_DIR}/warppulse_common.hlsli"
        COMMENT "Compiling ${SNAME}.hlsl -> SPIR-V vulkan1.2 (generic)"
        VERBATIM
    )
    list(APPEND WARPPULSE_SHADER_OUTPUTS "${SH_DXIL}" "${SH_SPV}")
endforeach()
set(WARPPULSE_ARCH_MANIFEST "${WARPPULSE_SHADER_OUT_DIR}/arch_manifest.json")
add_custom_command(
    OUTPUT "${WARPPULSE_ARCH_MANIFEST}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/arch_manifest.json.in" "${WARPPULSE_ARCH_MANIFEST}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/arch_manifest.json.in"
    COMMENT "Staging arch_manifest.json"
    VERBATIM
)
add_custom_target(warppulse_shaders ALL DEPENDS ${WARPPULSE_SHADER_OUTPUTS} "${WARPPULSE_ARCH_MANIFEST}")

set(WARPPULSE_DIST_DIR "${CMAKE_BINARY_DIR}/dist")
add_custom_target(warppulse_dist
    COMMAND ${CMAKE_COMMAND} -E make_directory "${WARPPULSE_DIST_DIR}/shaders"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${WARPPULSE_DIST_DIR}/include"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:warppulse>" "${WARPPULSE_DIST_DIR}/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:warppulse_amd>" "${WARPPULSE_DIST_DIR}/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:warppulse_warp_plugin>" "${WARPPULSE_DIST_DIR}/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:warppulse_predict_plugin>" "${WARPPULSE_DIST_DIR}/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${WARPPULSE_SHADER_OUTPUTS} "${WARPPULSE_DIST_DIR}/shaders/"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${WARPPULSE_SHADER_OUT_DIR}/gfx12" "${WARPPULSE_DIST_DIR}/shaders/gfx12"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${WARPPULSE_SHADER_OUT_DIR}/gfx11" "${WARPPULSE_DIST_DIR}/shaders/gfx11"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${WARPPULSE_SHADER_OUT_DIR}/gfx10" "${WARPPULSE_DIST_DIR}/shaders/gfx10"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${WARPPULSE_SHADER_OUT_DIR}/gfx9" "${WARPPULSE_DIST_DIR}/shaders/gfx9"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WARPPULSE_ARCH_MANIFEST}" "${WARPPULSE_DIST_DIR}/shaders/arch_manifest.json"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${WARPPULSE_WRAPPER_DIR}/include/warppulse_exports.h"
        "${WARPPULSE_WRAPPER_DIR}/include/warppulse_warp_plugin_exports.h"
        "${WARPPULSE_WRAPPER_DIR}/include/warppulse_predict_plugin_exports.h"
        "${WARPPULSE_WRAPPER_DIR}/include/warppulse_backend.h"
        "${WARPPULSE_WRAPPER_DIR}/include/warppulse_backend_d3d11.h"
        "${WARPPULSE_WRAPPER_DIR}/include/warppulse_backend_d3d12.h"
        "${WARPPULSE_WRAPPER_DIR}/include/warppulse_backend_vulkan.h"
        "${WARPPULSE_WRAPPER_DIR}/include/warppulse_gpu_constants.h"
        "${WARPPULSE_WRAPPER_DIR}/include/warppulse_arch.h"
        "${WARPPULSE_DIST_DIR}/include/"
    DEPENDS warppulse warppulse_amd warppulse_warp_plugin warppulse_predict_plugin warppulse_shaders
    COMMENT "Staging local-only  bundle to ${WARPPULSE_DIST_DIR}"
    VERBATIM
)

add_executable(arch_tests tests/arch_tests.cpp)
target_include_directories(arch_tests PRIVATE "${WARPPULSE_WRAPPER_DIR}/include")
target_link_libraries(arch_tests PRIVATE warppulse_wrapper)

enable_testing()
add_test(NAME arch_tests COMMAND arch_tests)
add_test(NAME emulate_tests_gfx9 COMMAND emulate_tests)
set_tests_properties(emulate_tests_gfx9 PROPERTIES ENVIRONMENT "WARPPULSE_EMULATE_GFX=gfx9")
add_test(NAME emulate_tests_gfx10 COMMAND emulate_tests)
set_tests_properties(emulate_tests_gfx10 PROPERTIES ENVIRONMENT "WARPPULSE_EMULATE_GFX=gfx10")
add_test(NAME emulate_tests_gfx11 COMMAND emulate_tests)
set_tests_properties(emulate_tests_gfx11 PROPERTIES ENVIRONMENT "WARPPULSE_EMULATE_GFX=gfx11")
add_test(NAME emulate_tests_gfx12 COMMAND emulate_tests)
set_tests_properties(emulate_tests_gfx12 PROPERTIES ENVIRONMENT "WARPPULSE_EMULATE_GFX=gfx12")
add_test(NAME amd_dll_tests COMMAND amd_dll_tests)
add_test(NAME matrix_math_tests COMMAND matrix_math_tests)
add_test(NAME host_contract_tests COMMAND host_contract_tests)
add_test(NAME warppulse_warp_tests COMMAND warppulse_warp_tests)
add_test(NAME warppulse_predict_tests COMMAND warppulse_predict_tests)
add_test(NAME warp_kernel_tests COMMAND warp_kernel_tests)
add_test(NAME pipeline_e2e_tests COMMAND pipeline_e2e_tests)
add_test(NAME wrapper_adapter_tests COMMAND wrapper_adapter_tests)
add_test(NAME gpu_parity_tests COMMAND gpu_parity_tests)
add_test(NAME _dll_tests COMMAND _dll_tests)
add_test(NAME gpu_bench_tests COMMAND gpu_bench_tests)
add_test(NAME d3d11_interop_tests COMMAND d3d11_interop_tests)
add_test(NAME warppulse_demo_app COMMAND warppulse_demo_app)
add_test(NAME warppulse_swapchain_demo COMMAND warppulse_swapchain_demo --headless-frames 12)
add_test(NAME warppulse_swapchain_demo_vulkan COMMAND warppulse_swapchain_demo --vulkan --headless-frames 12)
add_test(NAME warppulse_swapchain_demo_stack COMMAND warppulse_swapchain_demo --stack --headless-frames 12)
add_test(NAME warppulse_swapchain_demo_d3d11 COMMAND warppulse_swapchain_demo --d3d11 --headless-frames 12)
add_test(NAME warppulse_swapchain_demo_d3d11_stack COMMAND warppulse_swapchain_demo --d3d11 --stack --headless-frames 12)
add_test(NAME warppulse_swapchain_demo_vulkan_stack COMMAND warppulse_swapchain_demo --vulkan --stack --headless-frames 12)
add_test(NAME warppulse_swapchain_demo_resize_stress COMMAND warppulse_swapchain_demo --resize-stress --telemetry)
add_test(NAME warppulse_swapchain_demo_vulkan_resize_stress COMMAND warppulse_swapchain_demo --vulkan --resize-stress --telemetry)
add_test(NAME warppulse_swapchain_demo_d3d11_resize_stress COMMAND warppulse_swapchain_demo --d3d11 --resize-stress --telemetry)
add_test(NAME warppulse_swapchain_demo_subrect_telemetry COMMAND warppulse_swapchain_demo --headless-frames 12 --subrect --telemetry)
add_test(NAME warppulse_swapchain_demo_help COMMAND warppulse_swapchain_demo --help)
add_test(NAME warppulse_swapchain_demo_bad_arg COMMAND warppulse_swapchain_demo --no-such-option)
set_tests_properties(warppulse_swapchain_demo_bad_arg PROPERTIES WILL_FAIL TRUE)
add_test(NAME gpu_bench_tests_help COMMAND gpu_bench_tests --help)
add_test(NAME gpu_bench_tests_bad_arg COMMAND gpu_bench_tests --no-such-option)
set_tests_properties(gpu_bench_tests_bad_arg PROPERTIES WILL_FAIL TRUE)
add_test(NAME warplink_stack_dll_tests COMMAND warplink_stack_dll_tests)
add_test(NAME warplink_stack_dll_tests_dist COMMAND warplink_stack_dll_tests --dist)
