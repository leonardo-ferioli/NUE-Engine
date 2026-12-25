/*
 * NUE patch for bgfx: bgfx/nue_native.h (see there). The renderers call into this file through nue_native_p.h.
 */
#include "bgfx_p.h"
#include "nue_native_p.h"

#include <initializer_list>
#include <string>
#include <vector>

namespace bgfx
{
#if BGFX_CONFIG_RENDERER_DIRECT3D11
	namespace d3d11 { bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info); }
#endif
#if BGFX_CONFIG_RENDERER_DIRECT3D12
	namespace d3d12 { bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info); }
#endif
#if BGFX_CONFIG_RENDERER_VULKAN
	namespace vk { bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info); }
#endif
#if BGFX_CONFIG_RENDERER_METAL
	namespace mtl { bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info); }
#endif

namespace nue
{
	namespace
	{
		bx::Mutex s_mutex;
		PassSlot  s_pending[kMaxNativePasses];
		uint32_t  s_numPending = 0;

		std::vector<std::string>& extensions(bool _deviceLevel)
		{
			static std::vector<std::string> instance;
			static std::vector<std::string> device;
			return _deviceLevel ? device : instance;
		}
	}

	bool scheduleNativePass(ViewId _afterView, NativePassFn _fn, void* _userData)
	{
		if (NULL == _fn
		||  _afterView >= BGFX_CONFIG_MAX_VIEWS)
		{
			return false;
		}

		bx::MutexScope scope(s_mutex);

		if (s_numPending >= kMaxNativePasses)
		{
			return false;
		}

		s_pending[s_numPending++] = { _afterView, 0, _fn, _userData };
		return true;
	}

	void takePending(PassSlot* _slots, uint32_t* _count, const ViewId* _viewOrder)
	{
		bx::MutexScope scope(s_mutex);
		*_count = s_numPending;

		for (uint32_t ii = 0; ii < s_numPending; ++ii)
		{
			_slots[ii]       = s_pending[ii];
			_slots[ii].order = _viewOrder[s_pending[ii].afterView];
		}

		s_numPending = 0;
	}

	bool getNativeTextureInfo(TextureHandle _handle, NativeTextureInfo* _info)
	{
		if (NULL == _info
		||  !isValid(_handle) )
		{
			return false;
		}

		bx::memSet(_info, 0, sizeof(*_info) );

		switch (getRendererType() )
		{
#if BGFX_CONFIG_RENDERER_DIRECT3D11
		case RendererType::Direct3D11: return d3d11::nueTextureInfo(_handle, _info);
#endif
#if BGFX_CONFIG_RENDERER_DIRECT3D12
		case RendererType::Direct3D12: return d3d12::nueTextureInfo(_handle, _info);
#endif
#if BGFX_CONFIG_RENDERER_VULKAN
		case RendererType::Vulkan:     return vk::nueTextureInfo(_handle, _info);
#endif
#if BGFX_CONFIG_RENDERER_METAL
		case RendererType::Metal:      return mtl::nueTextureInfo(_handle, _info);
#endif
		default: break;
		}

		return false;
	}

	void addVulkanExtension(const char* _name, bool _deviceLevel)
	{
		if (NULL == _name
		||  '\0' == _name[0])
		{
			return;
		}

		bx::MutexScope scope(s_mutex);
		std::vector<std::string>& list = extensions(_deviceLevel);

		for (const std::string& name : list)
		{
			if (name == _name)
			{
				return;
			}
		}

		list.push_back(_name);
	}

	uint32_t extraVulkanExtensions(bool _deviceLevel, const char** _out, uint32_t _capacity)
	{
		bx::MutexScope scope(s_mutex);
		const std::vector<std::string>& list = extensions(_deviceLevel);
		uint32_t count = 0;

		for (const std::string& name : list)
		{
			if (count >= _capacity)
			{
				break;
			}

			_out[count++] = name.c_str();
		}

		return count;
	}

} // namespace nue
} // namespace bgfx

namespace bgfx
{
namespace nue
{
	namespace
	{
		bx::Mutex s_statsMutex;
		PassStats s_statsCurrent = {};
		PassStats s_statsLast    = {};
		DrawStats s_drawsLast    = {};
		uint16_t  s_lastFramebuffer = UINT16_MAX - 1;
	}

	void statsPassBegin(uint16_t _framebuffer, uint32_t _width, uint32_t _height, bool _hasColor, bool _hasDepth, bool _hasStencil, uint16_t _flags)
	{
		bx::MutexScope scope(s_statsMutex);
		PassStats& s = s_statsCurrent;
		++s.passes;
		s.sameTarget += _framebuffer == s_lastFramebuffer ? 1 : 0;
		s_lastFramebuffer = _framebuffer;

		if (_hasColor)
		{
			if (0 != (_flags & BGFX_CLEAR_COLOR) )
			{
				++s.colorCleared;
			}
			else if (0 == (_flags & kLoadDontCareColor) )
			{
				++s.colorLoaded;
			}
		}

		const bool loadDepthStencil = 0 == (_flags & kLoadDontCareDepthStencil);

		if (_hasDepth)
		{
			if (0 != (_flags & BGFX_CLEAR_DEPTH) )
			{
				++s.depthCleared;

				// the depth is cleared and the stencil of the same buffer is not: the buffer is read all the same
				s.stencilLoaded += (_hasStencil && loadDepthStencil && 0 == (_flags & BGFX_CLEAR_STENCIL) ) ? 1 : 0;
			}
			else if (loadDepthStencil)
			{
				++s.depthLoaded;
			}

			s.depthStored += 0 != (_flags & BGFX_CLEAR_DISCARD_DEPTH) ? 0 : 1;
		}

		s.pixels += (_width * _height) / 1000;
	}

	void statsFrameEnd()
	{
		bx::MutexScope scope(s_statsMutex);
		s_statsLast    = s_statsCurrent;
		s_statsCurrent = {};
		s_lastFramebuffer = UINT16_MAX - 1;
	}

	void statsDraws(const DrawStats& _stats)
	{
		bx::MutexScope scope(s_statsMutex);
		s_drawsLast = _stats;
	}

	bool getDrawStats(DrawStats* _stats)
	{
		if (NULL == _stats)
		{
			return false;
		}

		bx::MutexScope scope(s_statsMutex);
		*_stats = s_drawsLast;
		return true;
	}

	bool getPassStats(PassStats* _stats)
	{
		if (NULL == _stats)
		{
			return false;
		}

		bx::MutexScope scope(s_statsMutex);
		*_stats = s_statsLast;
		return true;
	}

	// ---- GPU time per render pass, swap chain creations ---------------------------------------------------------------------------------------

	namespace
	{
		bool     s_passTimes = false;
		PassTime s_passTimesLast[kMaxPassTimes];
		uint32_t s_passTimesNum    = 0;
		uint32_t s_passTimesSerial = 0;
		uint64_t s_passTimesSpan   = 0;
		SwapChainInfo  s_swapChain = {};
		ImageCreations s_imageCreations = {};
		float          s_maxAnisotropy = 0.0f;
		std::string    s_vulkanApplicationName;
		std::string    s_vulkanEngineName;
	}

	void setVulkanApplicationInfo(const char* _applicationName, const char* _engineName)
	{
		s_vulkanApplicationName = NULL != _applicationName ? _applicationName : "";
		s_vulkanEngineName      = NULL != _engineName      ? _engineName      : "";
	}

	const char* vulkanApplicationName()
	{
		return s_vulkanApplicationName.empty() ? "bgfx" : s_vulkanApplicationName.c_str();
	}

	const char* vulkanEngineName()
	{
		return s_vulkanEngineName.empty() ? "bgfx" : s_vulkanEngineName.c_str();
	}

	void setPassTimes(bool _enable)
	{
		bx::MutexScope scope(s_statsMutex);
		s_passTimes = _enable;
	}

	bool passTimesEnabled()
	{
		return s_passTimes;
	}

	void passTimesPublish(const PassTime* _times, uint32_t _num, uint64_t _spanNs)
	{
		bx::MutexScope scope(s_statsMutex);
		s_passTimesNum = bx::min<uint32_t>(_num, kMaxPassTimes);
		bx::memCopy(s_passTimesLast, _times, s_passTimesNum * sizeof(PassTime) );
		s_passTimesSpan = _spanNs;
		++s_passTimesSerial;
	}

	uint32_t getPassTimes(PassTime* _out, uint32_t _max, uint32_t* _serial, uint64_t* _spanNs)
	{
		bx::MutexScope scope(s_statsMutex);

		if (NULL != _serial)
		{
			*_serial = s_passTimesSerial;
		}

		if (NULL != _spanNs)
		{
			*_spanNs = s_passTimesSpan;
		}

		if (NULL != _out)
		{
			bx::memCopy(_out, s_passTimesLast, bx::min<uint32_t>(_max, s_passTimesNum) * sizeof(PassTime) );
		}

		return s_passTimesNum;
	}

	namespace
	{
		bool s_swapChainAttachmentOnly = false;
	}

	void setVulkanSwapChainAttachmentOnly(bool _attachmentOnly)
	{
		s_swapChainAttachmentOnly = _attachmentOnly;
	}

	bool swapChainAttachmentOnly()
	{
		return s_swapChainAttachmentOnly;
	}

	void swapChainCreated(uint32_t _width, uint32_t _height, uint32_t _images, uint32_t _presentMode, uint32_t _rotation, uint32_t _usage)
	{
		bx::MutexScope scope(s_statsMutex);
		++s_swapChain.creations;
		s_swapChain.width       = _width;
		s_swapChain.height      = _height;
		s_swapChain.images      = _images;
		s_swapChain.presentMode = _presentMode;
		s_swapChain.rotation    = _rotation;
		s_swapChain.usage       = _usage;
	}

	uint32_t getSwapChainCreations()
	{
		bx::MutexScope scope(s_statsMutex);
		return s_swapChain.creations;
	}

	void getSwapChainInfo(SwapChainInfo* _info)
	{
		bx::MutexScope scope(s_statsMutex);

		if (NULL != _info)
		{
			*_info = s_swapChain;
		}
	}

	void statsImageCreated(bool _renderTarget, uint32_t _width, uint32_t _height)
	{
		bx::MutexScope scope(s_statsMutex);
		++s_imageCreations.images;
		s_imageCreations.renderTargets += _renderTarget ? 1 : 0;
		s_imageCreations.pixels += uint64_t(_width) * _height;
	}

	void getImageCreations(ImageCreations* _out)
	{
		bx::MutexScope scope(s_statsMutex);

		if (NULL != _out)
		{
			*_out = s_imageCreations;
		}
	}

	void setMaxAnisotropy(float _cap)
	{
		bx::MutexScope scope(s_statsMutex);
		s_maxAnisotropy = _cap;
	}

	float clampAnisotropy(float _deviceLimit)
	{
		const float cap = s_maxAnisotropy;
		return cap >= 1.0f ? bx::min(cap, _deviceLimit) : _deviceLimit;
	}

	// ---- swap chain pre-rotation -------------------------------------------------------------------------------------------------------------

	namespace
	{
		bool     s_prerotate        = false;
		uint32_t s_prerotateSim     = 0; // rotation index
		uint32_t s_prerotateCurrent = 0; // rotation index of the last swap chain created
	}

	void setVulkanPrerotate(bool _enable, uint32_t _simulateDegrees)
	{
		s_prerotate    = _enable;
		s_prerotateSim = (90 == _simulateDegrees) ? 1 : (180 == _simulateDegrees) ? 2 : (270 == _simulateDegrees) ? 3 : 0;
	}

	uint32_t getVulkanRotation()
	{
		return s_prerotateCurrent * 90;
	}

	bool prerotateEnabled()
	{
		return s_prerotate;
	}

	uint32_t prerotateSimulated()
	{
		return s_prerotateSim;
	}

	void prerotateReport(uint32_t _rot)
	{
		s_prerotateCurrent = _rot;
	}

	namespace
	{
		// the SPIR-V opcodes and enumerants the rotation needs (SPIR-V specification, unified1)
		enum : uint32_t
		{
			kSpvMagic              = 0x07230203,
			kOpEntryPoint          = 15,
			kOpTypeInt             = 21,
			kOpTypeVector          = 23,
			kOpTypeStruct          = 30,
			kOpTypePointer         = 32,
			kOpConstant            = 43,
			kOpFunction            = 54,
			kOpFunctionEnd         = 56,
			kOpVariable            = 59,
			kOpLoad                = 61,
			kOpStore               = 62,
			kOpAccessChain         = 65,
			kOpDecorate            = 71,
			kOpMemberDecorate      = 72,
			kOpCompositeExtract    = 81,
			kOpCompositeInsert     = 82,
			kOpFNegate             = 127,
			kOpReturn              = 253,
			kExecutionModelVertex  = 0,
			kDecorationBuiltIn     = 11,
			kBuiltInPosition       = 0,
			kStorageClassOutput    = 3,
		};

		struct SpvPointer { uint32_t id, storage, type; };
		struct SpvVector  { uint32_t id, component, count; };
		struct SpvVar     { uint32_t id, pointerType, storage; };
		struct SpvConst   { uint32_t id, type, value; };
		struct SpvStruct  { uint32_t id; std::vector<uint32_t> members; };

		void spvEmit(std::vector<uint32_t>& _out, uint32_t _op, std::initializer_list<uint32_t> _operands)
		{
			_out.push_back( (uint32_t(_operands.size() + 1) << 16) | _op);
			_out.insert(_out.end(), _operands.begin(), _operands.end() );
		}
	}

	bool spirvReadsVertexIndex(const uint32_t* _code, uint32_t _numWords)
	{
		if (NULL == _code
		||  _numWords < 5
		||  kSpvMagic != _code[0])
		{
			return true;
		}

		for (uint32_t pos = 5; pos < _numWords;)
		{
			const uint32_t op    = _code[pos] & 0xffff;
			const uint32_t count = _code[pos] >> 16;

			if (0 == count
			||  pos + count > _numWords)
			{
				return true;
			}

			const uint32_t at = kOpDecorate == op ? 2 : kOpMemberDecorate == op ? 3 : 0; // OpDecorate target decoration ..., OpMemberDecorate type member decoration ...

			if (0 != at
			&&  count > at + 1
			&&  kDecorationBuiltIn == _code[pos + at])
			{
				const uint32_t builtIn = _code[pos + at + 1];

				if (5    == builtIn   // VertexId
				||  42   == builtIn   // VertexIndex
				||  4424 == builtIn)  // BaseVertex
				{
					return true;
				}
			}

			pos += count;
		}

		return false;
	}

	bool spirvRotatePosition(const uint32_t* _code, uint32_t _numWords, uint32_t _rot, std::vector<uint32_t>& _out)
	{
		_out.clear();

		if (NULL == _code
		||  _numWords < 5
		||  kSpvMagic != _code[0]
		||  _rot < 1
		||  _rot > 3)
		{
			return false;
		}

		uint32_t entry        = 0; // the vertex entry point's function
		uint32_t posVar       = 0; // a variable decorated BuiltIn Position ...
		uint32_t posStruct    = 0; // ... or a member of a block (gl_PerVertex)
		uint32_t posMember    = 0;
		uint32_t firstFunc    = 0; // word offset of the first OpFunction: new types and constants go right before it
		uint32_t intType      = 0;
		std::vector<SpvPointer> pointers;
		std::vector<SpvVector>  vectors;
		std::vector<SpvVar>     vars;
		std::vector<SpvConst>   consts;
		std::vector<SpvStruct>  structs;
		std::vector<uint32_t>   returns; // word offsets of the OpReturn instructions of the entry point

		bool inEntry = false;

		for (uint32_t pos = 5; pos < _numWords;)
		{
			const uint32_t op    = _code[pos] & 0xffff;
			const uint32_t count = _code[pos] >> 16;

			if (0 == count
			||  pos + count > _numWords)
			{
				return false;
			}

			const uint32_t* in = &_code[pos];

			switch (op)
			{
			case kOpEntryPoint:
				if (count >= 3 && kExecutionModelVertex == in[1] && 0 == entry)
				{
					entry = in[2];
				}
				break;

			case kOpDecorate:
				if (count >= 4 && kDecorationBuiltIn == in[2] && kBuiltInPosition == in[3])
				{
					posVar = in[1];
				}
				break;

			case kOpMemberDecorate:
				if (count >= 5 && kDecorationBuiltIn == in[3] && kBuiltInPosition == in[4])
				{
					posStruct = in[1];
					posMember = in[2];
				}
				break;

			case kOpTypeInt:
				if (count >= 4 && 32 == in[2] && 0 == intType)
				{
					intType = in[1];
				}
				break;

			case kOpTypeVector:
				if (count >= 4)
				{
					vectors.push_back({ in[1], in[2], in[3] });
				}
				break;

			case kOpTypeStruct:
				if (count >= 2)
				{
					SpvStruct st;
					st.id = in[1];
					st.members.assign(in + 2, in + count);
					structs.push_back(st);
				}
				break;

			case kOpTypePointer:
				if (count >= 4)
				{
					pointers.push_back({ in[1], in[2], in[3] });
				}
				break;

			case kOpConstant:
				if (4 == count)
				{
					consts.push_back({ in[2], in[1], in[3] });
				}
				break;

			case kOpVariable:
				if (count >= 4)
				{
					vars.push_back({ in[2], in[1], in[3] });
				}
				break;

			case kOpFunction:
				if (0 == firstFunc)
				{
					firstFunc = pos;
				}

				inEntry = count >= 3 && in[2] == entry && 0 != entry;
				break;

			case kOpFunctionEnd:
				inEntry = false;
				break;

			case kOpReturn:
				if (inEntry)
				{
					returns.push_back(pos);
				}
				break;

			default:
				break;
			}

			pos += count;
		}

		if (0 == entry
		||  0 == firstFunc
		||  returns.empty() )
		{
			return false;
		}

		const auto pointerOf = [&](uint32_t _id) -> const SpvPointer*
		{
			for (const SpvPointer& pointer : pointers)
			{
				if (pointer.id == _id)
				{
					return &pointer;
				}
			}

			return NULL;
		};

		// where the position is: a pointer to a vec4 the entry point stores into
		uint32_t vec4Type   = 0;
		uint32_t blockVar   = 0; // block case: the variable of the block
		uint32_t vec4OutPtr = 0; // block case: pointer type (Output, vec4)
		uint32_t memberIdx  = 0; // block case: the constant that selects the member

		if (0 != posVar)
		{
			const SpvPointer* pointer = NULL;

			for (const SpvVar& var : vars)
			{
				if (var.id == posVar)
				{
					pointer = pointerOf(var.pointerType);
				}
			}

			if (NULL == pointer)
			{
				return false;
			}

			vec4Type = pointer->type;
		}
		else if (0 != posStruct)
		{
			for (const SpvStruct& st : structs)
			{
				if (st.id == posStruct && posMember < st.members.size() )
				{
					vec4Type = st.members[posMember];
				}
			}

			for (const SpvVar& var : vars)
			{
				const SpvPointer* pointer = pointerOf(var.pointerType);

				if (NULL != pointer
				&&  pointer->type == posStruct
				&&  kStorageClassOutput == var.storage)
				{
					blockVar = var.id;
				}
			}

			if (0 == vec4Type
			||  0 == blockVar)
			{
				return false;
			}

			for (const SpvPointer& pointer : pointers)
			{
				if (kStorageClassOutput == pointer.storage && pointer.type == vec4Type)
				{
					vec4OutPtr = pointer.id;
				}
			}

			for (const SpvConst& constant : consts)
			{
				if (constant.type == intType && constant.value == posMember && 0 != intType)
				{
					memberIdx = constant.id;
				}
			}
		}
		else
		{
			return false;
		}

		uint32_t floatType = 0;

		for (const SpvVector& vector : vectors)
		{
			if (vector.id == vec4Type && 4 == vector.count)
			{
				floatType = vector.component;
			}
		}

		if (0 == floatType)
		{
			return false;
		}

		uint32_t bound = _code[3];

		_out.reserve(_numWords + 16 + uint32_t(returns.size() ) * 40);
		_out.insert(_out.end(), _code, _code + firstFunc);

		if (0 != blockVar)
		{
			if (0 == vec4OutPtr)
			{
				vec4OutPtr = bound++;
				spvEmit(_out, kOpTypePointer, { vec4OutPtr, kStorageClassOutput, vec4Type });
			}

			if (0 == memberIdx)
			{
				if (0 == intType)
				{
					intType = bound++;
					spvEmit(_out, kOpTypeInt, { intType, 32, 1 });
				}

				memberIdx = bound++;
				spvEmit(_out, kOpConstant, { intType, memberIdx, posMember });
			}
		}

		uint32_t from = firstFunc;

		for (uint32_t ret : returns)
		{
			_out.insert(_out.end(), _code + from, _code + ret);
			from = ret;

			uint32_t pointer = posVar;

			if (0 != blockVar)
			{
				pointer = bound++;
				spvEmit(_out, kOpAccessChain, { vec4OutPtr, pointer, blockVar, memberIdx });
			}

			const uint32_t value = bound++;
			const uint32_t x     = bound++;
			const uint32_t y     = bound++;
			const uint32_t negX  = bound++;
			const uint32_t negY  = bound++;
			const uint32_t step  = bound++;
			const uint32_t turned = bound++;

			spvEmit(_out, kOpLoad,             { vec4Type,  value, pointer });
			spvEmit(_out, kOpCompositeExtract, { floatType, x, value, 0 });
			spvEmit(_out, kOpCompositeExtract, { floatType, y, value, 1 });
			spvEmit(_out, kOpFNegate,          { floatType, negX, x });
			spvEmit(_out, kOpFNegate,          { floatType, negY, y });

			const uint32_t newX = (1 == _rot) ? y    : (2 == _rot) ? negX : negY;
			const uint32_t newY = (1 == _rot) ? negX : (2 == _rot) ? negY : x;

			spvEmit(_out, kOpCompositeInsert,  { vec4Type, step,   newX, value, 0 });
			spvEmit(_out, kOpCompositeInsert,  { vec4Type, turned, newY, step,  1 });
			spvEmit(_out, kOpStore,            { pointer, turned });
		}

		_out.insert(_out.end(), _code + from, _code + _numWords);
		_out[3] = bound;
		return true;
	}

} // namespace nue
} // namespace bgfx
