/****************************************************************************
 * Platform Abstraction Layer (Switch driver)
 * Daryl Borth 2026
 * NxVideoDriver.h
 ***************************************************************************/
#pragma once
#include "NxSwitch.h"
// No libnx here: the emulator core's own u8..u64 typedefs clash with libnx's, and NxEmulatorVideo includes this
#include <deko3d.hpp>
#include "../VideoDriver.h"
#include "../Mutex.h"
#include "NxGpuHeap.h"

//!A texture owned by NxImageRenderer or NxGlyphRenderer.
//!\ingroup grp_nx
struct NxTexture
{
	dk::Image image;
	NxHeapBlock block;       //!<memory the image lives in
	uint32_t descriptor;     //!<slot in the image descriptor table
	int width;
	int height;
	bool glyph;              //!<single channel (R8) glyph coverage rather than RGBA
};

//!A triangle list kept in GPU-readable memory between frames (ImageRenderer::createMesh()).
//!Vertices are stored as for any draw, positioned in NDC for an instance at the canvas origin
//!at scale 1, so drawing one only needs an offset and a scale.
//!\ingroup grp_nx
struct NxMesh
{
	NxHeapBlock block;
	uint32_t count;
};

//!One interleaved vertex of every UI draw: 20 bytes.
//!\ingroup grp_nx
struct NxVertex
{
	float x, y;          //!<NDC position
	float u, v;          //!<texture coordinate
	uint8_t r, g, b, a;  //!<straight RGBA color
};

//!Switch VideoDriver: deko3d. The swapchain is 1920x1080, and the UI is rendered at that size,
//!which the system scales to the panel in handheld mode. A frame that needs real screen pixels
//!(pixel art, video, scanlines) can instead be rendered at the size of the screen with
//!useTargetResolution(): the panel's 1280x720 in handheld. The design canvas is 16:9 (856x480)
//!and placed on either by a viewport.
//!
//!Draws are recorded straight into the frame's command buffer, with their vertices written to a
//!per-frame arena. Two frames are in flight: render() submits one and, at the start of the next,
//!waits for the frame before it to retire. Anything freed while a frame may still use it
//!(textures, meshes) is held back until that frame has retired.
//!\ingroup grp_nx
class NxVideoDriver : public VideoDriver
{
	public:
		NxVideoDriver();
		~NxVideoDriver() override;
		void init(int canvasHeight, DisplayAspect aspect) override;
		void shutdown() override;
		void render() override;
		void clearScreen(const PixelColor& color) override;
		int getScreenWidth() const override { return screenWidth; }
		int getScreenHeight() const override { return screenHeight; }
		uint32_t getFrameTimer() override;
		int getRefreshRate() const override { return 60; }
		float getDeltaTime() const override { return 1.0f / 60.0f; }
		ImageRenderer* getImageRenderer() override { return imageRenderer; }
		GlyphRenderer* getGlyphRenderer() override { return glyphRenderer; }

		//!Size of the swapchain images, which the UI fills
		static const int kTargetWidth = 1920;
		static const int kTargetHeight = 1080;
		//!Size of the handheld panel
		static const int kHandheldWidth = 1280;
		static const int kHandheldHeight = 720;

		//!\name Rendering at the screen's own resolution
		//!@{
		//!Size of the screen in pixels: what useTargetResolution() renders at. Follows docking, from the next frame on
		int getTargetWidth() const { return targetWidth; }
		int getTargetHeight() const { return targetHeight; }
		//!Where the canvas sits at that size. getView() is the UI's, on the whole swapchain image
		const ViewTransform& getTargetView() const { return targetView; }
		//!Renders this frame at getTargetWidth() x getTargetHeight(), in the top left of the swapchain
		//!image, and has only that part shown. Lasts until render(). Call before anything is drawn
		void useTargetResolution();
		//!@}

		//!False while the OS has taken the foreground away (HOME menu, sleep): nothing is drawn or presented then
		bool isForeground() const;

		//!\name Used by the renderers
		//!@{
		enum class Pipeline { None, Color, Texture, Glyph };

		//!Draws a quad whose four corners are given in design-canvas pixels, clockwise from the top left
		//!\param texture nullptr for a flat color
		void drawQuad(Pipeline pipeline, const NxTexture* texture, const float corners[8], PixelColor color);
		//!Draws a triangle list given in design-canvas pixels, copied to this frame's arena
		void drawMesh(const MeshVertex* vertices, size_t count);
		//!Draws a retained mesh placed at (x, y) with the given stretch, in design-canvas pixels
		void drawMeshInstance(const NxMesh* mesh, float x, float y, float scaleX, float scaleY);

		NxTexture* createTexture(int width, int height, bool glyph);
		//!Queues pixels (RGBA8 or R8 rows, srcStride bytes apart) for upload into a texture
		void uploadTexture(NxTexture* texture, const uint8_t* pixels, int width, int height, int srcStride);
		void retireTexture(NxTexture* texture);

		NxMesh* createMesh(const MeshVertex* vertices, size_t count);
		void retireMesh(NxMesh* mesh);
		//!@}

	private:
		static const int kFrames = 2;               //!<frames in flight
		static const int kSwapchainImages = 3;
		static const uint32_t kCmdBytes = 4 * 1024 * 1024;
		static const uint32_t kVertexBytes = 4 * 1024 * 1024;
		static const uint32_t kStagingBytes = 8 * 1024 * 1024;
		static const uint32_t kMaxDraws = 16384;    //!<keeps a frame inside kCmdBytes
		static const uint32_t kMaxTextures = 4096;

		struct Frame
		{
			dk::UniqueMemBlock cmdMem;
			dk::UniqueMemBlock vertexMem;
			dk::UniqueMemBlock stagingMem;
			dk::Fence fence;
			bool submitted = false;
			uint64_t serial = 0;   //!<which submitted frame this slot last held
		};

		struct Retired
		{
			NxTexture* texture;
			NxMesh* mesh;
			uint64_t serial;       //!<the frame that was being recorded when it was let go of
			Retired* next;
		};

		void bindScreen();
		void updateTargetSize();
		void createShaders();
		void createSwapchain();
		void prepareFrame();
		void presentFrame();
		void releaseRetired(uint64_t completedSerial);
		void retire(NxTexture* texture, NxMesh* mesh);
		void useShader(Pipeline pipeline);
		void bindTexture(const NxTexture* texture);
		void setPlacement(float offsetX, float offsetY, float scaleX, float scaleY);
		void flushUploads();
		NxVertex* allocVertices(uint32_t count, uint32_t& first);

		int screenWidth = 0;
		int screenHeight = 0;
		PixelColor clearColor = { 0, 0, 0, 255 };

		int targetWidth = kTargetWidth;    //!<size of the screen
		int targetHeight = kTargetHeight;
		ViewTransform targetView;
		int renderWidth = kTargetWidth;    //!<part of the swapchain image the frame being recorded uses
		int renderHeight = kTargetHeight;
		ViewTransform renderView;
		uint64_t startTick = 0;

		ImageRenderer* imageRenderer = nullptr;
		GlyphRenderer* glyphRenderer = nullptr;

		dk::UniqueDevice device;
		dk::UniqueQueue queue;
		dk::UniqueCmdBuf cmdbuf;
		dk::UniqueSwapchain swapchain;

		dk::UniqueMemBlock framebufferMem;
		dk::Image framebuffers[kSwapchainImages];
		dk::UniqueMemBlock codeMem;
		dk::Shader vertexShader, colorShader, textureShader, glyphShader;
		dk::UniqueMemBlock descriptorMem;      //!<image descriptor table, then the sampler descriptor, then the placement uniform
		uint32_t samplerOffset = 0;
		uint32_t uniformOffset = 0;

		NxGpuHeap imageHeap;
		NxGpuHeap meshHeap;
		uint16_t freeDescriptors[kMaxTextures];
		uint32_t freeDescriptorCount = 0;
		Mutex retireLock;
		Retired* retired = nullptr;

		Frame frames[kFrames];
		int frame = 0;            //!<slot being recorded
		int imageSlot = 0;        //!<swapchain image being rendered
		bool recording = false;
		uint64_t frameSerial = 0; //!<number of the frame being recorded
		uint32_t vertexUsed = 0;
		uint32_t stagingUsed = 0;
		uint32_t drawCount = 0;
		bool uploadBarrierPending = false;
		bool descriptorsDirty = true;
		Pipeline boundPipeline = Pipeline::None;
		const NxTexture* boundTexture = nullptr;
		bool boundMeshBuffer = false;
		bool placementIdentity = false;
		NxMesh* meshBound = nullptr;
};

//!deko3d ImageRenderer for GuiImage/GuiImageData.
//!\ingroup grp_nx
class NxImageRenderer : public ImageRenderer
{
	public:
		NxImageRenderer(NxVideoDriver * driver);
		void * createTexture(int width, int height) override;
		void loadTextureData(void * texture, const uint8_t * rgba, int width, int height) override;
		bool canReuseTexture(int allocWidth, int allocHeight, int width, int height) const override;
		void destroyTexture(void * texture) override;
		void drawTexture(void * texture, float xpos, float ypos, uint16_t width, uint16_t height, float degrees, float scaleX, float scaleY, uint8_t alpha) override;
		void drawRectangle(float x, float y, float width, float height, PixelColor color) override;
		void drawMesh(const MeshVertex* vertices, size_t count) override;
		void* createMesh(const MeshVertex* vertices, size_t count) override;
		void destroyMesh(void* mesh) override;
		void drawMeshInstance(void* mesh, float x, float y, float scaleX, float scaleY) override;
	private:
		NxVideoDriver * driver;
};

//!deko3d GlyphRenderer for GuiTextRenderer.
//!\ingroup grp_nx
class NxGlyphRenderer : public GlyphRenderer
{
	public:
		NxGlyphRenderer(NxVideoDriver * driver);
		void* createTexture(uint16_t width, uint16_t height) override;
		void loadTextureData(void* texture, FT_Bitmap* bitmap) override;
		void destroyTexture(void* texture) override;
		void drawQuad(void* texture, int16_t screenX, int16_t screenY, uint16_t width, uint16_t height, const PixelColor& color) override;
		void drawQuadF(void* texture, float x, float y, float width, float height, const PixelColor& color) override;
		void drawFeature(int16_t screenX, int16_t screenY, uint16_t width, uint16_t height, const PixelColor& color) override;
	private:
		NxVideoDriver * driver;
};
