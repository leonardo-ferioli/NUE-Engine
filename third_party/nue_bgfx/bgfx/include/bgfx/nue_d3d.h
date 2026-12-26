/*
 * NUE's bgfx: rendering the way Direct3D 11 does it, next to bgfx's views and encoders. Not part of upstream bgfx. Guide: docs/NUE_BGFX.md in the NUE repository.
 *
 * What is different from the rest of bgfx: textures and samplers are bound apart, in sparse slots and per shader stage; constants are plain buffers bound with an offset
 * and a size; shaders are SPIR-V with a table that says which slot each descriptor reads; commands run in the order they were recorded, nothing is sorted; and work goes
 * to the GPU with submit(), not with bgfx::frame().
 *
 *   getCaps          what this device can do. Always look: `supported` is false on every renderer except Vulkan, and an Android GPU may have far fewer slots than a PC.
 *   CommandList      begin, record, end. submit() runs finished lists, in the order given.
 *   Serial           submit() returns one; isComplete / wait tell the CPU when the GPU is done with it.
 *
 * Threads. From bgfx::init to bgfx::shutdown these may be called from any thread, at the same time as each other and while other threads record: every create*, every
 * destroy, getCaps, getDesc, getSize, isFormatSupported, getPointer, submit, isComplete, wait, waitIdle, getLastSubmitted, getQueryResult, getStats.
 * A CommandList is used by one thread at a time (any thread, not always the same one): everything whose first parameter is a list, submit and destroy of it included.
 * Different lists may be recorded on different threads at once and may use the same objects. getBgfxTexture belongs to bgfx's API thread; setOptions goes before bgfx::init.
 * destroy gives up the caller's reference: a list that has the object bound or has recorded something with it, and the GPU, keep it until they are done. So an object may be
 * destroyed right after the last call that names it. What the caller has to order itself: destroy on one thread and a call that still names the object on another.
 *
 * Render passes. The first target GPUs are those of phones, which draw in tiles: every pass that begins loads its targets into tile memory and every one that ends stores
 * them, unless it is said that they need not (TargetActions). There are no hidden passes or copies of targets; commands run in recorded order, and an open pass ends when
 *   - setTargets or clearState changes the targets or their actions, or the list ends;
 *   - a dispatch, copy*, generateMips, clearStorage* or resolve is recorded; updateTexture; updateBuffer of a buffer this list has already used;
 *   - a draw reads (as texture, vertices, constants, arguments ...) or writes something that was written earlier in the list and that nothing has waited for yet, storage
 *     views that the draw before wrote included (beginStorageOverlap says that they do not collide), or reads a texture for the first time after it was a target;
 *   - discard names a bound target; the viewport changes and there are no targets at all.
 * It does not end for changes of shaders, state, slots or constants, clears of the whole bound target, queries, markers, allocTransient, mapDiscard, or updateBuffer of a
 * buffer that the list has not used before (that runs before the list). Clears wait for the pass that uses the target and become its load action.
 * So: uploads and compute work first, then the pass. Stats::renderPasses, targetLoads and targetStores show how it went.
 *
 * With bgfx: both use the same GPU queue. What submit() was given before bgfx::frame() runs before the frame's own commands, so a texture made with TextureFlag::Shared
 * can be drawn on here and shown by a bgfx view in the same frame (getBgfxTexture).
 *
 * Conventions of Direct3D: clip space has y up and z from 0 to 1, texel (0, 0) is the top left one, the front face is the one the rasterizer state says as seen on the
 * screen. The caller's shaders need no change for that: the renderer flips the viewport.
 * Hazards are the renderer's work, as in Direct3D 11: a target that is read as a texture later, a buffer written by a compute shader and then used by a draw, and so on.
 */
#ifndef BGFX_NUE_D3D_H_HEADER_GUARD
#define BGFX_NUE_D3D_H_HEADER_GUARD

#include <bgfx/bgfx.h>

namespace bgfx
{
namespace nue
{
namespace d3d
{
	/// Increased when a declaration below changes its meaning or its layout.
	constexpr uint32_t kInterfaceVersion = 3;

	// ---- Slots. These are the sizes of the binding tables, not of the hardware: see Caps.

	constexpr uint32_t kMaxTextureSlots  = 128; //!< t0 .. t127: textures and read-only buffers
	constexpr uint32_t kMaxSamplerSlots  = 16;  //!< s0 .. s15
	constexpr uint32_t kMaxConstantSlots = 16;  //!< b0 .. b15
	constexpr uint32_t kMaxStorageSlots  = 64;  //!< u0 .. u63: compute has its own; vertex, geometry and pixel share one table (Graphics)
	constexpr uint32_t kMaxVertexStreams = 32;
	constexpr uint32_t kMaxVertexElements = 32;
	constexpr uint32_t kMaxColorTargets  = 8;
	constexpr uint32_t kMaxViewports     = 16;
	constexpr uint32_t kWholeSize        = UINT32_MAX;
	constexpr uint32_t kAll              = UINT32_MAX; //!< all remaining mips / layers / vertices

	// ---- Objects. Opaque; NULL is "none".

	struct Buffer;
	struct Texture;
	struct View;            //!< a buffer or a texture as a shader or an output sees it (shader resource, storage, colour target, depth target)
	struct Sampler;
	struct Shader;
	struct InputLayout;
	struct BlendState;
	struct RasterState;
	struct DepthState;
	struct Query;
	struct CommandList;

	typedef uint64_t Serial; //!< of a submission; 0 is before the first one and always complete

	// ---- Formats of textures, views, typed buffers and vertex elements. The order of the letters is the order in memory, from the lowest bits up.

	struct Format
	{
		enum Enum : uint8_t
		{
			Unknown,

			R8Unorm,      R8Snorm,      R8Uint,      R8Sint,
			RG8Unorm,     RG8Snorm,     RG8Uint,     RG8Sint,
			RGBA8Unorm,   RGBA8Snorm,   RGBA8Uint,   RGBA8Sint,   RGBA8Srgb,
			BGRA8Unorm,   BGRA8Srgb,                                            //!< alpha of the X8 formats: give a swizzle to the view
			R16Unorm,     R16Snorm,     R16Uint,     R16Sint,     R16Float,
			RG16Unorm,    RG16Snorm,    RG16Uint,    RG16Sint,    RG16Float,
			RGBA16Unorm,  RGBA16Snorm,  RGBA16Uint,  RGBA16Sint,  RGBA16Float,
			R32Uint,      R32Sint,      R32Float,
			RG32Uint,     RG32Sint,     RG32Float,
			RGB32Uint,    RGB32Sint,    RGB32Float,                             //!< vertex elements and typed buffers
			RGBA32Uint,   RGBA32Sint,   RGBA32Float,
			RGB10A2Unorm, RGB10A2Uint,
			RG11B10Float,
			RGB9E5Float,
			B5G6R5Unorm,  B5G5R5A1Unorm, B4G4R4A4Unorm,

			D16,                                                                //!< depth: read by a shader as R16Unorm
			D32,                                                                //!< read as R32Float
			D24S8,                                                              //!< read as R32Float (depth) or R8Uint (View::stencil). Becomes D32S8 on a GPU without it: see isFormatSupported
			D32S8,

			BC1Unorm,     BC1Srgb,
			BC2Unorm,     BC2Srgb,
			BC3Unorm,     BC3Srgb,
			BC4Unorm,     BC4Snorm,
			BC5Unorm,     BC5Snorm,
			BC6HUfloat,   BC6HSfloat,
			BC7Unorm,     BC7Srgb,

			Etc2Rgb8Unorm,   Etc2Rgb8Srgb,                                      //!< what a phone has instead of BC
			Etc2Rgba8Unorm,  Etc2Rgba8Srgb,
			Astc4x4Unorm,    Astc4x4Srgb,
			Astc6x6Unorm,    Astc6x6Srgb,
			Astc8x8Unorm,    Astc8x8Srgb,

			Count
		};
	};

	struct FormatInfo
	{
		uint8_t blockWidth;  //!< texels; 1 unless compressed
		uint8_t blockHeight;
		uint8_t blockBytes;  //!< bytes of a texel or block; for depth formats, of the depth part in a copy (D16 2, others 4)
		bool    depth;
		bool    stencil;
	};
	FormatInfo getFormatInfo(Format::Enum _format);

	struct FormatUse
	{
		enum Enum : uint32_t
		{
			Sampled     = 0x01, //!< read by a shader
			Filtered    = 0x02, //!< with linear filtering
			ColorTarget = 0x04,
			Blend       = 0x08,
			DepthTarget = 0x10,
			Storage     = 0x20, //!< read and written by a shader
			Vertex      = 0x40,
			TexelBuffer = 0x80, //!< Buffer<T>
			StorageTexelBuffer = 0x100,
		};
	};
	/// All of the uses in the mask (FormatUse). D24S8 is reported for what it is, although creating one always works.
	bool isFormatSupported(Format::Enum _format, uint32_t _use);

	// ---- What the device can do

	struct Feature
	{
		enum Enum : uint32_t
		{
			GeometryShader       = 0x0001,
			IndependentBlend     = 0x0002, //!< another blend state for each target; without it the first one counts for all
			DualSourceBlend      = 0x0004,
			LogicOp              = 0x0008,
			MultiViewport        = 0x0010, //!< more than one viewport (the shader picks one: SV_ViewportArrayIndex)
			LayerFromVertex      = 0x0020, //!< SV_RenderTargetArrayIndex / SV_ViewportArrayIndex written by a vertex shader
			DepthClamp           = 0x0040, //!< RasterDesc::depthClip = false
			DepthBiasClamp       = 0x0080,
			Wireframe            = 0x0100,
			CustomBorderColor    = 0x0200, //!< any border colour; without it the nearest of transparent black, opaque black and opaque white
			InstanceStepRate     = 0x0400, //!< step rates other than 1 (0 included)
			DrawParameters       = 0x0800, //!< a shader may read BaseVertex / BaseInstance (needed to make SV_VertexID and SV_InstanceID start at 0, see draw)
			StorageFormatless    = 0x1000, //!< storage textures read and written without a format in the shader
			GraphicsStorage      = 0x2000, //!< storage views in the pixel shader
			VertexStorage        = 0x4000, //!< and in the vertex and geometry shader
			PreciseOcclusion     = 0x8000, //!< an occlusion query counts samples; without it the result is zero or not zero
			Timestamps           = 0x10000,
			IndirectCount        = 0x20000, //!< drawIndirect with a count buffer
			CubeArray            = 0x40000,
			NullDescriptors      = 0x80000, //!< an empty slot costs nothing (otherwise a small zero texture or buffer stands in)
			RobustBuffers        = 0x100000, //!< reads past the end of a buffer give zero, writes are dropped
			ResourceIndexing     = 0x200000, //!< arrays of textures indexed by a value that is the same for the whole draw
			SampleRateShading    = 0x400000,
			MinMaxFilter         = 0x800000, //!< SamplerDesc::reduction
			TextureBc            = 0x1000000, //!< all BC formats. Without it isFormatSupported may still say yes for some of them
			TextureEtc2          = 0x2000000, //!< all ETC2 formats
			TextureAstc          = 0x4000000, //!< all ASTC formats (LDR)
		};
	};

	struct Caps
	{
		bool        supported;               //!< false: no other function below does anything
		const char* reason;                  //!< why not (never NULL)
		uint32_t    features;                //!< Feature

		// Limits of what ONE shader uses (its table), whatever the slot numbers are
		uint32_t    maxTexturesPerStage;     //!< textures and typed buffers
		uint32_t    maxSamplersPerStage;
		uint32_t    maxConstantBuffersPerStage;
		uint32_t    maxStorageBuffersPerStage;  //!< raw and structured buffers, read-only ones included
		uint32_t    maxStorageTexturesPerStage;
		uint32_t    maxResourcesPerStage;    //!< all of the above together
		uint32_t    maxConstantBufferSize;   //!< bytes one BindingType::ConstantBuffer can show to a shader (Direct3D 11: 65536; Vulkan promises 16384). More: ConstantStorage
		uint32_t    maxStorageBufferSize;
		uint32_t    maxTexelBufferElements;
		uint32_t    maxDescriptorSets;       //!< bound at once, of the device. This renderer uses three (vertex, geometry, pixel); Vulkan promises four

		uint32_t    constantBufferAlign;     //!< the offset of setConstantBuffer is a multiple of this (at most 256), for ConstantBuffer and ConstantStorage
		uint32_t    storageBufferAlign;      //!< the same for View offsets of raw and structured buffers
		uint32_t    texelBufferAlign;
		uint32_t    copyRowAlign;            //!< best row pitch multiple for buffer <-> texture copies (any multiple of the block size works)

		uint32_t    maxVertexStreams;
		uint32_t    maxVertexElements;
		uint32_t    maxVertexStride;
		uint32_t    maxColorTargets;
		uint32_t    maxViewports;
		uint32_t    maxTextureSize;          //!< 2D
		uint32_t    maxTextureLayers;
		uint32_t    maxTextureSize3d;
		uint32_t    maxAnisotropy;
		float       maxLodBias;
		uint32_t    colorSampleCounts;       //!< mask: 1, 2, 4, 8 ... samples
		uint32_t    depthSampleCounts;
		uint32_t    maxComputeGroups[3];
		uint32_t    maxComputeGroupSize[3];
		uint32_t    maxComputeInvocations;
		uint32_t    maxComputeSharedMemory;
		double      timestampNs;             //!< nanoseconds per tick; queries already return nanoseconds
	};
	/// Valid from the return of bgfx::init to bgfx::shutdown; before and after, `supported` is false.
	const Caps& getCaps();

	// ---- Buffers

	struct BufferUse
	{
		enum Enum : uint32_t
		{
			Vertex      = 0x01,
			Index       = 0x02,
			Constant    = 0x04,
			TexelBuffer = 0x08, //!< views with a format
			Storage     = 0x10, //!< raw and structured views, read-only or not
			StorageTexel = 0x20, //!< storage views with a format
			Indirect    = 0x40,
			// Copies are always allowed.
		};
	};

	struct Memory
	{
		enum Enum : uint8_t
		{
			Gpu,      //!< fastest for the GPU; written with copies (updateBuffer), or by the GPU
			Upload,   //!< the CPU writes, the GPU reads; always mapped (getPointer)
			Readback, //!< the GPU writes (copies), the CPU reads; always mapped
		};
	};

	struct BufferDesc
	{
		uint32_t     size   = 0;
		uint32_t     use    = 0;             //!< BufferUse
		Memory::Enum memory = Memory::Gpu;
		const void*  data   = NULL;          //!< `size` bytes, or NULL: the content is undefined
	};
	Buffer* createBuffer(const BufferDesc& _desc);
	void    destroy(Buffer* _buffer);

	/// CPU address of an Upload or Readback buffer, for its whole life; NULL for Gpu memory. It is coherent: nothing to flush. The caller keeps away from what the GPU is
	/// still using ("no overwrite"), or records mapDiscard.
	void*    getPointer(Buffer* _buffer);
	uint32_t getSize(const Buffer* _buffer);

	// ---- Textures

	struct Dim
	{
		enum Enum : uint8_t { Buffer, Tex1D, Tex1DArray, Tex2D, Tex2DArray, Tex2DMS, Tex2DMSArray, Tex3D, Cube, CubeArray };
	};

	struct TextureFlag
	{
		enum Enum : uint32_t
		{
			Sampled     = 0x01,
			ColorTarget = 0x02,
			DepthTarget = 0x04,
			Storage     = 0x08,
			Cube        = 0x10,       //!< 2D with a multiple of 6 layers that is also viewed as a cube
			OtherFormats = 0x20,      //!< views may have another format of the same size ("typeless"). Without it only the sRGB twin is allowed
			Shared      = 0x40,       //!< getBgfxTexture works on it
		};
	};

	struct SubresourceData
	{
		const void* data;
		uint32_t    rowPitch;         //!< bytes from one row of texels (or blocks) to the next
		uint32_t    slicePitch;       //!< bytes from one depth slice to the next (3D)
	};

	struct TextureDesc
	{
		Dim::Enum    dim     = Dim::Tex2D;  //!< Tex1D, Tex2D or Tex3D (arrays, cubes and multisampling are said by the numbers and flags)
		Format::Enum format  = Format::Unknown;
		uint32_t     flags   = TextureFlag::Sampled;
		uint32_t     width   = 1;
		uint32_t     height  = 1;
		uint32_t     depth   = 1;
		uint32_t     layers  = 1;
		uint32_t     mips    = 1;           //!< 0: the full chain
		uint32_t     samples = 1;
		const SubresourceData* data = NULL; //!< layers * mips entries, mip by mip and then layer by layer (Direct3D's order), or NULL: undefined content
	};
	Texture* createTexture(const TextureDesc& _desc);
	void     destroy(Texture* _texture);
	void     getDesc(const Texture* _texture, TextureDesc* _desc); //!< `data` is NULL, `mips` is the real number

	/// The same image as a bgfx texture, for bgfx views, nue_gfx and the like. Shared textures only; call it on the API thread. The handle belongs to the caller
	/// (bgfx::destroy it before the texture). Only read it there. A frame sees every submit() made before its bgfx::frame(); bgfx renders on its own thread, so work submitted
	/// right after bgfx::frame() may show in that frame too: use two textures in turn, or bgfx::renderFrame on one thread, when that matters.
	TextureHandle getBgfxTexture(Texture* _texture);

	/// Direct3D's subresource number.
	inline uint32_t subresource(uint32_t _mip, uint32_t _layer, uint32_t _numMips) { return _mip + _layer * _numMips; }

	// ---- Views

	struct ViewKind
	{
		enum Enum : uint8_t
		{
			Sampled, //!< a texture, or a buffer with a format: SRV
			Raw,     //!< a raw or structured buffer that is only read: SRV
			Storage, //!< UAV
			Color,   //!< RTV
			Depth,   //!< DSV
		};
	};

	struct ViewDesc
	{
		ViewKind::Enum kind       = ViewKind::Sampled;
		Dim::Enum      dim        = Dim::Tex2D;      //!< Dim::Buffer for buffers
		Format::Enum   format     = Format::Unknown; //!< Unknown: the texture's; raw and structured buffers have none
		// Textures
		uint32_t       mip        = 0;
		uint32_t       mips       = kAll;            //!< Color, Depth and Storage: one
		uint32_t       layer      = 0;               //!< for Color and Storage views of a 3D texture: the first depth slice
		uint32_t       layers     = kAll;
		uint8_t        swizzle[4] = { 0, 1, 2, 3 };  //!< Sampled: 0 .. 3 = r, g, b, a of the texture, 4 = zero, 5 = one
		bool           stencil    = false;           //!< Sampled view of a depth-stencil texture: the stencil (R8Uint) and not the depth
		bool           readOnlyDepth   = false;      //!< Depth: may be bound as a texture at the same time
		bool           readOnlyStencil = false;
		// Buffers
		uint32_t       offset     = 0;               //!< bytes
		uint32_t       size       = kWholeSize;
		bool           counter    = false;           //!< Storage, structured: has a hidden counter (append / consume / IncrementCounter), bound as BindingType::Counter
	};
	View* createView(Texture* _texture, const ViewDesc& _desc);
	View* createView(Buffer* _buffer, const ViewDesc& _desc);
	void  destroy(View* _view);

	// ---- Samplers

	struct Filter { enum Enum : uint8_t { Point, Linear }; };
	struct Address { enum Enum : uint8_t { Wrap, Mirror, Clamp, Border, MirrorOnce }; };
	struct Compare { enum Enum : uint8_t { Never, Less, Equal, LessEqual, Greater, NotEqual, GreaterEqual, Always }; };
	struct Reduction { enum Enum : uint8_t { Average, Minimum, Maximum }; };

	struct SamplerDesc
	{
		Filter::Enum  minFilter = Filter::Linear;
		Filter::Enum  magFilter = Filter::Linear;
		Filter::Enum  mipFilter = Filter::Linear;
		Address::Enum addressU  = Address::Clamp;
		Address::Enum addressV  = Address::Clamp;
		Address::Enum addressW  = Address::Clamp;
		bool          comparison = false;            //!< SamplerComparisonState
		Compare::Enum compare    = Compare::Never;
		uint32_t      anisotropy = 1;                //!< more than 1: anisotropic, clamped to the caps
		float         lodBias    = 0.0f;
		float         minLod     = 0.0f;
		float         maxLod     = 1000.0f;
		float         border[4]  = { 0.0f, 0.0f, 0.0f, 0.0f };
		Reduction::Enum reduction = Reduction::Average; //!< Feature::MinMaxFilter
	};
	Sampler* createSampler(const SamplerDesc& _desc);
	void     destroy(Sampler* _sampler);

	// ---- Shaders

	struct Stage
	{
		enum Enum : uint8_t { Vertex, Hull, Domain, Geometry, Pixel, Compute, Count }; //!< Hull and Domain are not there yet: createShader refuses them
	};

	struct BindingType
	{
		enum Enum : uint8_t
		{
			ConstantBuffer,   //!< b#, a uniform block
			Texture,          //!< t#, a sampled image (OpTypeImage, sampled = 1)
			TexelBuffer,      //!< t#, a typed buffer (OpTypeImage, Buffer, sampled = 1)
			RawBuffer,        //!< t#, a raw or structured buffer as a storage buffer block that is only read
			Sampler,          //!< s#
			StorageTexture,   //!< u#, OpTypeImage, sampled = 2
			StorageTexelBuffer, //!< u#, a typed buffer
			StorageBuffer,    //!< u#, a raw or structured buffer as a storage buffer block
			Counter,          //!< u#, a storage buffer block with one uint: the hidden counter of the view in that slot
			ConstantStorage,  //!< b#, what setConstantBuffer has set there, as a storage buffer block that is only read: for constants larger than Caps::maxConstantBufferSize
			                  //!< or more of them than maxConstantBuffersPerStage. Counts as a storage buffer. Any buffer with BufferUse::Constant will do
		};
	};

	struct Numeric { enum Enum : uint8_t { Float, Uint, Sint }; };

	/// One descriptor of the SPIR-V module.
	struct Binding
	{
		BindingType::Enum type    = BindingType::ConstantBuffer;
		uint8_t           slot    = 0;             //!< Direct3D register: b, t, s or u by the type
		uint8_t           count   = 1;             //!< an array of descriptors reads the slots slot .. slot + count - 1
		Dim::Enum         dim     = Dim::Tex2D;    //!< textures: what the shader declares. A view of another shape is adapted when it can be (2D <-> array of one, cube <-> array)
		Numeric::Enum     numeric = Numeric::Float; //!< textures and typed buffers: component type in the shader (what an empty slot has to look like)
		uint32_t          set     = 0;             //!< DescriptorSet and Binding decorations in the module. Any numbers: the renderer rewrites the set to its own
		uint32_t          binding = 0;             //!< unique within the module and its set
	};

	struct ShaderDesc
	{
		Stage::Enum     stage       = Stage::Vertex;
		const uint32_t* code        = NULL;        //!< SPIR-V 1.0 to 1.3 (1.5 where the device takes it), for Vulkan's memory layout. Copied
		uint32_t        codeSize    = 0;           //!< bytes
		const char*     entryPoint  = "main";
		const Binding*  bindings    = NULL;        //!< every descriptor the entry point uses; more is allowed, less is an error
		uint32_t        numBindings = 0;
		const char*     name        = NULL;        //!< for messages and debuggers
	};
	/// NULL when the module is not valid or needs more than the device has (`_error`, if given, gets the reason: static or valid until the next call on this thread).
	/// Stages meet by Location, as in SPIR-V: the outputs of one stage and the inputs of the next have the same numbers and types.
	Shader* createShader(const ShaderDesc& _desc, const char** _error = NULL);
	void    destroy(Shader* _shader);

	// ---- Input layouts

	struct VertexElement
	{
		uint32_t     location = 0;     //!< of the vertex shader's input
		Format::Enum format   = Format::RGBA32Float;
		uint32_t     stream   = 0;
		uint32_t     offset   = 0;     //!< bytes into the vertex
		bool         instance = false; //!< one per instance ...
		uint32_t     stepRate = 1;     //!< ... that is, a new one every so many instances (0: the same for all)
	};
	InputLayout* createInputLayout(const VertexElement* _elements, uint32_t _num);
	void         destroy(InputLayout* _layout);

	// ---- State objects. Equal descriptions give the same object (counted: destroy each one).

	struct Blend
	{
		enum Enum : uint8_t
		{
			Zero, One, SrcColor, InvSrcColor, SrcAlpha, InvSrcAlpha, DstAlpha, InvDstAlpha, DstColor, InvDstColor, SrcAlphaSat, Factor, InvFactor,
			Src1Color, InvSrc1Color, Src1Alpha, InvSrc1Alpha
		};
	};
	struct BlendOp { enum Enum : uint8_t { Add, Subtract, RevSubtract, Min, Max }; };
	struct LogicOp
	{
		enum Enum : uint8_t { Clear, Set, Copy, CopyInverted, Noop, Invert, And, Nand, Or, Nor, Xor, Equiv, AndReverse, AndInverted, OrReverse, OrInverted };
	};

	struct TargetBlend
	{
		bool          enable    = false;
		Blend::Enum   src       = Blend::One;
		Blend::Enum   dst       = Blend::Zero;
		BlendOp::Enum op        = BlendOp::Add;
		Blend::Enum   srcAlpha  = Blend::One;
		Blend::Enum   dstAlpha  = Blend::Zero;
		BlendOp::Enum opAlpha   = BlendOp::Add;
		uint8_t       writeMask = 0xf;            //!< 1 r, 2 g, 4 b, 8 a
	};
	struct BlendDesc
	{
		bool          alphaToCoverage = false;
		bool          independent     = false;    //!< false: target[0] for all
		bool          logicEnable     = false;
		LogicOp::Enum logicOp         = LogicOp::Noop;
		TargetBlend   target[kMaxColorTargets];
	};
	BlendState* createBlendState(const BlendDesc& _desc);
	void        destroy(BlendState* _state);

	struct Cull { enum Enum : uint8_t { None, Front, Back }; };
	struct RasterDesc
	{
		bool       wireframe             = false;
		Cull::Enum cull                  = Cull::Back;
		bool       frontCounterClockwise = false;
		int32_t    depthBias             = 0;
		float      depthBiasClamp        = 0.0f;
		float      slopeScaledDepthBias  = 0.0f;
		bool       depthClip             = true;
		bool       scissor               = false; //!< false: setScissors has no effect
	};
	RasterState* createRasterState(const RasterDesc& _desc);
	void         destroy(RasterState* _state);

	struct StencilOp { enum Enum : uint8_t { Keep, Zero, Replace, IncrSat, DecrSat, Invert, Incr, Decr }; };
	struct StencilFace
	{
		StencilOp::Enum fail      = StencilOp::Keep;
		StencilOp::Enum depthFail = StencilOp::Keep;
		StencilOp::Enum pass      = StencilOp::Keep;
		Compare::Enum   compare   = Compare::Always;
	};
	struct DepthDesc
	{
		bool          depthEnable  = true;
		bool          depthWrite   = true;
		Compare::Enum depthCompare = Compare::Less;
		bool          stencilEnable    = false;
		uint8_t       stencilReadMask  = 0xff;
		uint8_t       stencilWriteMask = 0xff;
		StencilFace   front;
		StencilFace   back;
	};
	DepthState* createDepthState(const DepthDesc& _desc);
	void        destroy(DepthState* _state);

	struct Topology
	{
		enum Enum : uint8_t
		{
			PointList, LineList, LineStrip, TriangleList, TriangleStrip,
			LineListAdj, LineStripAdj, TriangleListAdj, TriangleStripAdj, //!< with a geometry shader
		};
	};

	struct Viewport { float x, y, width, height, minDepth, maxDepth; };
	struct ScissorRect { int32_t left, top, right, bottom; };

	// ---- Queries

	struct QueryType
	{
		enum Enum : uint8_t
		{
			Occlusion, //!< samples that passed (begin, end)
			Timestamp, //!< nanoseconds, from an unknown zero (end only)
		};
	};
	Query* createQuery(QueryType::Enum _type);
	void   destroy(Query* _query);

	/// The result of the last beginQuery / endQuery that was submitted. False: not there yet. `_wait`: until it is (the lists must have been submitted, or it returns false).
	bool getQueryResult(Query* _query, uint64_t* _result, bool _wait = false);

	// ---- Command lists

	CommandList* createCommandList(const char* _name = NULL);
	void         destroy(CommandList* _list);

	/// Starts recording. What the list held before is given up (the GPU may still be running it). All state is at its default, nothing is bound; with `_keepState` it is
	/// what it was when the list ended: a long frame can be cut in several submissions without binding everything again.
	void begin(CommandList* _list, bool _keepState = false);
	void end(CommandList* _list);

	/// Runs finished lists on the GPU, in this order, after everything submitted before. Any thread. A list may be submitted again as it is; it may also begin again at once.
	Serial submit(CommandList* const* _lists, uint32_t _num);
	inline Serial submit(CommandList* _list) { return submit(&_list, 1); }

	bool   isComplete(Serial _serial);
	/// False: `_timeoutNs` went by first, or the device is lost.
	bool   wait(Serial _serial, uint64_t _timeoutNs = UINT64_MAX);
	Serial getLastSubmitted();
	void   waitIdle(); //!< for everything submitted here

	// -- State. It stays set until something else is, and defaults to what Direct3D 11 says.

	void setShader(CommandList* _list, Stage::Enum _stage, Shader* _shader);
	void setInputLayout(CommandList* _list, InputLayout* _layout);
	void setTopology(CommandList* _list, Topology::Enum _topology);
	void setVertexBuffers(CommandList* _list, uint32_t _first, uint32_t _num, Buffer* const* _buffers, const uint32_t* _strides, const uint32_t* _offsets);
	void setIndexBuffer(CommandList* _list, Buffer* _buffer, uint32_t _offset, bool _index32);

	/// `_offset` in bytes, a multiple of Caps::constantBufferAlign. `_size`: what the shader can see (kWholeSize: the rest of the buffer). A ConstantBuffer sees at most
	/// Caps::maxConstantBufferSize of it, a ConstantStorage all.
	void setConstantBuffer(CommandList* _list, Stage::Enum _stage, uint32_t _slot, Buffer* _buffer, uint32_t _offset = 0, uint32_t _size = kWholeSize);
	/// Textures and read-only buffers (ViewKind::Sampled and Raw).
	void setTextures(CommandList* _list, Stage::Enum _stage, uint32_t _first, uint32_t _num, View* const* _views);
	void setSamplers(CommandList* _list, Stage::Enum _stage, uint32_t _first, uint32_t _num, Sampler* const* _samplers);
	/// Storage views (UAV). `_compute`: of the compute shader, or of all graphics stages. `_counters`: values for the hidden counters, UINT32_MAX (or NULL) keeps them.
	void setStorage(CommandList* _list, bool _compute, uint32_t _first, uint32_t _num, View* const* _views, const uint32_t* _counters = NULL);

	struct LoadAction
	{
		enum Enum : uint8_t
		{
			Load,    //!< what is there stays (or what a clearColor, clearDepth or discard before says)
			Clear,
			Discard, //!< it does not matter: everything will be drawn over
		};
	};
	struct StoreAction
	{
		enum Enum : uint8_t
		{
			Store,
			Discard, //!< nobody needs it after the pass: depth that is not read later, samples that have been resolved
		};
	};

	/// What happens to the targets when their pass begins and ends. The load actions are done once, by this setTargets; they are the same as clearColor, clearDepth and discard
	/// right after it. The store actions and resolves hold for as long as these targets are set, for every pass: with StoreAction::Discard the content is gone when the pass
	/// ends, whatever ended it (see "Render passes" at the top). Drawing on afterwards without a clear is a mistake that Stats::targetsLost counts.
	struct TargetActions
	{
		struct Color
		{
			LoadAction::Enum  load     = LoadAction::Load;
			StoreAction::Enum store    = StoreAction::Store;
			float             clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			View*             resolve  = NULL; //!< a colour view with one sample, same format, size and layers: gets the averaged samples when the pass ends, without a pass or copy of its own
		};
		Color             color[kMaxColorTargets];
		LoadAction::Enum  depthLoad    = LoadAction::Load;
		LoadAction::Enum  stencilLoad  = LoadAction::Load;
		StoreAction::Enum depthStore   = StoreAction::Store;
		StoreAction::Enum stencilStore = StoreAction::Store;
		float             clearDepth   = 1.0f;
		uint8_t           clearStencil = 0;
	};

	/// Colour and depth targets. A texture that is a target and also bound for reading has its reading slots read as empty, as in Direct3D (a read-only depth view apart).
	/// Without `_actions` everything is loaded and stored, as Direct3D 11 has it.
	void setTargets(CommandList* _list, uint32_t _num, View* const* _colors, View* _depth, const TargetActions* _actions = NULL);
	void setViewports(CommandList* _list, uint32_t _num, const Viewport* _viewports);
	void setScissors(CommandList* _list, uint32_t _num, const ScissorRect* _rects);
	void setBlendState(CommandList* _list, BlendState* _state, const float _factor[4] = NULL, uint32_t _sampleMask = UINT32_MAX);
	void setRasterState(CommandList* _list, RasterState* _state);
	void setDepthState(CommandList* _list, DepthState* _state, uint8_t _stencilRef = 0);
	/// Back to the defaults, everything unbound.
	void clearState(CommandList* _list);

	// -- Work

	/// Vertex and instance numbers in the shader are Vulkan's: gl_VertexIndex includes `_firstVertex` / `_baseVertex`, gl_InstanceIndex includes `_firstInstance`.
	/// Direct3D's SV_VertexID and SV_InstanceID start at 0: subtract BaseVertex / BaseInstance (Feature::DrawParameters).
	void draw(CommandList* _list, uint32_t _numVertices, uint32_t _firstVertex = 0, uint32_t _numInstances = 1, uint32_t _firstInstance = 0);
	void drawIndexed(CommandList* _list, uint32_t _numIndices, uint32_t _firstIndex = 0, int32_t _baseVertex = 0, uint32_t _numInstances = 1, uint32_t _firstInstance = 0);
	/// Arguments in Direct3D's order, which is also Vulkan's: numVertices, numInstances, firstVertex, firstInstance.
	void drawIndirect(CommandList* _list, Buffer* _args, uint32_t _offset, uint32_t _num = 1, uint32_t _stride = 16);
	/// numIndices, numInstances, firstIndex, baseVertex, firstInstance.
	void drawIndexedIndirect(CommandList* _list, Buffer* _args, uint32_t _offset, uint32_t _num = 1, uint32_t _stride = 20);
	/// Like the two above with the number of draws in `_count` (a uint at `_countOffset`), at most `_max`. Feature::IndirectCount.
	void drawIndirectCount(CommandList* _list, bool _indexed, Buffer* _args, uint32_t _offset, Buffer* _count, uint32_t _countOffset, uint32_t _max, uint32_t _stride);
	void dispatch(CommandList* _list, uint32_t _x, uint32_t _y, uint32_t _z);
	void dispatchIndirect(CommandList* _list, Buffer* _args, uint32_t _offset);

	/// Between begin and end, draws and dispatches that write the same storage views are not ordered against each other: the caller says that they do not collide.
	void beginStorageOverlap(CommandList* _list);
	void endStorageOverlap(CommandList* _list);

	/// What a compute shader sees in a texture view that shares levels or layers with one of its storage views. false, the default: nothing, as in Direct3D 11.
	/// true: the texels, as on consoles, where a title reads one level and writes the next through a view of all levels. The barriers between dispatches are placed as
	/// always; texels that one dispatch both reads and writes are the caller's to order. `ShaderDesc::bindings` has to list the textures before the storage. Holds for the list, also through begin(), until it is changed.
	void setReadWhileWritten(CommandList* _list, bool _allowed);

	// -- Clears and copies

	struct ClearFlag { enum Enum : uint32_t { Depth = 1, Stencil = 2 }; };
	void clearColor(CommandList* _list, View* _color, const float _rgba[4]);
	void clearDepth(CommandList* _list, View* _depth, uint32_t _flags, float _depthValue, uint8_t _stencilValue);
	/// Storage views, whatever is bound. Uint: the bits of each component (raw and structured buffers: the first one, for every 32 bits).
	void clearStorageUint(CommandList* _list, View* _view, const uint32_t _values[4]);
	void clearStorageFloat(CommandList* _list, View* _view, const float _values[4]);
	/// The content is not needed any more: the next pass does not load it. To keep it from being stored, say so before the pass: StoreAction::Discard.
	void discard(CommandList* _list, View* _target);

	/// Texels; whole blocks for compressed formats.
	struct Box { uint32_t left, top, front, right, bottom, back; };

	void copyBuffer(CommandList* _list, Buffer* _dst, uint32_t _dstOffset, Buffer* _src, uint32_t _srcOffset, uint32_t _size);
	/// `_box` NULL: the whole subresource. Formats of the same size per texel or block; a compressed block may also be copied from and to a texel of its size.
	void copyTexture(CommandList* _list
		, Texture* _dst, uint32_t _dstSubresource, uint32_t _dstX, uint32_t _dstY, uint32_t _dstZ
		, Texture* _src, uint32_t _srcSubresource, const Box* _box = NULL
		);
	/// Everything; the two have the same size, mips and layers.
	void copyResource(CommandList* _list, Texture* _dst, Texture* _src);

	/// `_aspect`: ClearFlag::Depth or Stencil for a depth-stencil texture, 0 otherwise. Depth is copied as D16 (2 bytes), as a 32-bit float (D32, D32S8), or for D24S8 as
	/// 24 bits in the low part of 32 (a float where D24S8 has become D32S8: isFormatSupported(Format::D24S8, FormatUse::DepthTarget) is false there); stencil as one byte.
	void copyBufferToTexture(CommandList* _list, Texture* _dst, uint32_t _dstSubresource, const Box* _box, Buffer* _src, uint32_t _offset, uint32_t _rowPitch, uint32_t _slicePitch, uint32_t _aspect = 0);
	void copyTextureToBuffer(CommandList* _list, Buffer* _dst, uint32_t _offset, uint32_t _rowPitch, uint32_t _slicePitch, Texture* _src, uint32_t _srcSubresource, const Box* _box = NULL, uint32_t _aspect = 0);

	/// The data is copied during the call.
	void updateBuffer(CommandList* _list, Buffer* _dst, uint32_t _offset, uint32_t _size, const void* _data);
	void updateTexture(CommandList* _list, Texture* _dst, uint32_t _dstSubresource, const Box* _box, const void* _data, uint32_t _rowPitch, uint32_t _slicePitch);

	/// Multisampled to single sampled, as a command of its own: the samples have been stored and are read again. Cheaper on a phone: TargetActions::Color::resolve. `_format` Unknown: the source's; it says how the samples are averaged when the textures have other formats.
	void resolve(CommandList* _list, Texture* _dst, uint32_t _dstSubresource, Texture* _src, uint32_t _srcSubresource, Format::Enum _format = Format::Unknown);
	/// Fills the mips of a Sampled colour or depth-free view from its first one, with a linear filter.
	void generateMips(CommandList* _list, View* _view);
	/// Copies the hidden counter of a storage view into a buffer.
	void copyCounter(CommandList* _list, Buffer* _dst, uint32_t _offset, View* _storage);

	// -- Memory for one recording

	struct Transient
	{
		void*    data;   //!< write here before submit
		Buffer*  buffer; //!< bind this at `offset`: vertices, indices, constants, any read-only view, copies. Belongs to the list; do not destroy it
		uint32_t offset;
	};
	/// Upload memory that is good until the list begins again. `_align` is a power of two; constant buffers: Caps::constantBufferAlign.
	Transient allocTransient(CommandList* _list, uint32_t _size, uint32_t _align = 256);

	/// "Map, write discard" of a buffer with Upload memory: the content is given up and the caller gets fresh memory of the buffer's size; commands recorded before keep reading
	/// the old one. From here on every binding of the buffer means the new memory: in this list at once, in lists recorded after this one was submitted too.
	/// getPointer gives the new address after that submit.
	void* mapDiscard(CommandList* _list, Buffer* _buffer);

	// -- Queries and markers

	void beginQuery(CommandList* _list, Query* _query);
	void endQuery(CommandList* _list, Query* _query);

	void beginMarker(CommandList* _list, const char* _name);
	void endMarker(CommandList* _list);

	// ---- Counters, for tests and tuning

	struct Stats
	{
		uint64_t draws;
		uint64_t dispatches;
		uint64_t renderPasses;
		uint64_t barriers;
		uint64_t pipelines;         //!< created
		uint64_t descriptorSets;    //!< written
		uint64_t submits;
		uint64_t gpuMemory;         //!< bytes allocated from the driver now
		uint32_t validationErrors;  //!< messages of the Vulkan validation layer about anything, when Options::validation is on
		uint64_t targetLoads;       //!< targets whose content a pass loaded (neither cleared nor discarded)
		uint64_t targetStores;      //!< and stored, resolved ones included
		uint64_t targetsLost;       //!< targets that were drawn on again after StoreAction::Discard threw them away: should be 0
	};
	void getStats(Stats* _stats);

	struct Options
	{
		/// Ask for the Vulkan validation layer (VK_LAYER_KHRONOS_validation) whatever the build of bgfx is; the messages go to bgfx's callback (traceVargs) and errors are
		/// counted in Stats. Without the layer on the machine nothing happens; validationActive tells after bgfx::init.
		bool     validation      = false;
		/// Reads past the end of a buffer give zero and writes there are dropped, as in Direct3D (Feature::RobustBuffers). It also costs bgfx's own draws a little.
		bool     robustBuffers   = false;
		/// Features to do without although the device has them (Feature), to see what a smaller device would do.
		uint32_t disableFeatures = 0;
		/// Report and keep to the smallest limits that Vulkan allows a device to have (16 textures and 4 storage buffers per stage, 16 KB constant buffers, 4 targets ...).
		bool     minimumLimits   = false;
	};
	/// Before bgfx::init.
	void setOptions(const Options& _options);
	bool validationActive();

} // namespace d3d
} // namespace nue
} // namespace bgfx

#endif // BGFX_NUE_D3D_H_HEADER_GUARD
