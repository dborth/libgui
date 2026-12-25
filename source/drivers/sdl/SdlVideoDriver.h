/****************************************************************************
 * Platform Abstraction Layer (SDL driver)
 * Daryl Borth 2026
 * SdlVideoDriver.h
 ***************************************************************************/
#pragma once
#include <SDL3/SDL.h>
#include "../VideoDriver.h"
#include "../Mutex.h"

//!A texture owned by SdlImageRenderer or SdlGlyphRenderer.
//!\ingroup grp_sdl
struct SdlTexture
{
	SDL_GPUTexture * texture;
	int width;
	int height;
	bool glyph;           //!<single channel (R8) glyph coverage rather than RGBA
};

//!A triangle list kept in GPU memory between frames (ImageRenderer::createMesh()).
//!Vertices are stored as for any draw, positioned in NDC for an instance at the canvas origin
//!at scale 1, so drawing one only needs an offset and a scale.
//!\ingroup grp_sdl
struct SdlMesh
{
	SDL_GPUBuffer * buffer;
	uint32_t count;
};

//!One interleaved vertex of every UI draw: 20 bytes.
//!\ingroup grp_sdl
struct SdlVertex
{
	float x, y;          //!<NDC position
	float u, v;          //!<texture coordinate
	uint8_t r, g, b, a;  //!<straight RGBA color
};

//!SDL3 VideoDriver: SDL_GPU, which runs on Vulkan on SteamOS and every Linux desktop.
//!
//!The UI is drawn at whatever size the window is. The canvas is chosen from the window's shape at
//!startup and then keeps it: a window reshaped later gets bars rather than a stretched picture. The window is borderless fullscreen at the desktop's
//!resolution (under Steam's Game Mode that is the screen's) unless the environment variable
//!LIBGUI_WINDOWED is set, which gives a 1280x720 window. F11 switches between the two.
//!
//!SDL_GPU does not allow copies inside a render pass, so a frame is recorded on the CPU first:
//!the draws go into a vertex array and a list, texture and mesh uploads are queued, and render()
//!sends the uploads and then the whole frame to the GPU in one go. Textures and meshes can be made
//!and freed from any thread. Anything freed is held back until the frame being recorded has been
//!sent, since its draws may still name it.
//!\ingroup grp_sdl
class SdlVideoDriver : public VideoDriver
{
	public:
		SdlVideoDriver();
		~SdlVideoDriver() override;
		void init(int canvasHeight, DisplayAspect aspect) override;
		void shutdown() override;
		void render() override;
		void clearScreen(const PixelColor& color) override;
		int getScreenWidth() const override { return screenWidth; }
		int getScreenHeight() const override { return screenHeight; }
		uint32_t getFrameTimer() override;
		int getRefreshRate() const override { return refreshRate; }
		float getDeltaTime() const override { return 1.0f / (float)refreshRate; }
		ImageRenderer* getImageRenderer() override { return imageRenderer; }
		GlyphRenderer* getGlyphRenderer() override { return glyphRenderer; }

		//!\return the window, for the platform's event handling
		SDL_Window * getWindow() const { return window; }
		//!Switches between borderless fullscreen and a window
		void toggleFullscreen();
		//!Reads the refresh rate of the display the window is on. Called again when that changes
		void updateRefreshRate();
		//!Logs what the video backend ended up with: video and GPU drivers, sizes and refresh rate
		void logInfo() const;
		//!False while the window is minimized or hidden: nothing is drawn or presented then
		bool isForeground() const;

		//!\name Used by the renderers
		//!@{
		enum class Pipeline { None, Color, Texture, Glyph };
		//!Draws a quad whose four corners are given in design-canvas pixels, clockwise from the top left
		//!\param texture nullptr for a flat color
		void drawQuad(Pipeline pipeline, const SdlTexture* texture, const float corners[8], PixelColor color);
		//!Draws a triangle list given in design-canvas pixels
		void drawMesh(const MeshVertex* vertices, size_t count);
		//!Draws a retained mesh placed at (x, y) with the given stretch, in design-canvas pixels
		void drawMeshInstance(const SdlMesh* mesh, float x, float y, float scaleX, float scaleY);
		SdlTexture* createTexture(int width, int height, bool glyph);
		//!Queues pixels (RGBA8 or R8 rows, srcStride bytes apart) for upload into a texture
		void uploadTexture(SdlTexture* texture, const uint8_t* pixels, int width, int height, int srcStride);
		void retireTexture(SdlTexture* texture);
		SdlMesh* createMesh(const MeshVertex* vertices, size_t count);
		void retireMesh(SdlMesh* mesh);
		//!@}
	private:
		static const uint32_t kMaxVertices = 4u * 1024 * 1024;   //!<a frame with more than this loses the rest of its draws

		struct DrawCmd
		{
			Pipeline pipeline;
			const SdlTexture * texture;   //!<nullptr for a flat color
			const SdlMesh * mesh;         //!<nullptr unless this draws a retained mesh
			uint32_t first;               //!<first vertex in the frame's vertex array
			uint32_t count;
			float xf[4];                  //!<offset.xy, scale.xy: see ui_vsh.glsl
		};

		//!A copy waiting for the next render(): pixels in a transfer buffer, bound for a texture or a mesh
		struct Upload
		{
			SdlTexture * texture;         //!<the destination, or nullptr for a mesh
			SdlMesh * mesh;
			SDL_GPUTransferBuffer * source;
			uint32_t width, height;       //!<texture region
			uint32_t bytes;
		};

		struct Retired
		{
			SdlTexture * texture;
			SdlMesh * mesh;
			Retired * next;
		};

		//!Reports a failure to start video to the log and the user, and exits
		[[noreturn]] void fail(const char * what);
		bool createShaders();
		bool createPipelines();
		SDL_GPUShader * makeShader(const uint8_t * code, size_t size, SDL_GPUShaderStage stage, uint32_t samplers, uint32_t uniforms);
		SdlVertex * allocVertices(uint32_t count, uint32_t & first);
		DrawCmd * allocDraw();
		void queueUpload(const Upload & upload);
		void retire(SdlTexture * texture, SdlMesh * mesh);
		void releaseRetired();
		void recordCopies(SDL_GPUCommandBuffer * cmd);
		void drawFrame(SDL_GPUCommandBuffer * cmd, SDL_GPUTexture * target);

		int screenWidth = 0;
		int screenHeight = 0;
		int refreshRate = 60;
		uint64_t nextPresentNs = 0;            //!<earliest time the next frame may go out
		PixelColor clearColor = { 0, 0, 0, 255 };
		uint64_t startTick = 0;
		bool subsystemOpen = false;
		bool claimed = false;
		ImageRenderer* imageRenderer = nullptr;
		GlyphRenderer* glyphRenderer = nullptr;

		SDL_Window * window = nullptr;
		SDL_GPUDevice * device = nullptr;
		SDL_GPUShader * vertexShader = nullptr;
		SDL_GPUShader * colorShader = nullptr;
		SDL_GPUShader * textureShader = nullptr;
		SDL_GPUShader * glyphShader = nullptr;
		SDL_GPUGraphicsPipeline * colorPipeline = nullptr;
		SDL_GPUGraphicsPipeline * texturePipeline = nullptr;
		SDL_GPUGraphicsPipeline * glyphPipeline = nullptr;
		SDL_GPUSampler * sampler = nullptr;

		// The frame being recorded (main thread only)
		SdlVertex * vertices = nullptr;
		uint32_t vertexCount = 0;
		uint32_t vertexCapacity = 0;
		DrawCmd * draws = nullptr;
		uint32_t drawCount = 0;
		uint32_t drawCapacity = 0;
		SDL_GPUBuffer * vertexBuffer = nullptr;               //!<the frame's vertices on the GPU
		SDL_GPUTransferBuffer * vertexTransfer = nullptr;
		uint32_t vertexBufferBytes = 0;

		Mutex queueLock;                                      //!<guards the upload and retire lists, which any thread adds to
		Upload * uploads = nullptr;
		uint32_t uploadCount = 0;
		uint32_t uploadCapacity = 0;
		Retired * retired = nullptr;
		uint32_t frameCount = 0;
};

//!SDL_GPU ImageRenderer for GuiImage/GuiImageData.
//!\ingroup grp_sdl
class SdlImageRenderer : public ImageRenderer
{
	public:
		SdlImageRenderer(SdlVideoDriver * driver);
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
		SdlVideoDriver * driver;
};

//!SDL_GPU GlyphRenderer for GuiTextRenderer.
//!\ingroup grp_sdl
class SdlGlyphRenderer : public GlyphRenderer
{
	public:
		SdlGlyphRenderer(SdlVideoDriver * driver);
		void* createTexture(uint16_t width, uint16_t height) override;
		void loadTextureData(void* texture, FT_Bitmap* bitmap) override;
		void destroyTexture(void* texture) override;
		void drawQuad(void* texture, int16_t screenX, int16_t screenY, uint16_t width, uint16_t height, const PixelColor& color) override;
		void drawQuadF(void* texture, float x, float y, float width, float height, const PixelColor& color) override;
		void drawFeature(int16_t screenX, int16_t screenY, uint16_t width, uint16_t height, const PixelColor& color) override;
	private:
		SdlVideoDriver * driver;
};
