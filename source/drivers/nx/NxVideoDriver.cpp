/****************************************************************************
 * Platform Abstraction Layer (Switch driver)
 * Daryl Borth 2026
 * NxVideoDriver.cpp
 ***************************************************************************/
#include "NxSwitch.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <new>

#include "../Platform.h"
#include "NxVideoDriver.h"
#include "NxPlatform.h"

#include "ui_vsh_dksh.h"
#include "ui_color_fsh_dksh.h"
#include "ui_texture_fsh_dksh.h"
#include "ui_glyph_fsh_dksh.h"

namespace
{
	inline uint32_t AlignUp(uint32_t v, uint32_t a) { return (v + a - 1) & ~(a - 1); }

	inline float DegToRad(float degrees)
	{
		return degrees * (3.14159265358979323846f / 180.0f);
	}

	// Corners of a quad scaled and rotated about its own center, in design-canvas pixels, clockwise
	// from the top left. Rotating here keeps the rotation rigid whatever the canvas aspect.
	void QuadCorners(float x, float y, float w, float h, float scaleX, float scaleY, float degrees, float corners[8])
	{
		const float cx = x + w * 0.5f;
		const float cy = y + h * 0.5f;
		const float hw = w * scaleX * 0.5f;
		const float hh = h * scaleY * 0.5f;

		static const float lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
		static const float ly[4] = { -1.0f, -1.0f, 1.0f, 1.0f }; // pixel space is y-down

		if(degrees == 0.0f)
		{
			for(int i = 0; i < 4; i++)
			{
				corners[i * 2 + 0] = cx + lx[i] * hw;
				corners[i * 2 + 1] = cy + ly[i] * hh;
			}
			return;
		}

		const float rad = DegToRad(degrees);
		const float c = cosf(rad);
		const float s = sinf(rad);
		for(int i = 0; i < 4; i++)
		{
			const float dx = lx[i] * hw;
			const float dy = ly[i] * hh;
			corners[i * 2 + 0] = cx + dx * c - dy * s;
			corners[i * 2 + 1] = cy + dx * s + dy * c;
		}
	}

	void RectCorners(float x, float y, float w, float h, float corners[8])
	{
		corners[0] = x;     corners[1] = y;
		corners[2] = x + w; corners[3] = y;
		corners[4] = x + w; corners[5] = y + h;
		corners[6] = x;     corners[7] = y + h;
	}
}

/****************************************************************************
 * NxVideoDriver
 ***************************************************************************/
NxVideoDriver::NxVideoDriver() {}

NxVideoDriver::~NxVideoDriver()
{
	shutdown();
}

bool NxVideoDriver::isForeground() const
{
	return platform->getStatus() == Status::Running;
}

void NxVideoDriver::init(int canvasHeight, DisplayAspect aspect)
{
	const float screenAspect = (float)kTargetWidth / kTargetHeight;
	screenWidth = ViewTransform::CanvasWidth(canvasHeight, ViewTransform::AspectOf(aspect, screenAspect));
	screenHeight = canvasHeight;
	setView(ViewTransform::Fit(screenWidth, canvasHeight, kTargetWidth, kTargetHeight, screenAspect));
	startTick = armGetSystemTick();

	device = dk::DeviceMaker{}.create();
	queue = dk::QueueMaker{device}.setFlags(DkQueueFlags_Graphics).create();
	cmdbuf = dk::CmdBufMaker{device}.create();

	imageHeap.init(device, DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image, 16 * 1024 * 1024);
	meshHeap.init(device, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached, 2 * 1024 * 1024);

	for(int i = 0; i < kFrames; i++)
	{
		const uint32_t flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
		frames[i].cmdMem = dk::MemBlockMaker{device, kCmdBytes}.setFlags(flags).create();
		frames[i].vertexMem = dk::MemBlockMaker{device, kVertexBytes}.setFlags(flags).create();
		frames[i].stagingMem = dk::MemBlockMaker{device, kStagingBytes}.setFlags(flags).create();
	}

	// Image descriptor table, then the one sampler (linear, clamped), then the placement uniform
	samplerOffset = AlignUp(kMaxTextures * sizeof(dk::ImageDescriptor), DK_SAMPLER_DESCRIPTOR_ALIGNMENT);
	uniformOffset = AlignUp(samplerOffset + sizeof(dk::SamplerDescriptor), DK_UNIFORM_BUF_ALIGNMENT);
	descriptorMem = dk::MemBlockMaker{device, AlignUp(uniformOffset + DK_UNIFORM_BUF_ALIGNMENT, DK_MEMBLOCK_ALIGNMENT)}
		.setFlags(DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached).create();

	dk::SamplerDescriptor* sampler = reinterpret_cast<dk::SamplerDescriptor*>(static_cast<uint8_t*>(descriptorMem.getCpuAddr()) + samplerOffset);
	sampler->initialize(dk::Sampler{}
		.setFilter(DkFilter_Linear, DkFilter_Linear)
		.setWrapMode(DkWrapMode_ClampToEdge, DkWrapMode_ClampToEdge, DkWrapMode_ClampToEdge));

	for(uint32_t i = 0; i < kMaxTextures; i++)
		freeDescriptors[i] = (uint16_t)(kMaxTextures - 1 - i);
	freeDescriptorCount = kMaxTextures;

	createShaders();
	createSwapchain();
	updateTargetSize();

	imageRenderer = new NxImageRenderer(this);
	glyphRenderer = new NxGlyphRenderer(this);

	prepareFrame();
}

void NxVideoDriver::createShaders()
{
	struct Blob { const uint8_t * data; uint32_t size; dk::Shader * shader; };
	Blob blobs[] =
	{
		{ ui_vsh_dksh,          ui_vsh_dksh_size,          &vertexShader },
		{ ui_color_fsh_dksh,    ui_color_fsh_dksh_size,    &colorShader },
		{ ui_texture_fsh_dksh,  ui_texture_fsh_dksh_size,  &textureShader },
		{ ui_glyph_fsh_dksh,    ui_glyph_fsh_dksh_size,    &glyphShader },
	};

	uint32_t total = 0;
	for(const Blob & b : blobs)
		total += AlignUp(b.size, DK_SHADER_CODE_ALIGNMENT);

	// A GPU hardware bug makes the end of a code block unusable for shaders, so leave it empty
	codeMem = dk::MemBlockMaker{device, AlignUp(total + DK_SHADER_CODE_UNUSABLE_SIZE, DK_MEMBLOCK_ALIGNMENT)}
		.setFlags(DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code).create();

	uint32_t offset = 0;
	for(const Blob & b : blobs)
	{
		memcpy(static_cast<uint8_t*>(codeMem.getCpuAddr()) + offset, b.data, b.size);
		dk::ShaderMaker{codeMem, offset}.initialize(*b.shader);
		offset += AlignUp(b.size, DK_SHADER_CODE_ALIGNMENT);
	}
}

void NxVideoDriver::createSwapchain()
{
	nwindowSetDimensions(nwindowGetDefault(), kTargetWidth, kTargetHeight);

	dk::ImageLayout layout;
	dk::ImageLayoutMaker{device}
		.setFlags(DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression)
		.setFormat(DkImageFormat_RGBA8_Unorm)
		.setDimensions(kTargetWidth, kTargetHeight)
		.initialize(layout);

	const uint32_t imageSize = AlignUp((uint32_t)layout.getSize(), layout.getAlignment());
	framebufferMem = dk::MemBlockMaker{device, AlignUp(kSwapchainImages * imageSize, DK_MEMBLOCK_ALIGNMENT)}
		.setFlags(DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image).create();

	std::array<DkImage const*, kSwapchainImages> images;
	for(int i = 0; i < kSwapchainImages; i++)
	{
		framebuffers[i].initialize(layout, framebufferMem, i * imageSize);
		images[i] = &framebuffers[i];
	}

	swapchain = dk::SwapchainMaker{device, nwindowGetDefault(), images}.create();
	swapchain.setSwapInterval(1);
}

void NxVideoDriver::shutdown()
{
	if(!device)
		return;

	queue.waitIdle();

	delete imageRenderer;
	imageRenderer = nullptr;
	delete glyphRenderer;
	glyphRenderer = nullptr;

	releaseRetired(UINT64_MAX);

	imageHeap.shutdown();
	meshHeap.shutdown();

	swapchain = nullptr;
	cmdbuf = nullptr;
	for(int i = 0; i < kFrames; i++)
	{
		frames[i].cmdMem = nullptr;
		frames[i].vertexMem = nullptr;
		frames[i].stagingMem = nullptr;
	}
	framebufferMem = nullptr;
	codeMem = nullptr;
	descriptorMem = nullptr;
	queue = nullptr;
	device = nullptr;
}

uint32_t NxVideoDriver::getFrameTimer()
{
	// Frames elapsed at 60000/1001 Hz. The system tick runs at armGetSystemTickFreq() (19.2 MHz)
	const uint64_t elapsed = armGetSystemTick() - startTick;
	return (uint32_t)((elapsed * 60000ULL) / ((uint64_t)armGetSystemTickFreq() * 1001ULL));
}

void NxVideoDriver::clearScreen(const PixelColor& color)
{
	clearColor = color;
}

/****************************************************************************
 * Frame lifecycle
 ***************************************************************************/
void NxVideoDriver::prepareFrame()
{
	recording = false;
	// Held for the whole frame, so placement and drawing agree
	updateTargetSize();
	if(!isForeground())
		return;

	Frame & f = frames[frame];

	// This slot last held the frame submitted kFrames ago: wait for it before reusing its memory
	if(f.submitted)
	{
		f.fence.wait();
		f.submitted = false;
		releaseRetired(f.serial);
	}

	frameSerial++;
	vertexUsed = stagingUsed = drawCount = 0;
	uploadBarrierPending = false;
	boundPipeline = Pipeline::None;
	boundTexture = nullptr;
	boundMeshBuffer = false;
	placementIdentity = false;

	cmdbuf.clear();
	cmdbuf.addMemory(f.cmdMem, 0, kCmdBytes);

	imageSlot = queue.acquireImage(swapchain);

	// Descriptors may have been rewritten since the last frame
	cmdbuf.barrier(DkBarrier_None, DkInvalidateFlags_Descriptors);
	cmdbuf.bindImageDescriptorSet(descriptorMem.getGpuAddr(), kMaxTextures);
	cmdbuf.bindSamplerDescriptorSet(descriptorMem.getGpuAddr() + samplerOffset, 1);
	cmdbuf.bindUniformBuffer(DkStage_Vertex, 0, descriptorMem.getGpuAddr() + uniformOffset, DK_UNIFORM_BUF_ALIGNMENT);

	renderWidth = kTargetWidth;
	renderHeight = kTargetHeight;
	renderView = view;
	bindScreen();
	cmdbuf.clearColor(0, DkColorMask_RGBA, clearColor.r / 255.0f, clearColor.g / 255.0f, clearColor.b / 255.0f, clearColor.a / 255.0f);

	cmdbuf.bindRasterizerState(dk::RasterizerState{}.setCullMode(DkFace_None));
	cmdbuf.bindColorState(dk::ColorState{}.setBlendEnable(0, true));
	cmdbuf.bindColorWriteState(dk::ColorWriteState{});
	cmdbuf.bindDepthStencilState(dk::DepthStencilState{}.setDepthTestEnable(false).setDepthWriteEnable(false));
	cmdbuf.bindBlendStates(0, dk::BlendState{}
		.setOps(DkBlendOp_Add, DkBlendOp_Add)
		.setFactors(DkBlendFactor_SrcAlpha, DkBlendFactor_InvSrcAlpha, DkBlendFactor_SrcAlpha, DkBlendFactor_InvSrcAlpha));

	cmdbuf.bindVtxAttribState({
		DkVtxAttribState{ 0, 0, offsetof(NxVertex, x), DkVtxAttribSize_2x32, DkVtxAttribType_Float, 0 },
		DkVtxAttribState{ 0, 0, offsetof(NxVertex, u), DkVtxAttribSize_2x32, DkVtxAttribType_Float, 0 },
		DkVtxAttribState{ 0, 0, offsetof(NxVertex, r), DkVtxAttribSize_4x8,  DkVtxAttribType_Unorm, 0 },
	});
	cmdbuf.bindVtxBufferState({ DkVtxBufferState{ sizeof(NxVertex), 0 } });
	cmdbuf.bindVtxBuffer(0, f.vertexMem.getGpuAddr(), kVertexBytes);

	recording = true;
}

void NxVideoDriver::presentFrame()
{
	if(!recording)
	{
		// Out of the foreground nothing is drawn, so nothing paces the caller: don't let it spin
		svcSleepThread(16000000LL);
		return;
	}

	Frame & f = frames[frame];

	queue.submitCommands(cmdbuf.finishList());
	// Read when the image is queued: shows the part of it this frame rendered
	swapchain.setCrop(0, 0, renderWidth, renderHeight);
	queue.presentImage(swapchain, imageSlot);
	queue.signalFence(f.fence, true);

	f.submitted = true;
	f.serial = frameSerial;
	frame = (frame + 1) % kFrames;
	recording = false;
}

void NxVideoDriver::bindScreen()
{
	dk::ImageView colorTarget{ framebuffers[imageSlot] };
	cmdbuf.bindRenderTargets(&colorTarget);
	cmdbuf.setViewports(0, { { renderView.x, renderView.y, renderView.width, renderView.height, 0.0f, 1.0f } });
	cmdbuf.setScissors(0, { { 0, 0, (uint32_t)renderWidth, (uint32_t)renderHeight } });
}

void NxVideoDriver::updateTargetSize()
{
	const bool docked = static_cast<NxPlatform*>(platform)->isDocked();
	targetWidth = docked ? kTargetWidth : kHandheldWidth;
	targetHeight = docked ? kTargetHeight : kHandheldHeight;
	targetView = ViewTransform::Fit(screenWidth, screenHeight, targetWidth, targetHeight, (float)targetWidth / targetHeight);
}

void NxVideoDriver::useTargetResolution()
{
	if(!recording)
		return;

	renderWidth = targetWidth;
	renderHeight = targetHeight;
	renderView = targetView;
	bindScreen();
}

void NxVideoDriver::render()
{
	presentFrame();
	prepareFrame();
}

/****************************************************************************
 * Draw state
 ***************************************************************************/
void NxVideoDriver::flushUploads()
{
	if(!uploadBarrierPending)
		return;

	// Uploads copied this frame must land before anything samples them
	cmdbuf.barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
	uploadBarrierPending = false;
}

void NxVideoDriver::useShader(Pipeline pipeline)
{
	if(pipeline == boundPipeline)
		return;

	const dk::Shader * fragment = &colorShader;
	if(pipeline == Pipeline::Texture)
		fragment = &textureShader;
	else if(pipeline == Pipeline::Glyph)
		fragment = &glyphShader;

	cmdbuf.bindShaders(DkStageFlag_GraphicsMask, { &vertexShader, fragment });
	boundPipeline = pipeline;
}

void NxVideoDriver::bindTexture(const NxTexture * texture)
{
	if(texture == boundTexture)
		return;

	cmdbuf.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(texture->descriptor, 0));
	boundTexture = texture;
}

void NxVideoDriver::setPlacement(float offsetX, float offsetY, float scaleX, float scaleY)
{
	const float xf[4] = { offsetX, offsetY, scaleX, scaleY };
	cmdbuf.pushConstants(descriptorMem.getGpuAddr() + uniformOffset, DK_UNIFORM_BUF_ALIGNMENT, 0, sizeof(xf), xf);
}

NxVertex * NxVideoDriver::allocVertices(uint32_t count, uint32_t & first)
{
	if(drawCount >= kMaxDraws || vertexUsed + count > kVertexBytes / sizeof(NxVertex))
		return nullptr;

	first = vertexUsed;
	vertexUsed += count;
	drawCount++;
	return static_cast<NxVertex*>(frames[frame].vertexMem.getCpuAddr()) + first;
}

void NxVideoDriver::drawQuad(Pipeline pipeline, const NxTexture * texture, const float corners[8], PixelColor color)
{
	if(!recording)
		return;

	uint32_t first;
	NxVertex * v = allocVertices(6, first);
	if(!v)
		return;

	const float invW = 2.0f / screenWidth;
	const float invH = 2.0f / screenHeight;

	// TL TR BR BL, then two triangles: TL TR BR and TL BR BL
	static const float us[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
	static const float vs[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	static const int order[6] = { 0, 1, 2, 0, 2, 3 };

	for(int i = 0; i < 6; i++)
	{
		const int c = order[i];
		v[i].x = corners[c * 2 + 0] * invW - 1.0f;
		v[i].y = corners[c * 2 + 1] * invH - 1.0f;
		v[i].u = us[c];
		v[i].v = vs[c];
		v[i].r = color.r; v[i].g = color.g; v[i].b = color.b; v[i].a = color.a;
	}

	flushUploads();
	useShader(pipeline);
	if(texture)
		bindTexture(texture);

	if(boundMeshBuffer)
	{
		cmdbuf.bindVtxBuffer(0, frames[frame].vertexMem.getGpuAddr(), kVertexBytes);
		boundMeshBuffer = false;
	}
	if(!placementIdentity)
	{
		setPlacement(0.0f, 0.0f, 1.0f, 1.0f);
		placementIdentity = true;
	}

	cmdbuf.draw(DkPrimitive_Triangles, 6, 1, first, 0);
}

void NxVideoDriver::drawMesh(const MeshVertex * vertices, size_t count)
{
	count -= count % 3;
	if(!recording || !vertices || count == 0)
		return;

	uint32_t first;
	NxVertex * v = allocVertices((uint32_t)count, first);
	if(!v)
		return;

	const float invW = 2.0f / screenWidth;
	const float invH = 2.0f / screenHeight;
	for(size_t i = 0; i < count; i++)
	{
		const MeshVertex & m = vertices[i];
		v[i].x = m.x * invW - 1.0f;
		v[i].y = m.y * invH - 1.0f;
		v[i].u = v[i].v = 0.0f;
		v[i].r = m.c.r; v[i].g = m.c.g; v[i].b = m.c.b; v[i].a = m.c.a;
	}

	flushUploads();
	useShader(Pipeline::Color);

	if(boundMeshBuffer)
	{
		cmdbuf.bindVtxBuffer(0, frames[frame].vertexMem.getGpuAddr(), kVertexBytes);
		boundMeshBuffer = false;
	}
	if(!placementIdentity)
	{
		setPlacement(0.0f, 0.0f, 1.0f, 1.0f);
		placementIdentity = true;
	}

	cmdbuf.draw(DkPrimitive_Triangles, (uint32_t)count, 1, first, 0);
}

void NxVideoDriver::drawMeshInstance(const NxMesh * mesh, float x, float y, float scaleX, float scaleY)
{
	if(!recording || !mesh || mesh->count == 0 || drawCount >= kMaxDraws)
		return;
	drawCount++;

	flushUploads();
	useShader(Pipeline::Color);

	cmdbuf.bindVtxBuffer(0, meshHeap.gpuAddr(mesh->block), mesh->block.size);
	boundMeshBuffer = true;

	setPlacement(x * (2.0f / screenWidth) - 1.0f, y * (2.0f / screenHeight) - 1.0f, scaleX, scaleY);
	placementIdentity = false;

	cmdbuf.draw(DkPrimitive_Triangles, mesh->count, 1, 0, 0);
}

/****************************************************************************
 * Textures and meshes
 ***************************************************************************/
NxTexture * NxVideoDriver::createTexture(int width, int height, bool glyph)
{
	if(width <= 0) width = 1;
	if(height <= 0) height = 1;

	if(freeDescriptorCount == 0)
		return nullptr;

	dk::ImageLayout layout;
	dk::ImageLayoutMaker{device}
		.setFormat(glyph ? DkImageFormat_R8_Unorm : DkImageFormat_RGBA8_Unorm)
		.setDimensions(width, height)
		.initialize(layout);

	NxTexture * texture = new (std::nothrow) NxTexture();
	if(!texture)
		return nullptr;

	if(!imageHeap.alloc((uint32_t)layout.getSize(), layout.getAlignment(), texture->block))
	{
		delete texture;
		return nullptr;
	}

	texture->image.initialize(layout, imageHeap.memBlock(texture->block), texture->block.offset);
	texture->descriptor = freeDescriptors[--freeDescriptorCount];
	texture->width = width;
	texture->height = height;
	texture->glyph = glyph;

	dk::ImageDescriptor * descriptors = static_cast<dk::ImageDescriptor*>(descriptorMem.getCpuAddr());
	descriptors[texture->descriptor].initialize(dk::ImageView{texture->image});

	return texture;
}

void NxVideoDriver::uploadTexture(NxTexture * texture, const uint8_t * pixels, int width, int height, int srcStride)
{
	if(!texture || !pixels || width <= 0 || height <= 0)
		return;

	if(width > texture->width) width = texture->width;
	if(height > texture->height) height = texture->height;

	const uint32_t rowBytes = (uint32_t)width * (texture->glyph ? 1 : 4);
	const uint32_t size = rowBytes * (uint32_t)height;
	const DkImageRect rect = { 0, 0, 0, (uint32_t)width, (uint32_t)height, 1 };

	// Small uploads ride in the frame's own command buffer, copied from its staging arena
	const uint32_t offset = AlignUp(stagingUsed, 64);
	if(recording && offset + size <= kStagingBytes)
	{
		uint8_t * dst = static_cast<uint8_t*>(frames[frame].stagingMem.getCpuAddr()) + offset;
		for(int y = 0; y < height; y++)
			memcpy(dst + (size_t)y * rowBytes, pixels + (size_t)y * srcStride, rowBytes);
		stagingUsed = offset + size;

		cmdbuf.copyBufferToImage(DkCopyBuf{ frames[frame].stagingMem.getGpuAddr() + offset, 0, 0 }, dk::ImageView{texture->image}, rect);
		uploadBarrierPending = true;
		return;
	}

	// Too big for the arena, or no frame is being recorded: copy now through a throwaway
	// buffer, and wait for it. Rare: it is a whole full-screen image or an upload while paused.
	dk::UniqueMemBlock staging = dk::MemBlockMaker{device, AlignUp(size, DK_MEMBLOCK_ALIGNMENT)}
		.setFlags(DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached).create();
	dk::UniqueMemBlock cmdMem = dk::MemBlockMaker{device, DK_MEMBLOCK_ALIGNMENT}
		.setFlags(DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached).create();
	if(!staging || !cmdMem)
		return;

	uint8_t * dst = static_cast<uint8_t*>(staging.getCpuAddr());
	for(int y = 0; y < height; y++)
		memcpy(dst + (size_t)y * rowBytes, pixels + (size_t)y * srcStride, rowBytes);

	dk::UniqueCmdBuf copyBuf = dk::CmdBufMaker{device}.create();
	copyBuf.addMemory(cmdMem, 0, cmdMem.getSize());
	copyBuf.copyBufferToImage(DkCopyBuf{ staging.getGpuAddr(), 0, 0 }, dk::ImageView{texture->image}, rect);
	copyBuf.barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
	queue.submitCommands(copyBuf.finishList());
	queue.waitIdle();
}

void NxVideoDriver::retire(NxTexture * texture, NxMesh * mesh)
{
	Retired * r = new (std::nothrow) Retired{ texture, mesh, frameSerial, nullptr };
	if(!r)
		return; // leaks the texture rather than freeing something a frame may still read

	MutexLock guard(retireLock);
	r->next = retired;
	retired = r;
}

void NxVideoDriver::retireTexture(NxTexture * texture)
{
	if(texture)
		retire(texture, nullptr);
}

void NxVideoDriver::retireMesh(NxMesh * mesh)
{
	if(mesh)
		retire(nullptr, mesh);
}

void NxVideoDriver::releaseRetired(uint64_t completedSerial)
{
	MutexLock guard(retireLock);

	Retired ** link = &retired;
	while(*link)
	{
		Retired * r = *link;
		if(r->serial > completedSerial)
		{
			link = &r->next;
			continue;
		}

		*link = r->next;
		if(r->texture)
		{
			imageHeap.free(r->texture->block);
			freeDescriptors[freeDescriptorCount++] = (uint16_t)r->texture->descriptor;
			delete r->texture;
		}
		if(r->mesh)
		{
			meshHeap.free(r->mesh->block);
			delete r->mesh;
		}
		delete r;
	}
}

NxMesh * NxVideoDriver::createMesh(const MeshVertex * vertices, size_t count)
{
	count -= count % 3;
	if(!vertices || count == 0)
		return nullptr;

	NxMesh * mesh = new (std::nothrow) NxMesh();
	if(!mesh)
		return nullptr;

	if(!meshHeap.alloc((uint32_t)(count * sizeof(NxVertex)), 16, mesh->block))
	{
		delete mesh;
		return nullptr;
	}
	mesh->count = (uint32_t)count;

	// NDC for an instance at the canvas origin at scale 1; drawMeshInstance() places it
	NxVertex * v = static_cast<NxVertex*>(meshHeap.cpuAddr(mesh->block));
	const float invW = 2.0f / screenWidth;
	const float invH = 2.0f / screenHeight;
	for(size_t i = 0; i < count; i++)
	{
		v[i].x = vertices[i].x * invW;
		v[i].y = vertices[i].y * invH;
		v[i].u = v[i].v = 0.0f;
		v[i].r = vertices[i].c.r; v[i].g = vertices[i].c.g; v[i].b = vertices[i].c.b; v[i].a = vertices[i].c.a;
	}
	return mesh;
}

/****************************************************************************
 * NxImageRenderer
 ***************************************************************************/
NxImageRenderer::NxImageRenderer(NxVideoDriver * driver_) : driver(driver_) {}

void * NxImageRenderer::createTexture(int width, int height)
{
	return driver->createTexture(width, height, false);
}

void NxImageRenderer::loadTextureData(void * texture, const uint8_t * rgba, int width, int height)
{
	if(!texture || !rgba || width <= 0 || height <= 0)
		return;
	driver->uploadTexture(static_cast<NxTexture*>(texture), rgba, width, height, width * 4);
}

bool NxImageRenderer::canReuseTexture(int allocWidth, int allocHeight, int width, int height) const
{
	return width == allocWidth && height == allocHeight;
}

void NxImageRenderer::destroyTexture(void * texture)
{
	driver->retireTexture(static_cast<NxTexture*>(texture));
}

void NxImageRenderer::drawTexture(void * texture, float xpos, float ypos, uint16_t width, uint16_t height, float degrees, float scaleX, float scaleY, uint8_t alpha)
{
	if(!texture || !driver->isForeground())
		return;

	float corners[8];
	QuadCorners(xpos, ypos, width, height, scaleX, scaleY, degrees, corners);
	driver->drawQuad(NxVideoDriver::Pipeline::Texture, static_cast<NxTexture*>(texture), corners, PixelColor{ 255, 255, 255, alpha });
}

void NxImageRenderer::drawRectangle(float x, float y, float width, float height, PixelColor color)
{
	if(!driver->isForeground())
		return;

	float corners[8];
	RectCorners(x, y, width, height, corners);
	driver->drawQuad(NxVideoDriver::Pipeline::Color, nullptr, corners, color);
}

void NxImageRenderer::drawMesh(const MeshVertex * vertices, size_t count)
{
	driver->drawMesh(vertices, count);
}

void * NxImageRenderer::createMesh(const MeshVertex * vertices, size_t count)
{
	return driver->createMesh(vertices, count);
}

void NxImageRenderer::destroyMesh(void * mesh)
{
	driver->retireMesh(static_cast<NxMesh*>(mesh));
}

void NxImageRenderer::drawMeshInstance(void * mesh, float x, float y, float scaleX, float scaleY)
{
	driver->drawMeshInstance(static_cast<const NxMesh*>(mesh), x, y, scaleX, scaleY);
}

/****************************************************************************
 * NxGlyphRenderer
 ***************************************************************************/
NxGlyphRenderer::NxGlyphRenderer(NxVideoDriver * driver_) : driver(driver_) {}

void * NxGlyphRenderer::createTexture(uint16_t width, uint16_t height)
{
	return driver->createTexture(width, height, true);
}

void NxGlyphRenderer::loadTextureData(void * texture, FT_Bitmap * bitmap)
{
	if(!texture || !bitmap || !bitmap->buffer || bitmap->width == 0 || bitmap->rows == 0)
		return;

	const int pitch = bitmap->pitch < 0 ? -bitmap->pitch : bitmap->pitch;
	driver->uploadTexture(static_cast<NxTexture*>(texture), bitmap->buffer, (int)bitmap->width, (int)bitmap->rows, pitch ? pitch : (int)bitmap->width);
}

void NxGlyphRenderer::destroyTexture(void * texture)
{
	driver->retireTexture(static_cast<NxTexture*>(texture));
}

void NxGlyphRenderer::drawQuad(void * texture, int16_t screenX, int16_t screenY, uint16_t width, uint16_t height, const PixelColor & color)
{
	drawQuadF(texture, screenX, screenY, width, height, color);
}

void NxGlyphRenderer::drawQuadF(void * texture, float x, float y, float width, float height, const PixelColor & color)
{
	if(!texture || !driver->isForeground())
		return;

	float corners[8];
	RectCorners(x, y, width, height, corners);
	driver->drawQuad(NxVideoDriver::Pipeline::Glyph, static_cast<NxTexture*>(texture), corners, color);
}

void NxGlyphRenderer::drawFeature(int16_t screenX, int16_t screenY, uint16_t width, uint16_t height, const PixelColor & color)
{
	if(!driver->isForeground())
		return;

	float corners[8];
	RectCorners(screenX, screenY, width, height, corners);
	driver->drawQuad(NxVideoDriver::Pipeline::Color, nullptr, corners, color);
}
