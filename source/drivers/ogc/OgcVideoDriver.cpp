/****************************************************************************
 * Platform Abstraction Layer (OGC driver)
 * Daryl Borth 2026
 * OgcVideoDriver.cpp
 ***************************************************************************/
#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <ogc/machine/processor.h>

#include "OgcVideoDriver.h"
#include "../../libgui/Gui.h"

#define DEFAULT_FIFO_SIZE 256 * 1024
static Mtx GXmodelView2D;

OgcVideoDriver::OgcVideoDriver() { }

OgcVideoDriver::~OgcVideoDriver()
{
	delete imageRenderer;
	delete glyphRenderer;
}

void OgcVideoDriver::init(int canvasHeight, DisplayAspect aspect)
{
	VIDEO_Init();

	#ifdef HW_RVL
	if (CONF_GetAspectRatio() == CONF_ASPECT_16_9 && (*(u32*)(0xCD8005A0) >> 16) == 0xCAFE) // Wii U
	{
	write32(0xd8006a0, 0x30000004), mask32(0xd8006a8, 0, 2);
	}
	#endif

	vmode = VIDEO_GetPreferredMode(nullptr); // get default video mode

	#ifdef HW_RVL
	if (CONF_GetAspectRatio() == CONF_ASPECT_16_9)
		vmode->viWidth = 678;
	else
		vmode->viWidth = 672;

	if((vmode->viTVMode >> 2) == VI_NTSC)
	{
		vmode->viXOrigin = (VI_MAX_WIDTH_NTSC - vmode->viWidth) / 2;
		vmode->viYOrigin = (VI_MAX_HEIGHT_NTSC - vmode->viHeight) / 2;
	}
	else
	{
		vmode->viXOrigin = (VI_MAX_WIDTH_PAL - vmode->viWidth) / 2;
		vmode->viYOrigin = (VI_MAX_HEIGHT_PAL - vmode->viHeight) / 2;
	}
	#endif

	VIDEO_Configure (vmode);

	xfb[0] = (uint32_t *) SYS_AllocateFramebuffer (vmode);
	xfb[1] = (uint32_t *) SYS_AllocateFramebuffer (vmode);
	DCInvalidateRange(xfb[0], VIDEO_GetFrameBufferSize(vmode));
	DCInvalidateRange(xfb[1], VIDEO_GetFrameBufferSize(vmode));
	xfb[0] = (uint32_t *) MEM_K0_TO_K1 (xfb[0]);
	xfb[1] = (uint32_t *) MEM_K0_TO_K1 (xfb[1]);

	VIDEO_ClearFrameBuffer (vmode, xfb[0], COLOR_BLACK);
	VIDEO_ClearFrameBuffer (vmode, xfb[1], COLOR_BLACK);
	VIDEO_SetNextFramebuffer (xfb[0]);

	VIDEO_SetBlack (FALSE);
	VIDEO_Flush ();
	VIDEO_WaitVSync ();
	if (vmode->viTVMode & VI_NON_INTERLACE)
		VIDEO_WaitVSync ();

	// The shape of the TV. The Wii has a setting for it; a GameCube has to be told
	float detected = 4.0f / 3.0f;
	#ifdef HW_RVL
	if (CONF_GetAspectRatio() == CONF_ASPECT_16_9)
		detected = 16.0f / 9.0f;
	#endif
	const float tvAspect = ViewTransform::AspectOf(aspect, detected);

	screenWidth = ViewTransform::CanvasWidth(canvasHeight, tvAspect);
	screenHeight = canvasHeight;
	setView(ViewTransform::Fit(screenWidth, screenHeight, vmode->fbWidth, vmode->efbHeight, tvAspect));

	// Initialize GX
	GXColor background = { 0, 0, 0, 0xff };
	gp_fifo = memalign(32, DEFAULT_FIFO_SIZE);
	memset(gp_fifo, 0, DEFAULT_FIFO_SIZE);
	GX_Init(gp_fifo, DEFAULT_FIFO_SIZE);
	GX_SetCopyClear (background, GX_MAX_Z24);
	GX_SetDispCopyGamma (GX_GM_1_0);
	GX_SetCullMode (GX_CULL_NONE);

	resetVideoMenu();

	imageRenderer = new OgcImageRenderer();
	glyphRenderer = new OgcGlyphRenderer();
}

void OgcVideoDriver::shutdown()
{
	GX_AbortFrame();
	GX_Flush();
	OgcFreeRetiredMeshes(); // the abort left the GPU idle

	VIDEO_SetBlack(TRUE);
	VIDEO_Flush();
}

void OgcVideoDriver::render()
{
	whichfb ^= 1; // flip framebuffer
	GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
	GX_SetColorUpdate(GX_TRUE);
	GX_CopyDisp(xfb[whichfb],GX_TRUE);
	GX_DrawDone();
	OgcFreeRetiredMeshes();
	VIDEO_SetNextFramebuffer(xfb[whichfb]);
	VIDEO_Flush();
	VIDEO_WaitForFlush();
	++frameTimer;
}

void OgcVideoDriver::clearScreen(const PixelColor& color)
{
    GXColor background = { color.r, color.g, color.b, color.a };
    GX_SetCopyClear(background, GX_MAX_Z24);
}

void OgcVideoDriver::resetVideoMenu()
{
	Mtx44 p;
	float yscale;
	uint32_t xfbHeight;

	// clears the bg to color and clears the z buffer
	GXColor background = {0, 0, 0, 255};
	GX_SetCopyClear (background, GX_MAX_Z24);

	yscale = GX_GetYScaleFactor(vmode->efbHeight,vmode->xfbHeight);
	xfbHeight = GX_SetDispCopyYScale(yscale);
	GX_SetScissor(0,0,vmode->fbWidth,vmode->efbHeight);
	GX_SetDispCopySrc(0,0,vmode->fbWidth,vmode->efbHeight);
	GX_SetDispCopyDst(vmode->fbWidth,xfbHeight);
	GX_SetCopyFilter(vmode->aa,vmode->sample_pattern,GX_TRUE,vmode->vfilter);
	GX_SetFieldMode(vmode->field_rendering,((vmode->viHeight==2*vmode->xfbHeight)?GX_ENABLE:GX_DISABLE));

	if (vmode->aa)
		GX_SetPixelFmt(GX_PF_RGB565_Z16, GX_ZC_LINEAR);
	else
		GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

	// setup the vertex descriptor
	// tells the flipper to expect direct data
	GX_ClearVtxDesc();
	GX_InvVtxCache ();
	GX_InvalidateTexAll();

	GX_SetVtxDesc(GX_VA_TEX0, GX_NONE);
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxDesc (GX_VA_CLR0, GX_DIRECT);

	GX_SetVtxAttrFmt (GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxAttrFmt (GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_SetZMode (GX_FALSE, GX_LEQUAL, GX_TRUE);

	GX_SetNumChans(1);
	GX_SetNumTexGens(1);
	GX_SetTevOp (GX_TEVSTAGE0, GX_PASSCLR);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);

	guMtxIdentity(GXmodelView2D);
	guMtxTransApply (GXmodelView2D, GXmodelView2D, 0.0F, 0.0F, -50.0F);
	GX_LoadPosMtxImm(GXmodelView2D,GX_PNMTX0);

	guOrtho(p,0,screenHeight,0,screenWidth,0,300);
	GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);

	// The canvas's place in the frame buffer. It may overhang by a pixel at the sides
	GX_SetViewport(view.x,view.y,view.width,view.height,0,1);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetAlphaUpdate(GX_TRUE);
}

void* OgcImageRenderer::createTexture(int width, int height)
{
	int padWidth = width + (4 - width % 4) % 4;
	int padHeight = height + (4 - height % 4) % 4;
	int len = (padWidth * padHeight) * 4;
	if (len % 32) len += (32 - len % 32);
	return memalign(32, len);
}

void OgcImageRenderer::loadTextureData(void* texture, const uint8_t* rgba, int width, int height)
{
	if(!texture || !rgba) return;
	uint8_t* dst = (uint8_t*)texture;
	int padWidth = width + (4 - width % 4) % 4;
	int padHeight = height + (4 - height % 4) % 4;

	for (int y = 0; y < padHeight; y++) {
		for (int x = 0; x < padWidth; x++) {
			uint32_t offset = ((((y >> 2) * (padWidth >> 2) + (x >> 2)) << 5) + ((y & 3) << 2) + (x & 3)) << 1;
			if (y >= height || x >= width) {
				dst[offset] = 0; dst[offset+1] = 255; dst[offset+32] = 255; dst[offset+33] = 255;
			} else {
				const uint8_t* src = rgba + (y * width + x) * 4;
				dst[offset]   = src[3]; // A
				dst[offset+1] = src[0]; // R
				dst[offset+32] = src[1]; // G
				dst[offset+33] = src[2]; // B
			}
		}
	}

	int len = (padWidth * padHeight) * 4;
	if (len % 32) len += (32 - len % 32);
	DCFlushRange(dst, len);
}

void OgcImageRenderer::destroyTexture(void * texture)
{
	if(texture)
		free(texture);
}

void OgcImageRenderer::drawTexture(void * texture, float xpos, float ypos, uint16_t width, uint16_t height, float degrees, float scaleX, float scaleY, uint8_t alpha)
{
	if(!texture)
		return;

	GXTexObj texObj;

	GX_InitTexObj(&texObj, texture, width, height, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_LoadTexObj(&texObj, GX_TEXMAP0);
	GX_InvalidateTexAll();

	GX_SetTevOp (GX_TEVSTAGE0, GX_MODULATE);
	GX_SetVtxDesc (GX_VA_TEX0, GX_DIRECT);

	Mtx m,m1,m2, mv;
	width  >>= 1;
	height >>= 1;

	guMtxScale(m1, scaleX, scaleY, 1.0);
	guVector axis = (guVector) {0 , 0, 1 };
	guMtxRotAxisDeg (m2, &axis, degrees);
	guMtxConcat(m2,m1,m);

	guMtxTransApply(m,m, xpos+width,ypos+height,0);
	guMtxConcat (GXmodelView2D, m, mv);
	GX_LoadPosMtxImm (mv, GX_PNMTX0);

	GX_Begin(GX_QUADS, GX_VTXFMT0,4);
	GX_Position3f32(-width, -height,  0);
	GX_Color4u8(0xFF,0xFF,0xFF,alpha);
	GX_TexCoord2f32(0, 0);

	GX_Position3f32(width, -height,  0);
	GX_Color4u8(0xFF,0xFF,0xFF,alpha);
	GX_TexCoord2f32(1, 0);

	GX_Position3f32(width, height,  0);
	GX_Color4u8(0xFF,0xFF,0xFF,alpha);
	GX_TexCoord2f32(1, 1);

	GX_Position3f32(-width, height,  0);
	GX_Color4u8(0xFF,0xFF,0xFF,alpha);
	GX_TexCoord2f32(0, 1);
	GX_End();
	GX_LoadPosMtxImm (GXmodelView2D, GX_PNMTX0);

	GX_SetTevOp (GX_TEVSTAGE0, GX_PASSCLR);
	GX_SetVtxDesc (GX_VA_TEX0, GX_NONE);
}

void OgcImageRenderer::drawRectangle(float x, float y, float width, float height, PixelColor color)
{
	long n = 4;
	float x2 = x+width;
	float y2 = y+height;
	guVector v[] = {{x,y,0.0f}, {x2,y,0.0f}, {x2,y2,0.0f}, {x,y2,0.0f}, {x,y,0.0f}};

	GX_Begin(GX_TRIANGLEFAN, GX_VTXFMT0, n);
	for(long i=0; i<n; ++i)
	{
		GX_Position3f32(v[i].x, v[i].y,  v[i].z);
		GX_Color4u8(color.r, color.g, color.b, color.a);
	}
	GX_End();
}

void OgcImageRenderer::drawMesh(const MeshVertex* vertices, size_t count)
{
	// Same GX state as drawRectangle(): TEV pass-through of the per-vertex color,
	// no texture coordinates, culling off. A GX_Begin() takes at most 65535
	// vertices, which is also a multiple of 3, so a long list splits cleanly.
	if(!vertices)
		return;
	count -= count % 3;

	while(count > 0)
	{
		const uint16_t n = (uint16_t)(count > 65535 ? 65535 : count);

		GX_Begin(GX_TRIANGLES, GX_VTXFMT0, n);
		for(uint16_t i = 0; i < n; ++i)
		{
			const MeshVertex& v = vertices[i];
			GX_Position3f32(v.x, v.y, 0.0f);
			GX_Color4u8(v.c.r, v.c.g, v.c.b, v.c.a);
		}
		GX_End();

		vertices += n;
		count -= n;
	}
}

// A mesh kept as a GX display list: the GX_Begin()/vertex/GX_End() commands recorded once, then
// replayed by the GPU reading them straight from memory, so drawing one costs the CPU a matrix
// load and a call command instead of 16 bytes through the FIFO for every vertex.
struct OgcMesh
{
	void * list;
	u32 size;
	OgcMesh * next; //!< Link in the retired list
};

static OgcMesh * retiredMeshes = nullptr;

void * OgcImageRenderer::createMesh(const MeshVertex* vertices, size_t count)
{
	if(!vertices)
		return nullptr;
	count -= count % 3;
	if(count == 0)
		return nullptr;

	// Each GX_Begin() is a 3-byte command followed by 16 bytes per vertex (3 floats and RGBA8).
	// A display list must start on a 32-byte boundary and be a multiple of 32 bytes long; the
	// extra 32 is room for the padding GX_EndDispList() adds.
	const size_t begins = (count + 65534) / 65535;
	const size_t bytes = (begins * 3 + count * 16 + 63) & ~(size_t)31;

	void * list = memalign(32, bytes);
	if(!list)
		return nullptr;

	// Recorded from the current GX state, which is the menu's: the same vertex description and
	// format drawMesh() relies on. Not tied to the matrix; that is loaded per draw.
	DCInvalidateRange(list, bytes);
	GX_BeginDispList(list, bytes);
	const MeshVertex * v = vertices;
	size_t left = count;
	while(left > 0)
	{
		const uint16_t n = (uint16_t)(left > 65535 ? 65535 : left);

		GX_Begin(GX_TRIANGLES, GX_VTXFMT0, n);
		for(uint16_t i = 0; i < n; ++i)
		{
			GX_Position3f32(v[i].x, v[i].y, 0.0f);
			GX_Color4u8(v[i].c.r, v[i].c.g, v[i].c.b, v[i].c.a);
		}
		GX_End();

		v += n;
		left -= n;
	}
	const u32 used = GX_EndDispList();
	if(used == 0) // didn't fit
	{
		free(list);
		return nullptr;
	}
	DCFlushRange(list, used);

	OgcMesh * m = (OgcMesh *)malloc(sizeof(OgcMesh));
	if(!m)
	{
		free(list);
		return nullptr;
	}
	m->list = list;
	m->size = used;
	m->next = nullptr;
	return m;
}

void OgcImageRenderer::destroyMesh(void * mesh)
{
	OgcMesh * m = (OgcMesh *)mesh;
	if(!m)
		return;

	// The GPU may not have read the list yet; OgcFreeRetiredMeshes() frees it once it has
	u32 level;
	_CPU_ISR_Disable(level);
	m->next = retiredMeshes;
	retiredMeshes = m;
	_CPU_ISR_Restore(level);
}

void OgcFreeRetiredMeshes()
{
	u32 level;
	_CPU_ISR_Disable(level);
	OgcMesh * m = retiredMeshes;
	retiredMeshes = nullptr;
	_CPU_ISR_Restore(level);

	while(m)
	{
		OgcMesh * next = m->next;
		free(m->list);
		free(m);
		m = next;
	}
}

void OgcImageRenderer::drawMeshInstance(void * mesh, float x, float y, float scaleX, float scaleY)
{
	const OgcMesh * m = (const OgcMesh *)mesh;
	if(!m)
		return;

	// Place the mesh with the position matrix, the way drawTexture() places a quad, instead of
	// transforming every vertex on the CPU
	Mtx t, mv;
	guMtxScale(t, scaleX, scaleY, 1.0f);
	guMtxTransApply(t, t, x, y, 0.0f);
	guMtxConcat(GXmodelView2D, t, mv);
	GX_LoadPosMtxImm(mv, GX_PNMTX0);
	GX_CallDispList(m->list, m->size);
	GX_LoadPosMtxImm(GXmodelView2D, GX_PNMTX0);
}
