#pragma once
#include <cstdint>
#include <Utilities/EnumClassFlags.h>

namespace RHI
{
/**
* @brief RHI Type Enum.
*/
enum class RHIType : uint8_t
{
	None = 0,
	D3D12   = 1 <<  1,      // DirectX 12
	VulKan  = 1 <<  2,      // Vulkan
	// More RHI types ...

	Unknown = 0xFF,      // Unknown
};
ENUM_CLASS_FLAGS(RHIType);

/**
 * @brief Core Device Initialization State - Place user-uninitialized device.
 */
enum class InitialState : uint8_t {
	Initialize = 1,
	Shutdown = 2,
};

/**
 * @brief Comparison function, shared by depth, stencil and comparison samplers.
 * The eight values line up one-to-one with D3D12_COMPARISON_FUNC and VkCompareOp.
 */
enum class RHICompareFunc : uint8_t
{
	Never,
	Less,
	Equal,
	LessEqual,
	Greater,
	NotEqual,
	GreaterEqual,
	Always
};
}
