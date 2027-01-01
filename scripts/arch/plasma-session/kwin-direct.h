/* Takes KWin's picture from graphics memory, so that KWin doesn't have to copy it out and wait.
 * Included by kaos-kwin-capture.c; without a usable driver the stream uses normal memory as before.
 */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>

#define SETTLE_MS 60
#define MAX_MODIFIERS ((int)G_N_ELEMENTS(modifiers))
#define FOURCC(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)

struct picture { EGLImageKHR image; GLuint tex, fbo; };

static EGLDisplay egl;
static GLuint pbo;
static size_t pbo_size;
static GLsync fence;
static struct out_buf *read_to;
static gboolean reading_again;
static guint settle_timer;
static gint64 read_start_us;

static PFNEGLCREATEIMAGEKHRPROC create_image;
static PFNEGLDESTROYIMAGEKHRPROC destroy_image;
static PFNGLEGLIMAGETARGETTEXTURE2DOESPROC image_to_texture;

static void direct_init(void) {
    static const EGLint cfg_attr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE};
    EGLint ctx_attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE, EGL_NONE, EGL_NONE};
    EGLuint64KHR found[64];
    EGLBoolean external[64];
    EGLConfig cfg;
    EGLContext ctx;
    EGLint n = 0;
    if (getenv("KAOS_NO_DIRECT")) return;
    egl = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if (egl == EGL_NO_DISPLAY || !eglInitialize(egl, NULL, NULL)) goto no;
    const char *ext = eglQueryString(egl, EGL_EXTENSIONS);
    if (!strstr(ext, "EGL_EXT_image_dma_buf_import_modifiers") || !strstr(ext, "EGL_KHR_surfaceless_context")) goto no;
    // KWin's drawing has to be done first, and the kernel can't tell when it is
    if (strstr(ext, "EGL_IMG_context_priority")) {
        ctx_attr[2] = EGL_CONTEXT_PRIORITY_LEVEL_IMG;
        ctx_attr[3] = EGL_CONTEXT_PRIORITY_LOW_IMG;
    }
    if (!eglBindAPI(EGL_OPENGL_ES_API) || !eglChooseConfig(egl, cfg_attr, &cfg, 1, &n) || n < 1) goto no;
    if ((ctx = eglCreateContext(egl, cfg, EGL_NO_CONTEXT, ctx_attr)) == EGL_NO_CONTEXT) goto no;
    if (!eglMakeCurrent(egl, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) goto no;
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    if (!renderer || strstr(renderer, "llvmpipe") || strstr(renderer, "softpipe")) goto no;
    create_image = (PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
    destroy_image = (PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
    image_to_texture = (PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    PFNEGLQUERYDMABUFMODIFIERSEXTPROC query =
        (PFNEGLQUERYDMABUFMODIFIERSEXTPROC)eglGetProcAddress("eglQueryDmaBufModifiersEXT");
    if (!create_image || !destroy_image || !image_to_texture || !query) goto no;
    if (!query(egl, FOURCC('X', 'R', '2', '4'), 64, found, external, &n)) goto no;
    for (int i = 0; i < n && n_modifiers < MAX_MODIFIERS; i++)
        if (!external[i]) modifiers[n_modifiers++] = found[i];
    LOG("Direct pictures through %s, %d layouts", renderer, n_modifiers);
    return;
no:
    LOG("No direct pictures (EGL error 0x%x), using normal memory", eglGetError());
}

static struct picture *import_picture(struct pw_buffer *b) {
    static const EGLint plane[4][5] = {
        {EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE0_PITCH_EXT,
         EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT},
        {EGL_DMA_BUF_PLANE1_FD_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT,
         EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT},
        {EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE2_OFFSET_EXT, EGL_DMA_BUF_PLANE2_PITCH_EXT,
         EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT},
        {EGL_DMA_BUF_PLANE3_FD_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT, EGL_DMA_BUF_PLANE3_PITCH_EXT,
         EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT},
    };
    const uint32_t fourcc = fmt.format == SPA_VIDEO_FORMAT_BGRx ? FOURCC('X', 'R', '2', '4')
                          : fmt.format == SPA_VIDEO_FORMAT_BGRA ? FOURCC('A', 'R', '2', '4')
                          : fmt.format == SPA_VIDEO_FORMAT_RGBx ? FOURCC('X', 'B', '2', '4') : FOURCC('A', 'B', '2', '4');
    EGLint a[64] = {EGL_WIDTH, fmt.size.width, EGL_HEIGHT, fmt.size.height, EGL_LINUX_DRM_FOURCC_EXT, fourcc};
    int n = 6;
    for (uint32_t p = 0; p < b->buffer->n_datas && p < 4; p++) {
        const struct spa_data *d = &b->buffer->datas[p];
        const EGLint v[5] = {d->fd, d->chunk->offset, d->chunk->stride,
                             (EGLint)(fmt.modifier & 0xffffffff), (EGLint)(fmt.modifier >> 32)};
        for (int i = 0; i < 5; i++) {
            a[n++] = plane[p][i];
            a[n++] = v[i];
        }
    }
    a[n] = EGL_NONE;
    EGLImageKHR image = create_image(egl, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, a);
    if (image == EGL_NO_IMAGE_KHR) return NULL;
    struct picture *pic = g_new0(struct picture, 1);
    pic->image = image;
    glGenTextures(1, &pic->tex);
    glBindTexture(GL_TEXTURE_2D, pic->tex);
    image_to_texture(GL_TEXTURE_2D, image);
    glGenFramebuffers(1, &pic->fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, pic->fbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pic->tex, 0);
    b->user_data = pic;
    return pic;
}

static void free_picture(struct pw_buffer *b) {
    struct picture *pic = b->user_data;
    if (!pic) return;
    glDeleteFramebuffers(1, &pic->fbo);
    glDeleteTextures(1, &pic->tex);
    destroy_image(egl, pic->image);
    g_free(pic);
    b->user_data = NULL;
}

static gboolean on_read_poll(gpointer data);

static void start_read(struct pw_buffer *b, struct out_buf *to, gboolean again) {
    const size_t size = (size_t)fmt.size.width * 4 * fmt.size.height;
    struct picture *pic = b->user_data ? b->user_data : import_picture(b);
    if (pic) glBindFramebuffer(GL_READ_FRAMEBUFFER, pic->fbo);
    if (!pic || glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || !size_out_buf(to, size)) {
        LOG("Can't read KWin's picture directly (EGL 0x%x, GL 0x%x), using normal memory", eglGetError(), glGetError());
        pw_stream_queue_buffer(stream, b);
        n_modifiers = 0;
        offer_formats();
        return;
    }
    if (!pbo) glGenBuffers(1, &pbo);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo);
    if (pbo_size != size) glBufferData(GL_PIXEL_PACK_BUFFER, size, NULL, GL_STREAM_READ);
    pbo_size = size;
    glReadPixels(0, 0, fmt.size.width, fmt.size.height, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
    reading = b;
    read_to = to;
    reading_again = again;
    read_start_us = g_get_monotonic_time();
    g_timeout_add(1, on_read_poll, NULL);
}

static void stop_settling(void) {
    if (settle_timer) g_source_remove(settle_timer);
    settle_timer = 0;
    if (settling) pw_stream_queue_buffer(stream, settling);
    settling = NULL;
}

// A picture read a moment too early would otherwise stay on the screen
static gboolean on_settled(gpointer data) {
    struct out_buf *b = !out[0].inflight ? &out[0] : !out[1].inflight ? &out[1] : NULL;
    if (!b || reading) return G_SOURCE_CONTINUE;
    struct pw_buffer *again = settling;
    settling = NULL;
    settle_timer = 0;
    if (again) start_read(again, b, TRUE);
    return G_SOURCE_REMOVE;
}

static gboolean on_read_poll(gpointer data) {
    if (!reading) return G_SOURCE_REMOVE;
    GLenum r = glClientWaitSync(fence, 0, 0);
    if (r == GL_TIMEOUT_EXPIRED) return G_SOURCE_CONTINUE;
    gint64 t0 = g_get_monotonic_time();
    glDeleteSync(fence);
    fence = NULL;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo);
    const void *px = r == GL_WAIT_FAILED ? NULL : glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, pbo_size, GL_MAP_READ_BIT);
    if (!px) {
        quit("The graphics driver lost the picture");
        return G_SOURCE_REMOVE;
    }
    memcpy(read_to->data, px, pbo_size);
    glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    if (!reading_again) {
        read_us += t0 - read_start_us;
        copy_us += g_get_monotonic_time() - t0;
        n_frames++;
    }
    send_buf(read_to);
    struct pw_buffer *b = reading;
    reading = NULL;
    if (held || reading_again) {
        pw_stream_queue_buffer(stream, b);
    } else {
        settling = b;
        settle_timer = g_timeout_add(SETTLE_MS, on_settled, NULL);
    }
    flush_held();
    return G_SOURCE_REMOVE;
}

static void forget_buffer(struct pw_buffer *b) {
    if (settling == b) settling = NULL;
    if (reading == b) {
        glFinish();
        glDeleteSync(fence);
        fence = NULL;
        reading = NULL;
    }
    free_picture(b);
}
