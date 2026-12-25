/*
 * nue::d3d on Vulkan: reads a SPIR-V module, compares it with the caller's table and gives its descriptors the renderer's numbers. See nue_d3d_vk.h.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk.h"

#include <stdarg.h>
#include <stdio.h>

namespace bgfx { namespace nue { namespace d3d
{
	namespace
	{
		// The few numbers of the SPIR-V specification that are needed.
		enum Op : uint32_t
		{
			OpEntryPoint = 15, OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23, OpTypeImage = 25, OpTypeSampler = 26, OpTypeSampledImage = 27, OpTypeArray = 28,
			OpTypeRuntimeArray = 29, OpTypeStruct = 30, OpTypePointer = 32, OpConstant = 43, OpFunction = 54, OpFunctionEnd = 56, OpFunctionCall = 57, OpVariable = 59, OpImageTexelPointer = 60,
			OpLoad = 61, OpStore = 62, OpAccessChain = 65, OpInBoundsAccessChain = 66, OpPtrAccessChain = 67, OpArrayLength = 68, OpDecorate = 71, OpMemberDecorate = 72,
			OpCopyObject = 83
		};
		enum Decoration : uint32_t { Block = 2, BufferBlock = 3, BuiltIn = 11, NonWritable = 24, Location = 30, Index = 32, BindingNumber = 33, DescriptorSet = 34 };
		enum StorageClass : uint32_t { UniformConstant = 0, Input = 1, Uniform = 2, Output = 3, StorageBuffer = 12 };
		constexpr uint32_t kViewportIndex = 10;
		constexpr uint32_t kNone = UINT32_MAX;

		struct Id
		{
			uint32_t op = 0;
			uint32_t at = 0;            //!< word of the instruction that made it
			uint32_t location = kNone, index = 0, set = kNone, binding = kNone, builtIn = kNone;
			uint32_t setAt = 0, bindingAt = 0;
			bool     block = false, bufferBlock = false, nonWritable = false, used = false;
		};

		struct Reader
		{
			const std::vector<uint32_t>& code;
			std::vector<Id> ids;

			const uint32_t* words(uint32_t _id) const { return &code[ids[_id].at]; }
			bool valid(uint32_t _id) const { return _id < ids.size() && 0 != ids[_id].op; }

			/// The type a variable shows, without the pointer and without arrays. `_count`: elements of the arrays.
			uint32_t variableType(uint32_t _variable, uint32_t* _count) const
			{
				uint32_t type = words(words(_variable)[1])[3];
				*_count = 1;
				for (uint32_t depth = 0; depth < 8 && (OpTypeArray == ids[type].op || OpTypeRuntimeArray == ids[type].op); ++depth)
				{
					if (OpTypeArray == ids[type].op) { *_count *= words(words(type)[3])[3]; }
					else                             { *_count = 0; }
					type = words(type)[2];
				}
				return type;
			}

			Numeric::Enum numeric(uint32_t _type) const
			{
				if (valid(_type) && OpTypeVector == ids[_type].op) { _type = words(_type)[2]; }
				if (!valid(_type) )                                { return Numeric::Float; }
				return OpTypeInt == ids[_type].op ? (0 != words(_type)[3] ? Numeric::Sint : Numeric::Uint) : Numeric::Float;
			}
		};

		bool fail(std::string* _error, const char* _format, ...)
		{
			char text[512];
			va_list args;
			va_start(args, _format);
			vsnprintf(text, sizeof(text), _format, args);
			va_end(args);
			*_error = text;
			return false;
		}

		const char* typeName(BindingType::Enum _type)
		{
			static const char* s_names[] = { "constant buffer", "texture", "typed buffer", "raw buffer", "sampler", "storage texture", "typed storage buffer", "storage buffer", "counter", "constant buffer as storage" };
			return s_names[_type];
		}

		Dim::Enum imageDim(const uint32_t* _image)
		{
			const bool arrayed = 0 != _image[5];
			const bool multi   = 0 != _image[6];
			switch (_image[3])
			{
			case 0: return arrayed ? Dim::Tex1DArray : Dim::Tex1D;
			case 1: return multi ? (arrayed ? Dim::Tex2DMSArray : Dim::Tex2DMS) : (arrayed ? Dim::Tex2DArray : Dim::Tex2D);
			case 2: return Dim::Tex3D;
			case 3: return arrayed ? Dim::CubeArray : Dim::Cube;
			default: return Dim::Buffer;
			}
		}

		/// Is the variable what the table says?
		bool matches(const Reader& _reader, uint32_t _variable, const Binding& _binding, std::string* _error)
		{
			uint32_t count;
			const uint32_t type  = _reader.variableType(_variable, &count);
			const uint32_t klass = _reader.words(_variable)[3];
			const Id& id = _reader.ids[type];
			const auto wrong = [&](const char* _is) { return fail(_error, "set %u binding %u is %s, the table says %s", _binding.set, _binding.binding, _is, typeName(_binding.type) ); };

			if (count != _binding.count)
			{
				return fail(_error, "set %u binding %u: the module has %u descriptors, the table %u", _binding.set, _binding.binding, count, _binding.count);
			}

			if (OpTypeStruct == id.op)
			{
				const bool storage = StorageBuffer == klass || id.bufferBlock;
				const bool wantStorage = BindingType::RawBuffer == _binding.type || BindingType::StorageBuffer == _binding.type || BindingType::Counter == _binding.type || BindingType::ConstantStorage == _binding.type;
				return (storage ? wantStorage : BindingType::ConstantBuffer == _binding.type) || wrong(storage ? "a storage buffer block" : "a uniform block");
			}
			if (OpTypeSampler == id.op)
			{
				return BindingType::Sampler == _binding.type || wrong("a sampler");
			}
			if (OpTypeSampledImage == id.op)
			{
				return wrong("a texture and sampler in one (they have to be apart)");
			}
			if (OpTypeImage != id.op)
			{
				return wrong("something else");
			}

			const uint32_t* image = _reader.words(type);
			const Dim::Enum dim   = imageDim(image);
			const bool sampled = 1 == image[7];
			const BindingType::Enum is = Dim::Buffer == dim
				? (sampled ? BindingType::TexelBuffer : BindingType::StorageTexelBuffer)
				: (sampled ? BindingType::Texture     : BindingType::StorageTexture)
				;

			if (is != _binding.type)
			{
				return wrong(typeName(is) );
			}
			if (Dim::Buffer != dim && dim != _binding.dim)
			{
				return fail(_error, "set %u binding %u: the module has shape %d, the table %d", _binding.set, _binding.binding, dim, _binding.dim);
			}
			return _reader.numeric(image[2]) == _binding.numeric
				|| fail(_error, "set %u binding %u: the module has components of type %d, the table %d", _binding.set, _binding.binding, _reader.numeric(image[2]), _binding.numeric);
		}
	}

	bool readSpirv(const ShaderDesc& _desc, uint32_t _set, SpirvInfo* _info, std::string* _error)
	{
		const uint32_t numWords = _desc.codeSize / 4;

		if (NULL == _desc.code || 5 > numWords || 0 != _desc.codeSize % 4 || 0x07230203 != _desc.code[0])
		{
			return fail(_error, "not a SPIR-V module");
		}

		std::vector<uint32_t>& code = _info->code;
		code.assign(_desc.code, _desc.code + numWords);

		static const uint32_t s_models[] = { 0, 1, 2, 3, 4, 5 }; // Vertex, TessellationControl, TessellationEvaluation, Geometry, Fragment, GLCompute
		Reader reader{ code, {} };
		if (code[3] > (4u << 20) )
		{
			return fail(_error, "not a SPIR-V module (too many ids)");
		}
		reader.ids.resize(code[3]);
		std::vector<Id>& ids = reader.ids;

		std::vector<uint32_t> variables;
		uint32_t firstDecoration = 0;
		bool     entry = false;
		bool     inFunctions = false, open = false;

		for (uint32_t at = 5; at < numWords;)
		{
			const uint32_t op     = code[at] & 0xffff;
			const uint32_t length = code[at] >> 16;
			const uint32_t* words = &code[at];

			if (0 == length || at + length > numWords)
			{
				return fail(_error, "the module is cut at word %u", at);
			}

			const auto define = [&](uint32_t _result, uint32_t _least)
			{
				if (_least > length || words[_result] >= ids.size() ) { return false; }
				ids[words[_result] ].op = op;
				ids[words[_result] ].at = at;
				return true;
			};
			const auto use = [&](uint32_t _word) { if (_word < length && words[_word] < ids.size() ) { ids[words[_word] ].used = true; } };
			bool ok = true;

			switch (op)
			{
			case OpEntryPoint:
				if (4 <= length && s_models[_desc.stage] == words[1] && 0 != memchr(&words[3], 0, (length - 3) * 4) && 0 == strcmp( (const char*)&words[3], _desc.entryPoint) )
				{
					entry = true;
				}
				break;

			case OpDecorate:
				firstDecoration = 0 == firstDecoration ? at : firstDecoration;
				ok = 3 <= length && words[1] < ids.size();
				if (ok)
				{
					Id& id = ids[words[1] ];
					const uint32_t value = 3 < length ? words[3] : 0;
					switch (words[2])
					{
					case Block:         id.block       = true;  break;
					case BufferBlock:   id.bufferBlock = true;  break;
					case NonWritable:   id.nonWritable = true;  break;
					case BuiltIn:       id.builtIn     = value; break;
					case Location:      id.location    = value; break;
					case Index:         id.index       = value; break;
					case BindingNumber: id.binding = value; id.bindingAt = at + 3; break;
					case DescriptorSet: id.set     = value; id.setAt     = at + 3; break;
					default: break;
					}
				}
				break;

			case OpMemberDecorate:
				firstDecoration = 0 == firstDecoration ? at : firstDecoration;
				if (5 <= length && BuiltIn == words[3] && kViewportIndex == words[4]) { _info->viewportIndex = true; }
				break;

			case OpTypeInt:                        ok = define(1, 4); break;
			case OpTypeFloat:                      ok = define(1, 3); break;
			case OpTypeVector:                     ok = define(1, 4); break;
			case OpTypeImage:                      ok = define(1, 9); break;
			case OpTypeSampler:                    ok = define(1, 2); break;
			case OpTypeSampledImage:               ok = define(1, 3); break;
			case OpTypeArray:                      ok = define(1, 4) && reader.valid(words[2]) && reader.valid(words[3]); break;
			case OpTypeRuntimeArray:               ok = define(1, 3) && reader.valid(words[2]); break;
			case OpTypeStruct:                     ok = define(1, 2); break;
			case OpTypePointer:                    ok = define(1, 4); break;
			case OpConstant:                       ok = define(2, 4); break;
			case OpVariable:
				ok = define(2, 4) && reader.valid(words[1]) && OpTypePointer == ids[words[1] ].op;
				if (ok && !inFunctions) { variables.push_back(words[2]); }
				break;

			case OpFunction:    inFunctions = open = true; break;
			case OpFunctionEnd: open = false; break;
			case OpLoad: case OpAccessChain: case OpInBoundsAccessChain: case OpPtrAccessChain: case OpImageTexelPointer: case OpArrayLength: case OpCopyObject:
				use(3);
				break;
			case OpStore: use(1); break;
			case OpFunctionCall:
				for (uint32_t ii = 4; ii < length; ++ii) { use(ii); }
				break;
			default: break;
			}

			if (!ok)
			{
				return fail(_error, "the module is not valid at word %u (instruction %u)", at, op);
			}
			at += length;
		}

		if (open)
		{
			return fail(_error, "the module is cut at its end");
		}
		if (!entry)
		{
			return fail(_error, "the module has no entry point \"%s\" for this stage", _desc.entryPoint);
		}

		std::vector<uint32_t> readOnly;

		for (uint32_t variable : variables)
		{
			Id& id = ids[variable];
			const uint32_t klass = code[id.at + 3];

			if (!reader.valid(code[ids[code[id.at + 1] ].at + 3]) )
			{
				// a type this reader does not know (a matrix, a bool): fine for inputs and outputs, not for descriptors
				if (kNone != id.set || kNone != id.binding) { return fail(_error, "set %u binding %u has a type that no descriptor has", id.set, id.binding); }
				continue;
			}

			uint32_t count;
			switch (klass)
			{
			case Input:
				if (Stage::Vertex == _desc.stage && 32 > id.location)
				{
					const Numeric::Enum numeric = reader.numeric(reader.variableType(variable, &count) );
					for (uint32_t ii = 0; ii < count && 32 > id.location + ii; ++ii)
					{
						_info->inputs |= 1u << (id.location + ii);
						_info->inputNumeric[id.location + ii] = numeric;
					}
				}
				break;

			case Output:
				_info->viewportIndex |= kViewportIndex == id.builtIn;
				if (Stage::Pixel == _desc.stage && 32 > id.location)
				{
					reader.variableType(variable, &count);
					_info->dualSource |= 0 != id.index;
					for (uint32_t ii = 0; ii < count && 32 > id.location + ii; ++ii) { _info->outputs |= 1u << (id.location + ii); }
				}
				break;

			case UniformConstant:
			case Uniform:
			case StorageBuffer:
				{
					const uint32_t set = kNone == id.set ? 0 : id.set;
					uint32_t found = kNone;

					for (uint32_t ii = 0; ii < _desc.numBindings; ++ii)
					{
						if (_desc.bindings[ii].set == set && _desc.bindings[ii].binding == id.binding) { found = ii; }
					}
					if (kNone == found)
					{
						if (id.used) { return fail(_error, "set %u binding %u is used by the shader and is not in the table", set, id.binding); }
						break;
					}
					if (!matches(reader, variable, _desc.bindings[found], _error) )
					{
						return false;
					}
					if (0 == id.setAt || 0 == id.bindingAt)
					{
						return fail(_error, "binding %u has no DescriptorSet or no Binding decoration", id.binding);
					}
					code[id.setAt]     = _set;
					code[id.bindingAt] = found;

					const BindingType::Enum bound = _desc.bindings[found].type;
					if ( (BindingType::RawBuffer == bound || BindingType::ConstantStorage == bound) && !id.nonWritable) { readOnly.push_back(variable); }
				}
				break;

			default:
				break;
			}
		}

		if (!readOnly.empty() && 0 != firstDecoration)
		{
			// Says that these buffers are only read: devices without writes in the vertex or pixel stage take the shader then.
			std::vector<uint32_t> more;
			for (uint32_t variable : readOnly)
			{
				more.push_back( (3u << 16) | OpDecorate);
				more.push_back(variable);
				more.push_back(NonWritable);
			}
			code.insert(code.begin() + firstDecoration, more.begin(), more.end() );
		}
		return true;
	}

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
