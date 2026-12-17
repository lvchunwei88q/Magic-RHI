# Engine/ThirdParty/D3D12MemoryAllocator/CMakeLists.txt
include(${PROJECT_SOURCE_DIR}/Engine/Cmake/macro.cmake)

# D3D12MemoryAllocator is Windows/D3D12-only. The top-level script includes this
# directory unconditionally, so skip target creation on other platforms.
if(NOT WIN32)
    message(STATUS "D3D12MemoryAllocator: skipped on non-Windows platform")
    return()
endif()

# Static library. Do NOT define D3D12MA_EXPORTS/D3D12MA_IMPORTS: with neither
# defined, D3D12MA_API expands to nothing, which is the correct static linkage.
add_engine_external_library(D3D12MemoryAllocator STATIC
    src/D3D12MemAlloc.cpp
)

target_include_directories(D3D12MemoryAllocator
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

set_target_properties(D3D12MemoryAllocator PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    FOLDER "ThirdParty"
)

target_compile_definitions(D3D12MemoryAllocator PRIVATE
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    # Third-party source: keep its warnings out of the engine warning output.
    target_compile_options(D3D12MemoryAllocator PRIVATE /W0)
endif()

# D3D12MemAlloc.h exposes D3D12/DXGI types and the implementation calls them.
# PUBLIC so the system libraries propagate to any consumer of this static lib.
target_link_libraries(D3D12MemoryAllocator
    PUBLIC
        d3d12.lib
        dxgi.lib
        dxguid.lib
)
