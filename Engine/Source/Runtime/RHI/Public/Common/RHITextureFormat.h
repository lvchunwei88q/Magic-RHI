#pragma once
#include <cstdint>

namespace RHI
{
/**
 * @brief RHI Texture Format.
 */
enum class RHITextureFormat : uint8_t
{
	Unknown = 0,
	// 8-bit per component
	R8_UNORM,
	R8_SNORM,
	R8_UINT,
	R8_SINT,
	R8_SRGB,
	// 16-bit per component
	R16_UNORM,
	R16_SNORM,
	R16_UINT,
	R16_SINT,
	R16_FLOAT,
	// 8-bit 2 components
	R8G8_UNORM,
	R8G8_SNORM,
	R8G8_UINT,
	R8G8_SINT,
	R8G8_SRGB,
	// 16-bit 2 components
	R16G16_UNORM,
	R16G16_SNORM,
	R16G16_UINT,
	R16G16_SINT,
	R16G16_FLOAT,
	// 32-bit 2 components
	R32G32_UINT,
	R32G32_SINT,
	R32G32_FLOAT,
	// 8-bit 4 components
	R8G8B8A8_UNORM,
	R8G8B8A8_SNORM,
	R8G8B8A8_UINT,
	R8G8B8A8_SINT,
	R8G8B8A8_SRGB,
	// 16-bit 4 components
	R16G16B16A16_UNORM,
	R16G16B16A16_SNORM,
	R16G16B16A16_UINT,
	R16G16B16A16_SINT,
	R16G16B16A16_FLOAT,
	// 32-bit 3 components
    R32G32B32_UINT,
    R32G32B32_SINT,
    R32G32B32_FLOAT, 
	// 32-bit 4 components
	R32G32B32A32_UINT,
	R32G32B32A32_SINT,
	R32G32B32A32_FLOAT,
	// 10:10:10:2 packed
	R10G10B10A2_UNORM,
	R10G10B10A2_UINT,
	// 11:11:10 packed
	R11G11B10_FLOAT,
	// 5:6:5 packed
	B5G6R5_UNORM,
	// 5:5:5:1 packed
	B5G5R5A1_UNORM,
	// 4:4:4:4 packed
	B4G4R4A4_UNORM,
	// BGRA formats
	B8G8R8A8_UNORM,
	B8G8R8A8_SRGB,
	B8G8R8X8_UNORM,
	B8G8R8X8_SRGB,
	// Depth formats
	D16_UNORM,
	D24_UNORM_S8_UINT,
	D32_FLOAT,
	D32_FLOAT_S8X24_UINT,
	// Compressed formats (BC)
	BC1_UNORM,
	BC1_UNORM_SRGB,
	BC2_UNORM,
	BC2_UNORM_SRGB,
	BC3_UNORM,
	BC3_UNORM_SRGB,
	BC4_UNORM,
	BC4_SNORM,
	BC5_UNORM,
	BC5_SNORM,
	BC6H_UF16,
	BC6H_SF16,
	BC7_UNORM,
	BC7_UNORM_SRGB,
	// Typeless (for creating views with different formats)
	R8G8B8A8_TYPELESS,
	R16G16B16A16_TYPELESS,
	R32G32B32A32_TYPELESS,
	R32_TYPELESS,
	
	Max
};

/**
 * @brief Get the storage size of one pixel for an uncompressed texture format.
 * @return Bytes per pixel, or 0 for unknown and block-compressed formats.
 */
constexpr uint8_t GetTextureFormatBytesPerPixel(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::R8_UNORM:
	case RHITextureFormat::R8_SNORM:
	case RHITextureFormat::R8_UINT:
	case RHITextureFormat::R8_SINT:
	case RHITextureFormat::R8_SRGB:
		return 1;

	case RHITextureFormat::R16_UNORM:
	case RHITextureFormat::R16_SNORM:
	case RHITextureFormat::R16_UINT:
	case RHITextureFormat::R16_SINT:
	case RHITextureFormat::R16_FLOAT:
	case RHITextureFormat::R8G8_UNORM:
	case RHITextureFormat::R8G8_SNORM:
	case RHITextureFormat::R8G8_UINT:
	case RHITextureFormat::R8G8_SINT:
	case RHITextureFormat::R8G8_SRGB:
	case RHITextureFormat::B5G6R5_UNORM:
	case RHITextureFormat::B5G5R5A1_UNORM:
	case RHITextureFormat::B4G4R4A4_UNORM:
	case RHITextureFormat::D16_UNORM:
		return 2;

	case RHITextureFormat::R16G16_UNORM:
	case RHITextureFormat::R16G16_SNORM:
	case RHITextureFormat::R16G16_UINT:
	case RHITextureFormat::R16G16_SINT:
	case RHITextureFormat::R16G16_FLOAT:
	case RHITextureFormat::R8G8B8A8_UNORM:
	case RHITextureFormat::R8G8B8A8_SNORM:
	case RHITextureFormat::R8G8B8A8_UINT:
	case RHITextureFormat::R8G8B8A8_SINT:
	case RHITextureFormat::R8G8B8A8_SRGB:
	case RHITextureFormat::R10G10B10A2_UNORM:
	case RHITextureFormat::R10G10B10A2_UINT:
	case RHITextureFormat::R11G11B10_FLOAT:
	case RHITextureFormat::B8G8R8A8_UNORM:
	case RHITextureFormat::B8G8R8A8_SRGB:
	case RHITextureFormat::B8G8R8X8_UNORM:
	case RHITextureFormat::B8G8R8X8_SRGB:
	case RHITextureFormat::D24_UNORM_S8_UINT:
	case RHITextureFormat::D32_FLOAT:
	case RHITextureFormat::R8G8B8A8_TYPELESS:
	case RHITextureFormat::R32_TYPELESS:
		return 4;

	case RHITextureFormat::R32G32_UINT:
	case RHITextureFormat::R32G32_SINT:
	case RHITextureFormat::R32G32_FLOAT:
	case RHITextureFormat::R16G16B16A16_UNORM:
	case RHITextureFormat::R16G16B16A16_SNORM:
	case RHITextureFormat::R16G16B16A16_UINT:
	case RHITextureFormat::R16G16B16A16_SINT:
	case RHITextureFormat::R16G16B16A16_FLOAT:
	case RHITextureFormat::D32_FLOAT_S8X24_UINT:
	case RHITextureFormat::R16G16B16A16_TYPELESS:
		return 8;

	case RHITextureFormat::R32G32B32_UINT:
	case RHITextureFormat::R32G32B32_SINT:
	case RHITextureFormat::R32G32B32_FLOAT:
		return 12;

	case RHITextureFormat::R32G32B32A32_UINT:
	case RHITextureFormat::R32G32B32A32_SINT:
	case RHITextureFormat::R32G32B32A32_FLOAT:
	case RHITextureFormat::R32G32B32A32_TYPELESS:
		return 16;

	default:
		return 0;
	}
}

/**
 * @brief Get the storage size of one 4x4 block for a BC texture format.
 * @return Bytes per block, or 0 for non-BC and unknown formats.
 */
constexpr uint8_t GetTextureFormatBytesPerBlock(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::BC1_UNORM:
	case RHITextureFormat::BC1_UNORM_SRGB:
	case RHITextureFormat::BC4_UNORM:
	case RHITextureFormat::BC4_SNORM:
		return 8;

	case RHITextureFormat::BC2_UNORM:
	case RHITextureFormat::BC2_UNORM_SRGB:
	case RHITextureFormat::BC3_UNORM:
	case RHITextureFormat::BC3_UNORM_SRGB:
	case RHITextureFormat::BC5_UNORM:
	case RHITextureFormat::BC5_SNORM:
	case RHITextureFormat::BC6H_UF16:
	case RHITextureFormat::BC6H_SF16:
	case RHITextureFormat::BC7_UNORM:
	case RHITextureFormat::BC7_UNORM_SRGB:
		return 16;

	default:
		return 0;
	}
}

enum class RHITextureFormatStorageType : uint8_t
{
	Unsupported,
	PerPixel,
	PerBlock
};

/**
 * @brief Determine whether a format uses per-pixel or block-compressed storage.
 */
constexpr RHITextureFormatStorageType GetTextureFormatStorageType(RHITextureFormat Format)
{
	if (GetTextureFormatBytesPerBlock(Format) != 0)
		return RHITextureFormatStorageType::PerBlock;
	if (GetTextureFormatBytesPerPixel(Format) != 0)
		return RHITextureFormatStorageType::PerPixel;
	return RHITextureFormatStorageType::Unsupported;
}

/**
 * @brief 判断格式是否有深度/模板分量
 * @param Format
 * @return
 */
inline bool IsDepthFormat(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::D16_UNORM:
	case RHITextureFormat::D24_UNORM_S8_UINT:
	case RHITextureFormat::D32_FLOAT:
	case RHITextureFormat::D32_FLOAT_S8X24_UINT:
		return true;
	default:
		return false;
	}
}

/**
 * @brief 判断格式是否有模板分量
 * @param Format
 * @return
 */
inline bool IsStencilFormat(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::D24_UNORM_S8_UINT:
	case RHITextureFormat::D32_FLOAT_S8X24_UINT:
		return true;
	default:
		return false;
	}
}

/**
 * @brief 判断格式是否压缩
 * @param Format
 * @return
 */
inline bool IsCompressedFormat(RHITextureFormat Format)
{
	switch (Format)
	{
	case RHITextureFormat::BC1_UNORM:
	case RHITextureFormat::BC1_UNORM_SRGB:
	case RHITextureFormat::BC2_UNORM:
	case RHITextureFormat::BC2_UNORM_SRGB:
	case RHITextureFormat::BC3_UNORM:
	case RHITextureFormat::BC3_UNORM_SRGB:
	case RHITextureFormat::BC4_UNORM:
	case RHITextureFormat::BC4_SNORM:
	case RHITextureFormat::BC5_UNORM:
	case RHITextureFormat::BC5_SNORM:
	case RHITextureFormat::BC6H_UF16:
	case RHITextureFormat::BC6H_SF16:
	case RHITextureFormat::BC7_UNORM:
	case RHITextureFormat::BC7_UNORM_SRGB:
		return true;
	default:
		return false;
	}
}
}
