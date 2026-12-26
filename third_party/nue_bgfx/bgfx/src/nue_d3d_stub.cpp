/*
 * nue::d3d in a build without the Vulkan renderer: nothing is supported, and every call is allowed. Interface: <bgfx/nue_d3d.h>.
 */
#include "bgfx_p.h"

#if !BGFX_CONFIG_RENDERER_VULKAN
#include <bgfx/nue_d3d.h>
#include <string.h>

namespace bgfx { namespace nue { namespace d3d
{
	const Caps& getCaps()
	{
		static const Caps s_caps = [] { Caps caps; memset(&caps, 0, sizeof(caps) ); caps.reason = "this build has no Vulkan renderer"; return caps; }();
		return s_caps;
	}

	FormatInfo getFormatInfo(Format::Enum) { return { 1, 1, 0, false, false }; }
	bool isFormatSupported(Format::Enum, uint32_t) { return false; }

	Buffer*       createBuffer(const BufferDesc&)                       { return NULL; }
	Texture*      createTexture(const TextureDesc&)                     { return NULL; }
	View*         createView(Texture*, const ViewDesc&)                 { return NULL; }
	View*         createView(Buffer*, const ViewDesc&)                  { return NULL; }
	Sampler*      createSampler(const SamplerDesc&)                     { return NULL; }
	InputLayout*  createInputLayout(const VertexElement*, uint32_t)     { return NULL; }
	BlendState*   createBlendState(const BlendDesc&)                    { return NULL; }
	RasterState*  createRasterState(const RasterDesc&)                  { return NULL; }
	DepthState*   createDepthState(const DepthDesc&)                    { return NULL; }
	Query*        createQuery(QueryType::Enum)                          { return NULL; }
	CommandList*  createCommandList(const char*)                        { return NULL; }
	Shader*       createShader(const ShaderDesc&, const char** _error)
	{
		if (NULL != _error) { *_error = getCaps().reason; }
		return NULL;
	}

	void destroy(Buffer*)      {}
	void destroy(Texture*)     {}
	void destroy(View*)        {}
	void destroy(Sampler*)     {}
	void destroy(Shader*)      {}
	void destroy(InputLayout*) {}
	void destroy(BlendState*)  {}
	void destroy(RasterState*) {}
	void destroy(DepthState*)  {}
	void destroy(Query*)       {}
	void destroy(CommandList*) {}

	void*         getPointer(Buffer*)                                   { return NULL; }
	uint32_t      getSize(const Buffer*)                                { return 0; }
	void          getDesc(const Texture*, TextureDesc* _desc)           { *_desc = TextureDesc(); }
	TextureHandle getBgfxTexture(Texture*)                              { return BGFX_INVALID_HANDLE; }
	bool          getQueryResult(Query*, uint64_t*, bool)               { return false; }

	void   begin(CommandList*, bool)                                    {}
	void   end(CommandList*)                                            {}
	Serial submit(CommandList* const*, uint32_t)                        { return 0; }
	bool   isComplete(Serial)                                           { return true; }
	bool   wait(Serial, uint64_t)                                       { return true; }
	Serial getLastSubmitted()                                           { return 0; }
	void   waitIdle()                                                   {}

	void setShader(CommandList*, Stage::Enum, Shader*)                  {}
	void setInputLayout(CommandList*, InputLayout*)                     {}
	void setTopology(CommandList*, Topology::Enum)                      {}
	void setVertexBuffers(CommandList*, uint32_t, uint32_t, Buffer* const*, const uint32_t*, const uint32_t*) {}
	void setIndexBuffer(CommandList*, Buffer*, uint32_t, bool)          {}
	void setConstantBuffer(CommandList*, Stage::Enum, uint32_t, Buffer*, uint32_t, uint32_t) {}
	void setTextures(CommandList*, Stage::Enum, uint32_t, uint32_t, View* const*) {}
	void setSamplers(CommandList*, Stage::Enum, uint32_t, uint32_t, Sampler* const*) {}
	void setStorage(CommandList*, bool, uint32_t, uint32_t, View* const*, const uint32_t*) {}
	void setTargets(CommandList*, uint32_t, View* const*, View*, const TargetActions*) {}
	void setViewports(CommandList*, uint32_t, const Viewport*)          {}
	void setScissors(CommandList*, uint32_t, const ScissorRect*)        {}
	void setBlendState(CommandList*, BlendState*, const float*, uint32_t) {}
	void setRasterState(CommandList*, RasterState*)                     {}
	void setDepthState(CommandList*, DepthState*, uint8_t)              {}
	void clearState(CommandList*)                                       {}

	void draw(CommandList*, uint32_t, uint32_t, uint32_t, uint32_t)     {}
	void drawIndexed(CommandList*, uint32_t, uint32_t, int32_t, uint32_t, uint32_t) {}
	void drawIndirect(CommandList*, Buffer*, uint32_t, uint32_t, uint32_t) {}
	void drawIndexedIndirect(CommandList*, Buffer*, uint32_t, uint32_t, uint32_t) {}
	void drawIndirectCount(CommandList*, bool, Buffer*, uint32_t, Buffer*, uint32_t, uint32_t, uint32_t) {}
	void dispatch(CommandList*, uint32_t, uint32_t, uint32_t)           {}
	void dispatchIndirect(CommandList*, Buffer*, uint32_t)              {}
	void beginStorageOverlap(CommandList*)                              {}
	void endStorageOverlap(CommandList*)                                {}
	void setReadWhileWritten(CommandList*, bool)                        {}

	void clearColor(CommandList*, View*, const float*)                  {}
	void clearDepth(CommandList*, View*, uint32_t, float, uint8_t)      {}
	void clearStorageUint(CommandList*, View*, const uint32_t*)         {}
	void clearStorageFloat(CommandList*, View*, const float*)           {}
	void discard(CommandList*, View*)                                   {}
	void copyBuffer(CommandList*, Buffer*, uint32_t, Buffer*, uint32_t, uint32_t) {}
	void copyTexture(CommandList*, Texture*, uint32_t, uint32_t, uint32_t, uint32_t, Texture*, uint32_t, const Box*) {}
	void copyResource(CommandList*, Texture*, Texture*)                 {}
	void copyBufferToTexture(CommandList*, Texture*, uint32_t, const Box*, Buffer*, uint32_t, uint32_t, uint32_t, uint32_t) {}
	void copyTextureToBuffer(CommandList*, Buffer*, uint32_t, uint32_t, uint32_t, Texture*, uint32_t, const Box*, uint32_t) {}
	void updateBuffer(CommandList*, Buffer*, uint32_t, uint32_t, const void*) {}
	void updateTexture(CommandList*, Texture*, uint32_t, const Box*, const void*, uint32_t, uint32_t) {}
	void resolve(CommandList*, Texture*, uint32_t, Texture*, uint32_t, Format::Enum) {}
	void generateMips(CommandList*, View*)                              {}
	void copyCounter(CommandList*, Buffer*, uint32_t, View*)            {}

	Transient allocTransient(CommandList*, uint32_t, uint32_t)          { return { NULL, NULL, 0 }; }
	void*     mapDiscard(CommandList*, Buffer*)                         { return NULL; }

	void beginQuery(CommandList*, Query*)                               {}
	void endQuery(CommandList*, Query*)                                 {}
	void beginMarker(CommandList*, const char*)                         {}
	void endMarker(CommandList*)                                        {}

	void getStats(Stats* _stats)                                        { memset(_stats, 0, sizeof(*_stats) ); }
	void setOptions(const Options&)                                     {}
	bool validationActive()                                             { return false; }

} } } // namespace bgfx::nue::d3d

#endif // !BGFX_CONFIG_RENDERER_VULKAN
