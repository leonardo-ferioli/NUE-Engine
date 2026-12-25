/*
 * nue::d3d on Vulkan: formats. See nue_d3d_vk.h.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk.h"

#include <math.h>

namespace bgfx { namespace nue { namespace d3d
{
	namespace
	{
		constexpr VkImageAspectFlags C = VK_IMAGE_ASPECT_COLOR_BIT;
		constexpr VkImageAspectFlags D = VK_IMAGE_ASPECT_DEPTH_BIT;
		constexpr VkImageAspectFlags S = VK_IMAGE_ASPECT_STENCIL_BIT;
		constexpr Numeric::Enum F = Numeric::Float;
		constexpr Numeric::Enum U = Numeric::Uint;
		constexpr Numeric::Enum I = Numeric::Sint;
		constexpr VkFormat N = VK_FORMAT_UNDEFINED;

		// Vulkan names the parts of a packed format from the highest bits down, this interface from the lowest up.
		FormatDesc s_formats[] =
		{
			{ N,                                    1, 1,  0, 0, F, C, Format::Unknown },
			{ VK_FORMAT_R8_UNORM,                   1, 1,  1, 1, F, C, Format::R8Unorm },
			{ VK_FORMAT_R8_SNORM,                   1, 1,  1, 1, F, C, Format::R8Snorm },
			{ VK_FORMAT_R8_UINT,                    1, 1,  1, 1, U, C, Format::R8Uint },
			{ VK_FORMAT_R8_SINT,                    1, 1,  1, 1, I, C, Format::R8Sint },
			{ VK_FORMAT_R8G8_UNORM,                 1, 1,  2, 2, F, C, Format::RG8Unorm },
			{ VK_FORMAT_R8G8_SNORM,                 1, 1,  2, 2, F, C, Format::RG8Snorm },
			{ VK_FORMAT_R8G8_UINT,                  1, 1,  2, 2, U, C, Format::RG8Uint },
			{ VK_FORMAT_R8G8_SINT,                  1, 1,  2, 2, I, C, Format::RG8Sint },
			{ VK_FORMAT_R8G8B8A8_UNORM,             1, 1,  4, 4, F, C, Format::RGBA8Srgb },
			{ VK_FORMAT_R8G8B8A8_SNORM,             1, 1,  4, 4, F, C, Format::RGBA8Snorm },
			{ VK_FORMAT_R8G8B8A8_UINT,              1, 1,  4, 4, U, C, Format::RGBA8Uint },
			{ VK_FORMAT_R8G8B8A8_SINT,              1, 1,  4, 4, I, C, Format::RGBA8Sint },
			{ VK_FORMAT_R8G8B8A8_SRGB,              1, 1,  4, 4, F, C, Format::RGBA8Unorm },
			{ VK_FORMAT_B8G8R8A8_UNORM,             1, 1,  4, 4, F, C, Format::BGRA8Srgb },
			{ VK_FORMAT_B8G8R8A8_SRGB,              1, 1,  4, 4, F, C, Format::BGRA8Unorm },
			{ VK_FORMAT_R16_UNORM,                  1, 1,  2, 1, F, C, Format::R16Unorm },
			{ VK_FORMAT_R16_SNORM,                  1, 1,  2, 1, F, C, Format::R16Snorm },
			{ VK_FORMAT_R16_UINT,                   1, 1,  2, 1, U, C, Format::R16Uint },
			{ VK_FORMAT_R16_SINT,                   1, 1,  2, 1, I, C, Format::R16Sint },
			{ VK_FORMAT_R16_SFLOAT,                 1, 1,  2, 1, F, C, Format::R16Float },
			{ VK_FORMAT_R16G16_UNORM,               1, 1,  4, 2, F, C, Format::RG16Unorm },
			{ VK_FORMAT_R16G16_SNORM,               1, 1,  4, 2, F, C, Format::RG16Snorm },
			{ VK_FORMAT_R16G16_UINT,                1, 1,  4, 2, U, C, Format::RG16Uint },
			{ VK_FORMAT_R16G16_SINT,                1, 1,  4, 2, I, C, Format::RG16Sint },
			{ VK_FORMAT_R16G16_SFLOAT,              1, 1,  4, 2, F, C, Format::RG16Float },
			{ VK_FORMAT_R16G16B16A16_UNORM,         1, 1,  8, 4, F, C, Format::RGBA16Unorm },
			{ VK_FORMAT_R16G16B16A16_SNORM,         1, 1,  8, 4, F, C, Format::RGBA16Snorm },
			{ VK_FORMAT_R16G16B16A16_UINT,          1, 1,  8, 4, U, C, Format::RGBA16Uint },
			{ VK_FORMAT_R16G16B16A16_SINT,          1, 1,  8, 4, I, C, Format::RGBA16Sint },
			{ VK_FORMAT_R16G16B16A16_SFLOAT,        1, 1,  8, 4, F, C, Format::RGBA16Float },
			{ VK_FORMAT_R32_UINT,                   1, 1,  4, 1, U, C, Format::R32Uint },
			{ VK_FORMAT_R32_SINT,                   1, 1,  4, 1, I, C, Format::R32Sint },
			{ VK_FORMAT_R32_SFLOAT,                 1, 1,  4, 1, F, C, Format::R32Float },
			{ VK_FORMAT_R32G32_UINT,                1, 1,  8, 2, U, C, Format::RG32Uint },
			{ VK_FORMAT_R32G32_SINT,                1, 1,  8, 2, I, C, Format::RG32Sint },
			{ VK_FORMAT_R32G32_SFLOAT,              1, 1,  8, 2, F, C, Format::RG32Float },
			{ VK_FORMAT_R32G32B32_UINT,             1, 1, 12, 3, U, C, Format::RGB32Uint },
			{ VK_FORMAT_R32G32B32_SINT,             1, 1, 12, 3, I, C, Format::RGB32Sint },
			{ VK_FORMAT_R32G32B32_SFLOAT,           1, 1, 12, 3, F, C, Format::RGB32Float },
			{ VK_FORMAT_R32G32B32A32_UINT,          1, 1, 16, 4, U, C, Format::RGBA32Uint },
			{ VK_FORMAT_R32G32B32A32_SINT,          1, 1, 16, 4, I, C, Format::RGBA32Sint },
			{ VK_FORMAT_R32G32B32A32_SFLOAT,        1, 1, 16, 4, F, C, Format::RGBA32Float },
			{ VK_FORMAT_A2B10G10R10_UNORM_PACK32,   1, 1,  4, 4, F, C, Format::RGB10A2Unorm },
			{ VK_FORMAT_A2B10G10R10_UINT_PACK32,    1, 1,  4, 4, U, C, Format::RGB10A2Uint },
			{ VK_FORMAT_B10G11R11_UFLOAT_PACK32,    1, 1,  4, 3, F, C, Format::RG11B10Float },
			{ VK_FORMAT_E5B9G9R9_UFLOAT_PACK32,     1, 1,  4, 3, F, C, Format::RGB9E5Float },
			{ VK_FORMAT_R5G6B5_UNORM_PACK16,        1, 1,  2, 3, F, C, Format::B5G6R5Unorm },
			{ VK_FORMAT_A1R5G5B5_UNORM_PACK16,      1, 1,  2, 4, F, C, Format::B5G5R5A1Unorm },
			{ VK_FORMAT_R4G4B4A4_UNORM_PACK16,      1, 1,  2, 4, F, C, Format::B4G4R4A4Unorm }, // the channels are one place off: View fixes it, targets are not supported
			{ VK_FORMAT_D16_UNORM,                  1, 1,  2, 1, F, D, Format::D16 },
			{ VK_FORMAT_D32_SFLOAT,                 1, 1,  4, 1, F, D, Format::D32 },
			{ VK_FORMAT_D24_UNORM_S8_UINT,          1, 1,  4, 1, F, D | S, Format::D24S8 },
			{ VK_FORMAT_D32_SFLOAT_S8_UINT,         1, 1,  4, 1, F, D | S, Format::D32S8 },
			{ VK_FORMAT_BC1_RGBA_UNORM_BLOCK,       4, 4,  8, 4, F, C, Format::BC1Srgb },
			{ VK_FORMAT_BC1_RGBA_SRGB_BLOCK,        4, 4,  8, 4, F, C, Format::BC1Unorm },
			{ VK_FORMAT_BC2_UNORM_BLOCK,            4, 4, 16, 4, F, C, Format::BC2Srgb },
			{ VK_FORMAT_BC2_SRGB_BLOCK,             4, 4, 16, 4, F, C, Format::BC2Unorm },
			{ VK_FORMAT_BC3_UNORM_BLOCK,            4, 4, 16, 4, F, C, Format::BC3Srgb },
			{ VK_FORMAT_BC3_SRGB_BLOCK,             4, 4, 16, 4, F, C, Format::BC3Unorm },
			{ VK_FORMAT_BC4_UNORM_BLOCK,            4, 4,  8, 1, F, C, Format::BC4Unorm },
			{ VK_FORMAT_BC4_SNORM_BLOCK,            4, 4,  8, 1, F, C, Format::BC4Snorm },
			{ VK_FORMAT_BC5_UNORM_BLOCK,            4, 4, 16, 2, F, C, Format::BC5Unorm },
			{ VK_FORMAT_BC5_SNORM_BLOCK,            4, 4, 16, 2, F, C, Format::BC5Snorm },
			{ VK_FORMAT_BC6H_UFLOAT_BLOCK,          4, 4, 16, 3, F, C, Format::BC6HUfloat },
			{ VK_FORMAT_BC6H_SFLOAT_BLOCK,          4, 4, 16, 3, F, C, Format::BC6HSfloat },
			{ VK_FORMAT_BC7_UNORM_BLOCK,            4, 4, 16, 4, F, C, Format::BC7Srgb },
			{ VK_FORMAT_BC7_SRGB_BLOCK,             4, 4, 16, 4, F, C, Format::BC7Unorm },
			{ VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK,    4, 4,  8, 3, F, C, Format::Etc2Rgb8Srgb },
			{ VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK,     4, 4,  8, 3, F, C, Format::Etc2Rgb8Unorm },
			{ VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK,  4, 4, 16, 4, F, C, Format::Etc2Rgba8Srgb },
			{ VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK,   4, 4, 16, 4, F, C, Format::Etc2Rgba8Unorm },
			{ VK_FORMAT_ASTC_4x4_UNORM_BLOCK,       4, 4, 16, 4, F, C, Format::Astc4x4Srgb },
			{ VK_FORMAT_ASTC_4x4_SRGB_BLOCK,        4, 4, 16, 4, F, C, Format::Astc4x4Unorm },
			{ VK_FORMAT_ASTC_6x6_UNORM_BLOCK,       6, 6, 16, 4, F, C, Format::Astc6x6Srgb },
			{ VK_FORMAT_ASTC_6x6_SRGB_BLOCK,        6, 6, 16, 4, F, C, Format::Astc6x6Unorm },
			{ VK_FORMAT_ASTC_8x8_UNORM_BLOCK,       8, 8, 16, 4, F, C, Format::Astc8x8Srgb },
			{ VK_FORMAT_ASTC_8x8_SRGB_BLOCK,        8, 8, 16, 4, F, C, Format::Astc8x8Unorm },
		};
		static_assert(sizeof(s_formats) / sizeof(s_formats[0]) == Format::Count);

		VkFormatFeatureFlags s_optimal[Format::Count];
		VkFormatFeatureFlags s_buffer[Format::Count];
		VkFormat             s_deviceFormat[Format::Count];

		uint32_t floatBits(float _value) { uint32_t bits; memcpy(&bits, &_value, 4); return bits; }
		float    bitsFloat(uint32_t _bits) { float value; memcpy(&value, &_bits, 4); return value; }

		/// A float with `_mantissa` bits, 5 bits of exponent and maybe a sign (16, 11 and 10 bit floats). Rounds towards zero, as Direct3D does.
		uint32_t smallFloat(float _value, uint32_t _mantissa, bool _signed)
		{
			const uint32_t bits = floatBits(_value);
			const bool     negative = 0 != (bits >> 31);
			const uint32_t sign = _signed && negative ? 1u << (_mantissa + 5) : 0;
			const uint32_t inf  = 31u << _mantissa;

			if (_value != _value)     { return sign | inf | 1; }
			if (!_signed && negative) { return 0; }

			const float value = fabsf(_value);
			if (value > 3.4e38f)      { return sign | inf; }
			int exponent;
			const float fraction = frexpf(value, &exponent);          // value = fraction * 2^exponent, fraction in [0.5, 1)
			if (0.0f == value)        { return sign; }
			exponent -= 1;
			if (15 < exponent)        { return sign | (inf - 1); }
			if (-14 > exponent)       { return sign | uint32_t(ldexpf(value, 14 + int(_mantissa) ) ); }
			return sign | (uint32_t(exponent + 15) << _mantissa) | (uint32_t(ldexpf(fraction * 2.0f - 1.0f, int(_mantissa) ) ) );
		}

		float smallFloatValue(uint32_t _bits, uint32_t _mantissa, bool _signed)
		{
			const uint32_t mantissa = _bits & ( (1u << _mantissa) - 1);
			const uint32_t exponent = (_bits >> _mantissa) & 31;
			const float sign = _signed && 0 != (_bits >> (_mantissa + 5) & 1) ? -1.0f : 1.0f;

			if (31 == exponent) { return 0 == mantissa ? sign * INFINITY : NAN; }
			return sign * (0 == exponent
				? ldexpf(float(mantissa), -14 - int(_mantissa) )
				: ldexpf(float(mantissa | (1u << _mantissa) ), int(exponent) - 15 - int(_mantissa) ) );
		}

		enum class Kind { None, Unorm, Snorm, Uint, Sint, Float };
		struct Parts { Kind kind; uint8_t bits[4]; bool bgra; };

		/// How the components of a plain format lie in memory, from the lowest bits up.
		Parts parts(Format::Enum _format)
		{
			switch (_format)
			{
			case Format::BGRA8Unorm: case Format::BGRA8Srgb: return { Kind::Unorm, { 8, 8, 8, 8 }, true };
			case Format::RGBA8Srgb:     return { Kind::Unorm, { 8, 8, 8, 8 }, false };
			case Format::RGB10A2Unorm:  return { Kind::Unorm, { 10, 10, 10, 2 }, false };
			case Format::RGB10A2Uint:   return { Kind::Uint,  { 10, 10, 10, 2 }, false };
			case Format::RG11B10Float:  return { Kind::Float, { 11, 11, 10, 0 }, false };
			case Format::B5G6R5Unorm:   return { Kind::Unorm, { 5, 6, 5, 0 }, true };
			case Format::B5G5R5A1Unorm: return { Kind::Unorm, { 5, 5, 5, 1 }, true };
			case Format::B4G4R4A4Unorm: return { Kind::Unorm, { 4, 4, 4, 4 }, true };
			default: break;
			}

			const FormatDesc& fd = s_formats[_format];
			if (1 != fd.blockWidth || 0 == fd.components || C != fd.aspect || Format::RGB9E5Float == _format)
			{
				return { Kind::None, {}, false };
			}

			Parts result = { Kind::None, {}, false };
			for (uint32_t ii = 0; ii < fd.components; ++ii)
			{
				result.bits[ii] = uint8_t(fd.blockBytes * 8 / fd.components);
			}
			switch (fd.vk)
			{
			case VK_FORMAT_R8_SNORM:  case VK_FORMAT_R8G8_SNORM:   case VK_FORMAT_R8G8B8A8_SNORM:
			case VK_FORMAT_R16_SNORM: case VK_FORMAT_R16G16_SNORM: case VK_FORMAT_R16G16B16A16_SNORM:
				result.kind = Kind::Snorm;
				break;
			case VK_FORMAT_R8_UNORM:  case VK_FORMAT_R8G8_UNORM:   case VK_FORMAT_R8G8B8A8_UNORM:
			case VK_FORMAT_R16_UNORM: case VK_FORMAT_R16G16_UNORM: case VK_FORMAT_R16G16B16A16_UNORM:
				result.kind = Kind::Unorm;
				break;
			default:
				result.kind = U == fd.numeric ? Kind::Uint : I == fd.numeric ? Kind::Sint : Kind::Float;
				break;
			}
			return result;
		}

		uint32_t lowBits(uint32_t _value, uint32_t _bits) { return 32 <= _bits ? _value : _value & ( (1u << _bits) - 1); }

		uint32_t packComponent(Kind _kind, uint32_t _bits, uint32_t _value, bool _raw)
		{
			if (_raw || Kind::Uint == _kind || Kind::Sint == _kind)
			{
				return lowBits(_value, _bits);
			}

			const float value = bitsFloat(_value);
			switch (_kind)
			{
			case Kind::Unorm:
				{
					const float limit = float( (UINT64_C(1) << _bits) - 1);
					return uint32_t( (value > 0.0f ? value < 1.0f ? value : 1.0f : 0.0f) * limit + 0.5f);
				}
			case Kind::Snorm:
				{
					const float limit = float( (UINT64_C(1) << (_bits - 1) ) - 1);
					return lowBits(uint32_t(int32_t(roundf( (value > -1.0f ? value < 1.0f ? value : 1.0f : -1.0f) * limit) ) ), _bits);
				}
			default:
				return 32 == _bits ? _value : 16 == _bits ? smallFloat(value, 10, true) : smallFloat(value, _bits - 5, false);
			}
		}
	}

	const FormatDesc& formatDesc(Format::Enum _format) { return s_formats[_format < Format::Count ? _format : 0]; }
	VkFormat          vkFormat(Format::Enum _format)   { return s_deviceFormat[_format < Format::Count ? _format : 0]; }

	void initFormats()
	{
		for (uint32_t ii = 0; ii < Format::Count; ++ii)
		{
			VkFormatProperties fp = {};

			if (VK_FORMAT_UNDEFINED != s_formats[ii].vk)
			{
				vkGetPhysicalDeviceFormatProperties(s_dev->host.physicalDevice, s_formats[ii].vk, &fp);
			}
			s_optimal[ii]      = fp.optimalTilingFeatures;
			s_buffer[ii]       = fp.bufferFeatures;
			s_deviceFormat[ii] = s_formats[ii].vk;
		}

		// One of the two is always there.
		if (0 == (s_optimal[Format::D24S8] & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) ) { s_deviceFormat[Format::D24S8] = VK_FORMAT_D32_SFLOAT_S8_UINT; }
		if (0 == (s_optimal[Format::D32S8] & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) ) { s_deviceFormat[Format::D32S8] = VK_FORMAT_D24_UNORM_S8_UINT; }
	}

	FormatInfo getFormatInfo(Format::Enum _format)
	{
		const FormatDesc& fd = formatDesc(_format);
		return { fd.blockWidth, fd.blockHeight, fd.blockBytes, 0 != (fd.aspect & VK_IMAGE_ASPECT_DEPTH_BIT), 0 != (fd.aspect & VK_IMAGE_ASPECT_STENCIL_BIT) };
	}

	bool isFormatSupported(Format::Enum _format, uint32_t _use)
	{
		if (NULL == s_dev || Format::Unknown == _format || Format::Count <= _format)
		{
			return false;
		}

		const uint32_t family = Format::Astc4x4Unorm <= _format ? Feature::TextureAstc : Format::Etc2Rgb8Unorm <= _format ? Feature::TextureEtc2 : Format::BC1Unorm <= _format ? Feature::TextureBc : 0;
		if (0 != (s_dev->disabled & family) )
		{
			return false;
		}

		static const struct { uint32_t use; bool buffer; VkFormatFeatureFlags feature; } s_uses[] =
		{
			{ FormatUse::Sampled,            false, VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT },
			{ FormatUse::Filtered,           false, VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT },
			{ FormatUse::ColorTarget,        false, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT },
			{ FormatUse::Blend,              false, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT },
			{ FormatUse::DepthTarget,        false, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT },
			{ FormatUse::Storage,            false, VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT },
			{ FormatUse::Vertex,             true,  VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT },
			{ FormatUse::TexelBuffer,        true,  VK_FORMAT_FEATURE_UNIFORM_TEXEL_BUFFER_BIT },
			{ FormatUse::StorageTexelBuffer, true,  VK_FORMAT_FEATURE_STORAGE_TEXEL_BUFFER_BIT },
		};

		for (const auto& use : s_uses)
		{
			if (0 != (_use & use.use) && 0 == ( (use.buffer ? s_buffer : s_optimal)[_format] & use.feature) )
			{
				return false;
			}
		}
		return !(Format::B4G4R4A4Unorm == _format && 0 != (_use & (FormatUse::ColorTarget | FormatUse::Blend | FormatUse::Storage) ) );
	}

	uint32_t packTexel(Format::Enum _format, const uint32_t _values[4], bool _raw, uint8_t _out[16])
	{
		const Parts pp = parts(_format);
		memset(_out, 0, 16);

		if (Kind::None == pp.kind)
		{
			return 0;
		}

		uint32_t bit = 0;
		for (uint32_t ii = 0; ii < 4 && 0 != pp.bits[ii]; ++ii)
		{
			const uint32_t source = pp.bgra && 3 > ii ? 2 - ii : ii;
			const uint64_t value  = uint64_t(packComponent(pp.kind, pp.bits[ii], _values[source], _raw) ) << (bit % 8);

			for (uint32_t byte = 0; byte < 5 && bit / 8 + byte < 16; ++byte)
			{
				_out[bit / 8 + byte] |= uint8_t(value >> (byte * 8) );
			}
			bit += pp.bits[ii];
		}
		return bit / 8;
	}

	VkClearColorValue clearValue(Format::Enum _format, const uint32_t _values[4], bool _raw)
	{
		VkClearColorValue result;
		memcpy(result.uint32, _values, sizeof(result.uint32) );

		const Parts pp = parts(_format);

		for (uint32_t ii = 0; ii < 4; ++ii)
		{
			const uint32_t bits = pp.bits[pp.bgra && 3 > ii ? 2 - ii : ii];

			if (0 == bits || 32 == bits)
			{
				continue;
			}
			if (Kind::Uint == pp.kind || Kind::Sint == pp.kind)
			{
				const uint32_t low = lowBits(_values[ii], bits);
				result.uint32[ii] = Kind::Sint == pp.kind && 0 != (low >> (bits - 1) ) ? low | ~( (1u << bits) - 1) : low;
			}
			else if (_raw)
			{
				const uint32_t low = lowBits(_values[ii], bits);
				switch (pp.kind)
				{
				case Kind::Unorm: result.float32[ii] = float(double(low) / double( (UINT64_C(1) << bits) - 1) ); break;
				case Kind::Snorm: result.float32[ii] = float(double(int32_t(low << (32 - bits) ) >> (32 - bits) ) / double( (UINT64_C(1) << (bits - 1) ) - 1) ); break;
				case Kind::Float: result.float32[ii] = 16 == bits ? smallFloatValue(low, 10, true) : smallFloatValue(low, bits - 5, false); break;
				default: break;
				}
			}
		}
		return result;
	}

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
