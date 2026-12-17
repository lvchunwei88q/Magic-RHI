include(${PROJECT_SOURCE_DIR}/Engine/Cmake/macro.cmake)

# D3D12RHI is only supported on Windows
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(STATUS "D3D12RHI: skipped on Linux")
    return()
endif()

add_module_sources(D3D12RHI)

add_engine_library(D3D12RHI SHARED
    ${D3D12RHI_SOURCES}
    ${D3D12RHI_HEADERS}
)

target_include_directories(D3D12RHI
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/Public # Other projects can also access it
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Internal # Other projects cannot access it
)

target_compile_definitions(D3D12RHI PRIVATE D3D12RHI_EXPORTS)

target_link_libraries(D3D12RHI
    PRIVATE   
        d3d12.lib
        dxgi.lib
        dxguid.lib
)

target_link_libraries(D3D12RHI PRIVATE D3D12MemoryAllocator)

target_link_libraries(D3D12RHI PRIVATE RHI)
target_link_libraries(D3D12RHI PRIVATE Core)
