/****************************************************************************
 * Platform Abstraction Layer (SDL driver)
 * Daryl Borth 2026
 * SdlVideoDriver.cpp
 ***************************************************************************/
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <unistd.h>

#include "../Platform.h"
#include "SdlVideoDriver.h"

#include "ui_vsh_spv.h"
#include "ui_color_fsh_spv.h"
#include "ui_texture_fsh_spv.h"
#include "ui_glyph_fsh_spv.h"

namespace
{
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

	template<typename T>
	bool Grow(T *& array, uint32_t & capacity, uint32_t needed, uint32_t initial)
	{
		if(needed <= capacity)
			return true;
		uint32_t grown = capacity ? capacity : initial;
		while(grown < needed)
			grown *= 2;
		T * bigger = static_cast<T *>(realloc(array, (size_t)grown * sizeof(T)));
		if(!bigger)
			return false;
		array = bigger;
		capacity = grown;
		return true;
	}
}

/****************************************************************************
 * SdlVideoDriver
 ***************************************************************************/
SdlVideoDriver::SdlVideoDriver() {}

SdlVideoDriver::~SdlVideoDriver()
{
	shutdown();
}

bool SdlVideoDriver::isForeground() const
{
	return platform->getStatus() == Status::Running;
}

// Without a window and a GPU device there is nothing to draw on and nothing could be shown, so say why and stop
void SdlVideoDriver::fail(const char * what)
{
	char message[512];
	snprintf(message, sizeof(message), "%s: %s", what, SDL_GetError());
	SDL_LogError(SDL_LOG_CATEGORY_VIDEO, "%s", message);
	// A fullscreen window would hide the message box
	if(window)
		SDL_HideWindow(window);
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_NAME_STRING), message, nullptr);
	exit(EXIT_FAILURE);
}

SDL_GPUShader * SdlVideoDriver::makeShader(const uint8_t * code, size_t size, SDL_GPUShaderStage stage, uint32_t samplers, uint32_t uniforms)
{
	SDL_GPUShaderCreateInfo info = {};
	info.code = code;
	info.code_size = size;
	info.entrypoint = "main";
	info.format = SDL_GPU_SHADERFORMAT_SPIRV;
	info.stage = stage;
	info.num_samplers = samplers;
	info.num_uniform_buffers = uniforms;
	return SDL_CreateGPUShader(device, &info);
}

bool SdlVideoDriver::createShaders()
{
	vertexShader  = makeShader(ui_vsh_spv,         ui_vsh_spv_size,         SDL_GPU_SHADERSTAGE_VERTEX,   0, 1);
	colorShader   = makeShader(ui_color_fsh_spv,   ui_color_fsh_spv_size,   SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
	textureShader = makeShader(ui_texture_fsh_spv, ui_texture_fsh_spv_size, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
	glyphShader   = makeShader(ui_glyph_fsh_spv,   ui_glyph_fsh_spv_size,   SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
	return vertexShader && colorShader && textureShader && glyphShader;
}

bool SdlVideoDriver::createPipelines()
{
	SDL_GPUVertexBufferDescription bufferDesc = {};
	bufferDesc.slot = 0;
	bufferDesc.pitch = sizeof(SdlVertex);
	bufferDesc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

	SDL_GPUVertexAttribute attributes[3] = {};
	attributes[0].location = 0;
	attributes[0].buffer_slot = 0;
	attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
	attributes[0].offset = offsetof(SdlVertex, x);
	attributes[1].location = 1;
	attributes[1].buffer_slot = 0;
	attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
	attributes[1].offset = offsetof(SdlVertex, u);
	attributes[2].location = 2;
	attributes[2].buffer_slot = 0;
	attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
	attributes[2].offset = offsetof(SdlVertex, r);

	// Straight alpha, source over
	SDL_GPUColorTargetDescription target = {};
	target.format = SDL_GetGPUSwapchainTextureFormat(device, window);
	target.blend_state.enable_blend = true;
	target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
	target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
	target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
	target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
	target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
	target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
	target.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B | SDL_GPU_COLORCOMPONENT_A;

	SDL_GPUGraphicsPipelineCreateInfo info = {};
	info.vertex_shader = vertexShader;
	info.vertex_input_state.vertex_buffer_descriptions = &bufferDesc;
	info.vertex_input_state.num_vertex_buffers = 1;
	info.vertex_input_state.vertex_attributes = attributes;
	info.vertex_input_state.num_vertex_attributes = 3;
	info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
	info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
	info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
	info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;
	info.target_info.color_target_descriptions = &target;
	info.target_info.num_color_targets = 1;

	info.fragment_shader = colorShader;
	colorPipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
	info.fragment_shader = textureShader;
	texturePipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
	info.fragment_shader = glyphShader;
	glyphPipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
	return colorPipeline && texturePipeline && glyphPipeline;
}

void SdlVideoDriver::init(int canvasHeight, DisplayAspect aspect)
{
	screenHeight = canvasHeight;
	startTick = SDL_GetTicksNS();

	subsystemOpen = SDL_InitSubSystem(SDL_INIT_VIDEO);
	if(!subsystemOpen)
		fail("Unable to start video");

	// The OS cursor is never wanted: the app draws its own pointer
	const bool windowed = getenv("LIBGUI_WINDOWED") != nullptr;
	SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
	if(!windowed)
		flags |= SDL_WINDOW_FULLSCREEN;
	window = SDL_CreateWindow(SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_NAME_STRING), 1280, 720, flags);
	if(!window)
		fail("Unable to create a window");
	SDL_HideCursor();
	// A fullscreen window takes its size from the desktop once the system has agreed to it
	SDL_SyncWindow(window);

	device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr);
	if(!device)
		fail("Unable to start Vulkan (is a Vulkan driver installed?)");
	claimed = SDL_ClaimWindowForGPUDevice(device, window);
	if(!claimed)
		fail("Unable to use the window for drawing");
	SDL_SetGPUAllowedFramesInFlight(device, 2);

	// The canvas takes the window's shape, and text is rasterized at the size it has on screen
	int pixelWidth = 0, pixelHeight = 0;
	SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight);
	if(pixelWidth <= 0 || pixelHeight <= 0)
	{
		pixelWidth = ViewTransform::CanvasWidth(canvasHeight, ViewTransform::AspectOf(aspect, 16.0f / 9.0f));
		pixelHeight = canvasHeight;
	}
	const float windowAspect = (float)pixelWidth / pixelHeight;
	screenWidth = ViewTransform::CanvasWidth(canvasHeight, ViewTransform::AspectOf(aspect, windowAspect));
	setView(ViewTransform::Fit(screenWidth, canvasHeight, pixelWidth, pixelHeight, windowAspect));

	updateRefreshRate();

	SDL_GPUSamplerCreateInfo samplerInfo = {};
	samplerInfo.min_filter = SDL_GPU_FILTER_LINEAR;
	samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;
	samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
	samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
	samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
	samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
	sampler = SDL_CreateGPUSampler(device, &samplerInfo);

	if(!sampler || !createShaders() || !createPipelines())
		fail("Unable to set up drawing");

	imageRenderer = new SdlImageRenderer(this);
	glyphRenderer = new SdlGlyphRenderer(this);
}

void SdlVideoDriver::shutdown()
{
	if(device)
		SDL_WaitForGPUIdle(device);

	delete imageRenderer;
	imageRenderer = nullptr;
	delete glyphRenderer;
	glyphRenderer = nullptr;

	if(device)
	{
		// Copies that never ran, and everything let go of since
		for(uint32_t i = 0; i < uploadCount; i++)
			SDL_ReleaseGPUTransferBuffer(device, uploads[i].source);
		uploadCount = 0;
		releaseRetired();

		if(vertexBuffer) SDL_ReleaseGPUBuffer(device, vertexBuffer);
		if(vertexTransfer) SDL_ReleaseGPUTransferBuffer(device, vertexTransfer);
		vertexBuffer = nullptr;
		vertexTransfer = nullptr;
		vertexBufferBytes = 0;

		if(colorPipeline) SDL_ReleaseGPUGraphicsPipeline(device, colorPipeline);
		if(texturePipeline) SDL_ReleaseGPUGraphicsPipeline(device, texturePipeline);
		if(glyphPipeline) SDL_ReleaseGPUGraphicsPipeline(device, glyphPipeline);
		colorPipeline = texturePipeline = glyphPipeline = nullptr;
		if(vertexShader) SDL_ReleaseGPUShader(device, vertexShader);
		if(colorShader) SDL_ReleaseGPUShader(device, colorShader);
		if(textureShader) SDL_ReleaseGPUShader(device, textureShader);
		if(glyphShader) SDL_ReleaseGPUShader(device, glyphShader);
		vertexShader = colorShader = textureShader = glyphShader = nullptr;
		if(sampler) SDL_ReleaseGPUSampler(device, sampler);
		sampler = nullptr;

		if(claimed)
			SDL_ReleaseWindowFromGPUDevice(device, window);
		claimed = false;
		SDL_DestroyGPUDevice(device);
		device = nullptr;
	}

	if(window)
	{
		SDL_DestroyWindow(window);
		window = nullptr;
	}

	free(vertices);
	vertices = nullptr;
	vertexCount = vertexCapacity = 0;
	free(draws);
	draws = nullptr;
	drawCount = drawCapacity = 0;
	free(uploads);
	uploads = nullptr;
	uploadCapacity = 0;

	if(subsystemOpen)
	{
		SDL_QuitSubSystem(SDL_INIT_VIDEO);
		subsystemOpen = false;
	}
}

void SdlVideoDriver::toggleFullscreen()
{
	if(!window)
		return;
	const bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
	SDL_SetWindowFullscreen(window, !fullscreen);
}

void SdlVideoDriver::updateRefreshRate()
{
	if(!window)
		return;
	const SDL_DisplayMode * mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
	refreshRate = (mode && mode->refresh_rate >= 24.0f) ? (int)(mode->refresh_rate + 0.5f) : 60;
}

void SdlVideoDriver::logInfo() const
{
	int width = 0, height = 0;
	if(window)
		SDL_GetWindowSizeInPixels(window, &width, &height);
	LOG_INFO("Video: %s, GPU: %s, window %dx%d pixels at %d Hz, canvas %dx%d",
		SDL_GetCurrentVideoDriver(), device ? SDL_GetGPUDeviceDriver(device) : "none",
		width, height, refreshRate, screenWidth, screenHeight);
}

uint32_t SdlVideoDriver::getFrameTimer()
{
	// Frames elapsed at 60000/1001 Hz
	const uint64_t elapsed = SDL_GetTicksNS() - startTick;
	return (uint32_t)((elapsed * 60000ULL) / (1000000000ULL * 1001ULL));
}

void SdlVideoDriver::clearScreen(const PixelColor& color)
{
	clearColor = color;
}

/****************************************************************************
 * Frame
 ***************************************************************************/
void SdlVideoDriver::queueUpload(const Upload & upload)
{
	MutexLock guard(queueLock);
	if(!Grow(uploads, uploadCapacity, uploadCount + 1, 64))
	{
		SDL_ReleaseGPUTransferBuffer(device, upload.source);
		return;
	}
	uploads[uploadCount++] = upload;
}

void SdlVideoDriver::recordCopies(SDL_GPUCommandBuffer * cmd)
{
	const uint32_t vertexBytes = vertexCount * (uint32_t)sizeof(SdlVertex);

	// This frame's vertices go to the GPU in one transfer. The buffers are made larger when a frame
	// outgrows them, and kept
	if(vertexBytes > vertexBufferBytes)
	{
		if(vertexBuffer) SDL_ReleaseGPUBuffer(device, vertexBuffer);
		if(vertexTransfer) SDL_ReleaseGPUTransferBuffer(device, vertexTransfer);
		uint32_t bytes = vertexBufferBytes ? vertexBufferBytes : 256 * 1024;
		while(bytes < vertexBytes)
			bytes *= 2;

		SDL_GPUBufferCreateInfo bufferInfo = {};
		bufferInfo.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
		bufferInfo.size = bytes;
		vertexBuffer = SDL_CreateGPUBuffer(device, &bufferInfo);

		SDL_GPUTransferBufferCreateInfo transferInfo = {};
		transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
		transferInfo.size = bytes;
		vertexTransfer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
		vertexBufferBytes = (vertexBuffer && vertexTransfer) ? bytes : 0;
	}

	SDL_GPUCopyPass * copy = SDL_BeginGPUCopyPass(cmd);

	if(vertexBytes > 0 && vertexBufferBytes >= vertexBytes)
	{
		void * mapped = SDL_MapGPUTransferBuffer(device, vertexTransfer, true);
		if(mapped)
		{
			memcpy(mapped, vertices, vertexBytes);
			SDL_UnmapGPUTransferBuffer(device, vertexTransfer);
			SDL_GPUTransferBufferLocation source = { vertexTransfer, 0 };
			SDL_GPUBufferRegion destination = { vertexBuffer, 0, vertexBytes };
			SDL_UploadToGPUBuffer(copy, &source, &destination, true);
		}
	}

	// Uploads other threads queued
	Upload * pending = nullptr;
	uint32_t pendingCount = 0;
	{
		MutexLock guard(queueLock);
		pending = uploads;
		pendingCount = uploadCount;
		uploads = nullptr;
		uploadCount = uploadCapacity = 0;
	}
	for(uint32_t i = 0; i < pendingCount; i++)
	{
		const Upload & u = pending[i];
		SDL_GPUTransferBufferLocation source = { u.source, 0 };
		if(u.texture)
		{
			SDL_GPUTextureTransferInfo from = {};
			from.transfer_buffer = u.source;
			from.pixels_per_row = u.width;
			from.rows_per_layer = u.height;
			SDL_GPUTextureRegion to = {};
			to.texture = u.texture->texture;
			to.w = u.width;
			to.h = u.height;
			to.d = 1;
			SDL_UploadToGPUTexture(copy, &from, &to, false);
		}
		else if(u.mesh)
		{
			SDL_GPUBufferRegion to = { u.mesh->buffer, 0, u.bytes };
			SDL_UploadToGPUBuffer(copy, &source, &to, false);
		}
		SDL_ReleaseGPUTransferBuffer(device, u.source);
	}
	free(pending);

	SDL_EndGPUCopyPass(copy);
}

void SdlVideoDriver::drawFrame(SDL_GPUCommandBuffer * cmd, SDL_GPUTexture * target)
{
	SDL_GPUColorTargetInfo colorTarget = {};
	colorTarget.texture = target;
	colorTarget.clear_color = { clearColor.r / 255.0f, clearColor.g / 255.0f, clearColor.b / 255.0f, clearColor.a / 255.0f };
	colorTarget.load_op = SDL_GPU_LOADOP_CLEAR;
	colorTarget.store_op = SDL_GPU_STOREOP_STORE;

	SDL_GPURenderPass * pass = SDL_BeginGPURenderPass(cmd, &colorTarget, 1, nullptr);

	// The canvas's place on the window: everything is recorded as if it filled the target
	const SDL_GPUViewport viewport = { view.x, view.y, view.width, view.height, 0.0f, 1.0f };
	SDL_SetGPUViewport(pass, &viewport);

	Pipeline boundPipeline = Pipeline::None;
	const void * boundVertices = nullptr;
	const SdlTexture * boundTexture = nullptr;

	for(uint32_t i = 0; i < drawCount; i++)
	{
		const DrawCmd & d = draws[i];

		if(d.pipeline != boundPipeline)
		{
			SDL_GPUGraphicsPipeline * pipeline = colorPipeline;
			if(d.pipeline == Pipeline::Texture)
				pipeline = texturePipeline;
			else if(d.pipeline == Pipeline::Glyph)
				pipeline = glyphPipeline;
			SDL_BindGPUGraphicsPipeline(pass, pipeline);
			boundPipeline = d.pipeline;
		}

		SDL_GPUBuffer * source = d.mesh ? d.mesh->buffer : vertexBuffer;
		if(source != boundVertices)
		{
			SDL_GPUBufferBinding binding = { source, 0 };
			SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
			boundVertices = source;
		}

		if(d.texture && d.texture != boundTexture)
		{
			SDL_GPUTextureSamplerBinding binding = { d.texture->texture, sampler };
			SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
			boundTexture = d.texture;
		}

		SDL_PushGPUVertexUniformData(cmd, 0, d.xf, sizeof(d.xf));
		SDL_DrawGPUPrimitives(pass, d.count, 1, d.first, 0);
	}

	SDL_EndGPURenderPass(pass);
}

void SdlVideoDriver::render()
{
	if(!device || !claimed)
	{
		usleep(16000);
		return;
	}

	SDL_GPUCommandBuffer * cmd = SDL_AcquireGPUCommandBuffer(device);
	if(cmd)
	{
		recordCopies(cmd);

		// A frame with nothing in it still clears and presents
		SDL_GPUTexture * target = nullptr;
		Uint32 targetWidth = 0, targetHeight = 0;
		if(!isForeground())
			usleep(16000); // out of the foreground nothing paces the caller: don't let it spin
		else if(SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window, &target, &targetWidth, &targetHeight) && target)
		{
			// The window may have been resized or taken fullscreen: the canvas keeps its shape
			if(targetWidth > 0 && targetHeight > 0 &&
				((int)targetWidth != view.targetWidth || (int)targetHeight != view.targetHeight))
				setView(ViewTransform::Fit(screenWidth, screenHeight, (int)targetWidth, (int)targetHeight,
					(float)targetWidth / targetHeight));
			drawFrame(cmd, target);
		}

		SDL_SubmitGPUCommandBuffer(cmd);
	}

	// Presenting normally waits for vsync, but not everywhere (WSLg, some compositors and drivers), and the
	// menu loop and its timing rely on frames going out no faster than refreshRate. So always hold that pace
	// here; where vsync does wait, this finds it is already late enough and does not sleep
	{
		const uint64_t period = 1000000000ULL / (uint64_t)refreshRate;
		const uint64_t now = SDL_GetTicksNS();
		if(nextPresentNs == 0 || now > nextPresentNs + 4 * period)
			nextPresentNs = now; // first frame, or far behind: do not rush to catch up
		nextPresentNs += period;
		if(nextPresentNs > now)
			SDL_DelayPrecise(nextPresentNs - now);
	}

	// Everything recorded has been sent: what was let go of while it was recorded can go now
	releaseRetired();
	vertexCount = 0;
	drawCount = 0;
	frameCount++;
}

/****************************************************************************
 * Drawing
 ***************************************************************************/
SdlVertex * SdlVideoDriver::allocVertices(uint32_t count, uint32_t & first)
{
	if(vertexCount + count > kMaxVertices || !Grow(vertices, vertexCapacity, vertexCount + count, 65536))
		return nullptr;
	first = vertexCount;
	vertexCount += count;
	return vertices + first;
}

SdlVideoDriver::DrawCmd * SdlVideoDriver::allocDraw()
{
	if(!Grow(draws, drawCapacity, drawCount + 1, 2048))
		return nullptr;
	return &draws[drawCount++];
}

void SdlVideoDriver::drawQuad(Pipeline pipeline, const SdlTexture * texture, const float corners[8], PixelColor color)
{
	uint32_t first;
	SdlVertex * v = allocVertices(6, first);
	if(!v)
		return;
	DrawCmd * d = allocDraw();
	if(!d)
	{
		vertexCount -= 6;
		return;
	}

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

	d->pipeline = pipeline;
	d->texture = texture;
	d->mesh = nullptr;
	d->first = first;
	d->count = 6;
	d->xf[0] = 0.0f; d->xf[1] = 0.0f; d->xf[2] = 1.0f; d->xf[3] = 1.0f;
}

void SdlVideoDriver::drawMesh(const MeshVertex * meshVertices, size_t count)
{
	count -= count % 3;
	if(!meshVertices || count == 0)
		return;

	uint32_t first;
	SdlVertex * v = allocVertices((uint32_t)count, first);
	if(!v)
		return;
	DrawCmd * d = allocDraw();
	if(!d)
	{
		vertexCount -= (uint32_t)count;
		return;
	}

	const float invW = 2.0f / screenWidth;
	const float invH = 2.0f / screenHeight;
	for(size_t i = 0; i < count; i++)
	{
		const MeshVertex & m = meshVertices[i];
		v[i].x = m.x * invW - 1.0f;
		v[i].y = m.y * invH - 1.0f;
		v[i].u = v[i].v = 0.0f;
		v[i].r = m.c.r; v[i].g = m.c.g; v[i].b = m.c.b; v[i].a = m.c.a;
	}

	d->pipeline = Pipeline::Color;
	d->texture = nullptr;
	d->mesh = nullptr;
	d->first = first;
	d->count = (uint32_t)count;
	d->xf[0] = 0.0f; d->xf[1] = 0.0f; d->xf[2] = 1.0f; d->xf[3] = 1.0f;
}

void SdlVideoDriver::drawMeshInstance(const SdlMesh * mesh, float x, float y, float scaleX, float scaleY)
{
	if(!mesh || mesh->count == 0)
		return;
	DrawCmd * d = allocDraw();
	if(!d)
		return;

	d->pipeline = Pipeline::Color;
	d->texture = nullptr;
	d->mesh = mesh;
	d->first = 0;
	d->count = mesh->count;
	d->xf[0] = x * (2.0f / screenWidth) - 1.0f;
	d->xf[1] = y * (2.0f / screenHeight) - 1.0f;
	d->xf[2] = scaleX;
	d->xf[3] = scaleY;
}

/****************************************************************************
 * Textures and meshes
 ***************************************************************************/
SdlTexture * SdlVideoDriver::createTexture(int width, int height, bool glyph)
{
	if(!device)
		return nullptr;
	if(width <= 0) width = 1;
	if(height <= 0) height = 1;

	SDL_GPUTextureCreateInfo info = {};
	info.type = SDL_GPU_TEXTURETYPE_2D;
	info.format = glyph ? SDL_GPU_TEXTUREFORMAT_R8_UNORM : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
	info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
	info.width = (uint32_t)width;
	info.height = (uint32_t)height;
	info.layer_count_or_depth = 1;
	info.num_levels = 1;

	SdlTexture * texture = new (std::nothrow) SdlTexture();
	if(!texture)
		return nullptr;
	texture->texture = SDL_CreateGPUTexture(device, &info);
	if(!texture->texture)
	{
		delete texture;
		return nullptr;
	}
	texture->width = width;
	texture->height = height;
	texture->glyph = glyph;
	return texture;
}

void SdlVideoDriver::uploadTexture(SdlTexture * texture, const uint8_t * pixels, int width, int height, int srcStride)
{
	if(!device || !texture || !pixels || width <= 0 || height <= 0)
		return;

	if(width > texture->width) width = texture->width;
	if(height > texture->height) height = texture->height;

	const uint32_t rowBytes = (uint32_t)width * (texture->glyph ? 1 : 4);
	const uint32_t size = rowBytes * (uint32_t)height;

	SDL_GPUTransferBufferCreateInfo info = {};
	info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
	info.size = size;
	SDL_GPUTransferBuffer * source = SDL_CreateGPUTransferBuffer(device, &info);
	if(!source)
		return;

	uint8_t * dst = static_cast<uint8_t *>(SDL_MapGPUTransferBuffer(device, source, false));
	if(!dst)
	{
		SDL_ReleaseGPUTransferBuffer(device, source);
		return;
	}
	for(int y = 0; y < height; y++)
		memcpy(dst + (size_t)y * rowBytes, pixels + (size_t)y * srcStride, rowBytes);
	SDL_UnmapGPUTransferBuffer(device, source);

	Upload upload = {};
	upload.texture = texture;
	upload.source = source;
	upload.width = (uint32_t)width;
	upload.height = (uint32_t)height;
	upload.bytes = size;
	queueUpload(upload);
}

void SdlVideoDriver::retire(SdlTexture * texture, SdlMesh * mesh)
{
	Retired * r = new (std::nothrow) Retired{ texture, mesh, nullptr };
	if(!r)
		return; // leaks the texture rather than freeing something a frame may still name

	MutexLock guard(queueLock);
	r->next = retired;
	retired = r;
}

void SdlVideoDriver::retireTexture(SdlTexture * texture)
{
	if(texture)
		retire(texture, nullptr);
}

void SdlVideoDriver::retireMesh(SdlMesh * mesh)
{
	if(mesh)
		retire(nullptr, mesh);
}

void SdlVideoDriver::releaseRetired()
{
	Retired * list;
	{
		MutexLock guard(queueLock);
		list = retired;
		retired = nullptr;
	}

	while(list)
	{
		Retired * r = list;
		list = r->next;
		if(r->texture)
		{
			// SDL holds the GPU memory until the frames using it have finished
			SDL_ReleaseGPUTexture(device, r->texture->texture);
			delete r->texture;
		}
		if(r->mesh)
		{
			SDL_ReleaseGPUBuffer(device, r->mesh->buffer);
			delete r->mesh;
		}
		delete r;
	}
}

SdlMesh * SdlVideoDriver::createMesh(const MeshVertex * meshVertices, size_t count)
{
	count -= count % 3;
	if(!device || !meshVertices || count == 0)
		return nullptr;

	const uint32_t bytes = (uint32_t)(count * sizeof(SdlVertex));

	SDL_GPUBufferCreateInfo bufferInfo = {};
	bufferInfo.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
	bufferInfo.size = bytes;
	SDL_GPUBuffer * buffer = SDL_CreateGPUBuffer(device, &bufferInfo);
	if(!buffer)
		return nullptr;

	SDL_GPUTransferBufferCreateInfo transferInfo = {};
	transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
	transferInfo.size = bytes;
	SDL_GPUTransferBuffer * source = SDL_CreateGPUTransferBuffer(device, &transferInfo);
	SdlVertex * v = source ? static_cast<SdlVertex *>(SDL_MapGPUTransferBuffer(device, source, false)) : nullptr;
	SdlMesh * mesh = v ? new (std::nothrow) SdlMesh() : nullptr;
	if(!mesh)
	{
		if(source) SDL_ReleaseGPUTransferBuffer(device, source);
		SDL_ReleaseGPUBuffer(device, buffer);
		return nullptr;
	}

	// NDC for an instance at the canvas origin at scale 1; drawMeshInstance() places it
	const float invW = 2.0f / screenWidth;
	const float invH = 2.0f / screenHeight;
	for(size_t i = 0; i < count; i++)
	{
		v[i].x = meshVertices[i].x * invW;
		v[i].y = meshVertices[i].y * invH;
		v[i].u = v[i].v = 0.0f;
		v[i].r = meshVertices[i].c.r; v[i].g = meshVertices[i].c.g; v[i].b = meshVertices[i].c.b; v[i].a = meshVertices[i].c.a;
	}
	SDL_UnmapGPUTransferBuffer(device, source);

	mesh->buffer = buffer;
	mesh->count = (uint32_t)count;

	Upload upload = {};
	upload.mesh = mesh;
	upload.source = source;
	upload.bytes = bytes;
	queueUpload(upload);
	return mesh;
}

/****************************************************************************
 * SdlImageRenderer
 ***************************************************************************/
SdlImageRenderer::SdlImageRenderer(SdlVideoDriver * driver_) : driver(driver_) {}

void * SdlImageRenderer::createTexture(int width, int height)
{
	return driver->createTexture(width, height, false);
}

void SdlImageRenderer::loadTextureData(void * texture, const uint8_t * rgba, int width, int height)
{
	if(!texture || !rgba || width <= 0 || height <= 0)
		return;
	driver->uploadTexture(static_cast<SdlTexture*>(texture), rgba, width, height, width * 4);
}

bool SdlImageRenderer::canReuseTexture(int allocWidth, int allocHeight, int width, int height) const
{
	return width == allocWidth && height == allocHeight;
}

void SdlImageRenderer::destroyTexture(void * texture)
{
	driver->retireTexture(static_cast<SdlTexture*>(texture));
}

void SdlImageRenderer::drawTexture(void * texture, float xpos, float ypos, uint16_t width, uint16_t height, float degrees, float scaleX, float scaleY, uint8_t alpha)
{
	if(!texture || !driver->isForeground())
		return;

	float corners[8];
	QuadCorners(xpos, ypos, width, height, scaleX, scaleY, degrees, corners);
	driver->drawQuad(SdlVideoDriver::Pipeline::Texture, static_cast<SdlTexture*>(texture), corners, PixelColor{ 255, 255, 255, alpha });
}

void SdlImageRenderer::drawRectangle(float x, float y, float width, float height, PixelColor color)
{
	if(!driver->isForeground())
		return;

	float corners[8];
	RectCorners(x, y, width, height, corners);
	driver->drawQuad(SdlVideoDriver::Pipeline::Color, nullptr, corners, color);
}

void SdlImageRenderer::drawMesh(const MeshVertex * vertices, size_t count)
{
	if(!driver->isForeground())
		return;
	driver->drawMesh(vertices, count);
}

void * SdlImageRenderer::createMesh(const MeshVertex * vertices, size_t count)
{
	return driver->createMesh(vertices, count);
}

void SdlImageRenderer::destroyMesh(void * mesh)
{
	driver->retireMesh(static_cast<SdlMesh*>(mesh));
}

void SdlImageRenderer::drawMeshInstance(void * mesh, float x, float y, float scaleX, float scaleY)
{
	if(!driver->isForeground())
		return;
	driver->drawMeshInstance(static_cast<const SdlMesh*>(mesh), x, y, scaleX, scaleY);
}

/****************************************************************************
 * SdlGlyphRenderer
 ***************************************************************************/
SdlGlyphRenderer::SdlGlyphRenderer(SdlVideoDriver * driver_) : driver(driver_) {}

void * SdlGlyphRenderer::createTexture(uint16_t width, uint16_t height)
{
	return driver->createTexture(width, height, true);
}

void SdlGlyphRenderer::loadTextureData(void * texture, FT_Bitmap * bitmap)
{
	if(!texture || !bitmap || !bitmap->buffer || bitmap->width == 0 || bitmap->rows == 0)
		return;

	const int pitch = bitmap->pitch < 0 ? -bitmap->pitch : bitmap->pitch;
	driver->uploadTexture(static_cast<SdlTexture*>(texture), bitmap->buffer, (int)bitmap->width, (int)bitmap->rows, pitch ? pitch : (int)bitmap->width);
}

void SdlGlyphRenderer::destroyTexture(void * texture)
{
	driver->retireTexture(static_cast<SdlTexture*>(texture));
}

void SdlGlyphRenderer::drawQuad(void * texture, int16_t screenX, int16_t screenY, uint16_t width, uint16_t height, const PixelColor & color)
{
	drawQuadF(texture, screenX, screenY, width, height, color);
}

void SdlGlyphRenderer::drawQuadF(void * texture, float x, float y, float width, float height, const PixelColor & color)
{
	if(!texture || !driver->isForeground())
		return;

	float corners[8];
	RectCorners(x, y, width, height, corners);
	driver->drawQuad(SdlVideoDriver::Pipeline::Glyph, static_cast<SdlTexture*>(texture), corners, color);
}

void SdlGlyphRenderer::drawFeature(int16_t screenX, int16_t screenY, uint16_t width, uint16_t height, const PixelColor & color)
{
	if(!driver->isForeground())
		return;

	float corners[8];
	RectCorners(screenX, screenY, width, height, corners);
	driver->drawQuad(SdlVideoDriver::Pipeline::Color, nullptr, corners, color);
}
