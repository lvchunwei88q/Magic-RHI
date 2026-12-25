include(${PROJECT_SOURCE_DIR}/Engine/Cmake/macro.cmake)

add_module_sources(VulkanRHI)

add_engine_library(VulkanRHI SHARED
    ${VulkanRHI_SOURCES}
    ${VulkanRHI_HEADERS}
)

# find Vulkan Sdk package
find_package(Vulkan QUIET REQUIRED)

target_include_directories(VulkanRHI
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/Public # Other projects can also access it
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Internal # Other projects cannot access it
        ${VULKAN_INCLUDE_DIRS} # include Vulkan headers
        ${THIRD_PARTY_DIR}/VulkanMemoryAllocator/include # VMA single-header allocator
)

target_compile_definitions(VulkanRHI PRIVATE VULKANRHI_EXPORTS)

target_link_libraries(VulkanRHI PRIVATE Vulkan::Vulkan)

target_link_libraries(VulkanRHI PRIVATE RHI)
target_link_libraries(VulkanRHI PRIVATE Core)
