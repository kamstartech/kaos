/*
 * Can libhybris draw off-screen on the Adreno GPU beside Android?
 * Build and run inside a distro:
 *   gcc -O2 -o kaos-hybris-egl-test kaos-hybris-egl-test.c -ldl
 *   EGL_PLATFORM=null HYBRIS_USE_VENDOR_NAMESPACE=1 \
 *     LD_LIBRARY_PATH=/usr/lib/hybris ./kaos-hybris-egl-test [frames]
 * Needs Android's /dev/__properties__: without it libhybris loads the wrong
 * gralloc and the driver fails with 0x3003, or crashes in strstr(0x50d63).
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define W 1080
#define H 2340

typedef void *ptr;
static ptr egl, gles;
static int failures;

static ptr sym(ptr lib, const char *name)
{
	ptr p = dlsym(lib, name);

	if (!p) {
		printf("FAIL  missing symbol %s\n", name);
		exit(2);
	}
	return p;
}
#define E(ret, name, args) ret (*name) args = sym(egl, #name)
#define G(ret, name, args) ret (*name) args = sym(gles, #name)

static int check(int ok, const char *what, unsigned err)
{
	if (ok)
		printf("PASS  %s\n", what);
	else
		printf("FAIL  %s (error 0x%x)\n", what, err);
	failures += !ok;
	return ok;
}

static double now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static int count_fds(void)
{
	DIR *d = opendir("/proc/self/fd");
	int n = 0;

	while (d && readdir(d))
		n++;
	if (d)
		closedir(d);
	return n;
}

static long rss_kb(void)
{
	long pages = 0;
	FILE *f = fopen("/proc/self/statm", "r");

	if (f) {
		if (fscanf(f, "%*d %ld", &pages) != 1)
			pages = 0;
		fclose(f);
	}
	return pages * (sysconf(_SC_PAGESIZE) / 1024);
}

/* The shader writes red = x, green = y and blue = the frame's own shade. */
static int bad_pixels(const uint8_t *px, int shade)
{
	int bad = 0;

	for (int y = 0; y < H; y += 13)
		for (int x = 0; x < W; x += 7) {
			const uint8_t *p = px + 4 * (y * W + x);
			int r = (int)(255.0 * (x + 0.5) / W + 0.5), g = (int)(255.0 * (y + 0.5) / H + 0.5);

			bad += abs(p[0] - r) > 2 || abs(p[1] - g) > 2 || abs(p[2] - shade) > 2 || p[3] != 255;
		}
	return bad;
}

int main(int argc, char **argv)
{
	int frames = argc > 1 ? atoi(argv[1]) : 300;

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("uid %d, EGL_PLATFORM=%s\n", (int)getuid(), getenv("EGL_PLATFORM"));
	egl = dlopen("/usr/lib/hybris/libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
	if (!check(egl != NULL, "load libhybris EGL", 0))
		return printf("%s\n", dlerror()), 2;
	gles = dlopen("/usr/lib/hybris/libGLESv2.so.2", RTLD_NOW | RTLD_GLOBAL);
	if (!check(gles != NULL, "load libhybris GLESv2", 0))
		return printf("%s\n", dlerror()), 2;

	E(ptr, eglGetDisplay, (ptr));
	E(unsigned, eglInitialize, (ptr, int *, int *));
	E(int, eglGetError, (void));
	E(const char *, eglQueryString, (ptr, int));
	E(unsigned, eglChooseConfig, (ptr, const int *, ptr *, int, int *));
	E(unsigned, eglBindAPI, (unsigned));
	E(ptr, eglCreateContext, (ptr, ptr, ptr, const int *));
	E(unsigned, eglMakeCurrent, (ptr, ptr, ptr, ptr));
	E(ptr, eglCreatePbufferSurface, (ptr, ptr, const int *));
	int major = 0, minor = 0, n = 0;
	ptr dpy = eglGetDisplay(NULL), cfg = NULL;

	if (!check(dpy != NULL, "get display", eglGetError()) ||
	    !check(eglInitialize(dpy, &major, &minor), "initialise EGL", eglGetError()))
		return 1;
	const char *ext = eglQueryString(dpy, 0x3055);

	printf("      EGL %d.%d, %s\n", major, minor, eglQueryString(dpy, 0x3053));
	const char *want[] = { "EGL_KHR_surfaceless_context", "EGL_ANDROID_image_native_buffer",
			       "EGL_EXT_image_dma_buf_import", "EGL_ANDROID_native_fence_sync",
			       "EGL_WL_bind_wayland_display" };

	for (int i = 0; i < 5; i++)
		printf("      %-34s %s\n", want[i], ext && strstr(ext, want[i]) ? "yes" : "no");

	/* pbuffer, GLES2, RGBA8888 */
	const int cattr[] = { 0x3033, 1, 0x3040, 4, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3038 };
	const int ctxattr[] = { 0x3098, 2, 0x3038 }, pbattr[] = { 0x3057, 16, 0x3056, 16, 0x3038 };

	eglBindAPI(0x30A0);
	if (!check(eglChooseConfig(dpy, cattr, &cfg, 1, &n) && n > 0, "choose config", eglGetError()))
		return 1;
	ptr ctx = eglCreateContext(dpy, cfg, NULL, ctxattr);

	if (!check(ctx != NULL, "create context", eglGetError()))
		return 1;
	int bare = eglMakeCurrent(dpy, NULL, NULL, ctx);

	printf("      works with no surface at all: %s\n", bare ? "yes" : "no");
	if (!bare) {
		ptr pb = eglCreatePbufferSurface(dpy, cfg, pbattr);

		if (!check(pb && eglMakeCurrent(dpy, pb, pb, ctx), "use a small dummy surface", eglGetError()))
			return 1;
	}

	G(const uint8_t *, glGetString, (unsigned));
	G(unsigned, glGetError, (void));
	G(void, glGenTextures, (int, unsigned *));
	G(void, glDeleteTextures, (int, const unsigned *));
	G(void, glBindTexture, (unsigned, unsigned));
	G(void, glTexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *));
	G(void, glGenFramebuffers, (int, unsigned *));
	G(void, glDeleteFramebuffers, (int, const unsigned *));
	G(void, glBindFramebuffer, (unsigned, unsigned));
	G(void, glFramebufferTexture2D, (unsigned, unsigned, unsigned, unsigned, int));
	G(unsigned, glCheckFramebufferStatus, (unsigned));
	G(void, glViewport, (int, int, int, int));
	G(unsigned, glCreateShader, (unsigned));
	G(void, glShaderSource, (unsigned, int, const char *const *, const int *));
	G(void, glCompileShader, (unsigned));
	G(unsigned, glCreateProgram, (void));
	G(void, glAttachShader, (unsigned, unsigned));
	G(void, glBindAttribLocation, (unsigned, unsigned, const char *));
	G(void, glLinkProgram, (unsigned));
	G(void, glGetProgramiv, (unsigned, unsigned, int *));
	G(void, glUseProgram, (unsigned));
	G(int, glGetUniformLocation, (unsigned, const char *));
	G(void, glUniform1f, (int, float));
	G(void, glVertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *));
	G(void, glEnableVertexAttribArray, (unsigned));
	G(void, glDrawArrays, (unsigned, int, int));
	G(void, glReadPixels, (int, int, int, int, unsigned, unsigned, void *));

	const char *gpu = (const char *)glGetString(0x1F01);

	printf("      GPU: %s, %s\n", gpu, glGetString(0x1F02));
	check(gpu && strstr(gpu, "Adreno"), "driver is the real Adreno one", 0);

	const char *vs = "attribute vec2 p;varying highp vec2 v;void main(){v=p*0.5+0.5;gl_Position=vec4(p,0.0,1.0);}";
	const char *fs = "varying highp vec2 v;uniform highp float b;void main(){gl_FragColor=vec4(v,b,1.0);}";
	unsigned prog = glCreateProgram(), v = glCreateShader(0x8B31), f = glCreateShader(0x8B30);
	int linked = 0;

	glShaderSource(v, 1, &vs, NULL);
	glCompileShader(v);
	glShaderSource(f, 1, &fs, NULL);
	glCompileShader(f);
	glAttachShader(prog, v);
	glAttachShader(prog, f);
	glBindAttribLocation(prog, 0, "p");
	glLinkProgram(prog);
	glGetProgramiv(prog, 0x8B82, &linked);
	if (!check(linked, "compile shaders", glGetError()))
		return 1;
	glUseProgram(prog);
	int shade_loc = glGetUniformLocation(prog, "b");
	static const float quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };

	glVertexAttribPointer(0, 2, 0x1406, 0, 0, quad);
	glEnableVertexAttribArray(0);
	glViewport(0, 0, W, H);

	uint8_t *px = malloc(4 * W * H);
	int bad = 0, incomplete = 0, fd0 = 0;
	long rss0 = 0;
	double start = 0;

	/* A new target per frame, so a leak like the Mesa one would show. */
	for (int i = 0; i <= frames; i++) {
		unsigned tex, fbo;
		int shade = i % 256;

		glGenTextures(1, &tex);
		glBindTexture(0x0DE1, tex);
		glTexImage2D(0x0DE1, 0, 0x1908, W, H, 0, 0x1908, 0x1401, NULL);
		glGenFramebuffers(1, &fbo);
		glBindFramebuffer(0x8D40, fbo);
		glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, tex, 0);
		incomplete += glCheckFramebufferStatus(0x8D40) != 0x8CD5;
		glUniform1f(shade_loc, shade / 255.0f);
		glDrawArrays(5, 0, 4);
		memset(px, 0x5a, 4 * W * H);
		glReadPixels(0, 0, W, H, 0x1908, 0x1401, px);
		bad += bad_pixels(px, shade) != 0;
		glBindFramebuffer(0x8D40, 0);
		glDeleteFramebuffers(1, &fbo);
		glDeleteTextures(1, &tex);
		if (i == 0) {
			check(!incomplete && !bad, "draw 1080x2340 off-screen and read it back", glGetError());
			if (failures)
				return 1;
		}
		if (i == 20 || (i == 0 && frames < 20)) {
			fd0 = count_fds();
			rss0 = rss_kb();
			start = now_ms();
		}
	}
	double per = (now_ms() - start) / (frames > 20 ? frames - 20 : 1);
	int fd1 = count_fds();
	long rss1 = rss_kb();

	check(!bad && !incomplete, "every frame is correct", glGetError());
	check(fd1 - fd0 <= 2, "no open files leaked", fd1 - fd0);
	check(rss1 - rss0 < 20000, "no memory leaked", rss1 - rss0);
	printf("      %d frames, %.1f ms each with read-back and checks, files %d -> %d, memory %ld -> %ld kB\n",
	       frames, per, fd0, fd1, rss0, rss1);
	printf("\n%s: %d failure(s)\n", failures ? "FAILED" : "ALL PASSED", failures);
	fflush(stdout);
	_exit(failures ? 1 : 0);
}
