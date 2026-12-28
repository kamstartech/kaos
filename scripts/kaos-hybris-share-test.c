/*
 * Can one program draw on the GPU and hand the picture to another without a
 * copy, as Wayland apps and phoc must? Uses libhybris's own sharing calls.
 * Build inside a distro:
 *   gcc -O2 -o kaos-hybris-share-test kaos-hybris-share-test.c \
 *     -L/usr/lib/hybris -l:libEGL.so.1 -l:libGLESv2.so.2 -l:libhybris-eglplatformcommon.so.1
 * Run with the environment described in kaos-hybris-egl-test.c:
 *   kaos-hybris-share-test app|compositor [frames]    (who allocates the memory)
 * Also needs LD_PRELOAD=kaos-tls-padding.so, and libui_compat_layer.so hidden so
 * that libhybris uses gralloc1 directly instead of Android's allocator service.
 */
#define _GNU_SOURCE
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define W 1080
#define H 2340
#define SLOTS 3
#define RENEW 20		/* frames before all buffers are replaced */
#define MAX_FDS 8
#define MAX_INTS 128
#define NATIVE_BUFFER 0x3140	/* EGL_NATIVE_BUFFER_ANDROID */
#define USAGE 0x300		/* GPU draw and GPU sample */
#define RGBA8888 1

EGLBoolean eglplatformcommon_eglHybrisCreateNativeBuffer(EGLint, EGLint, EGLint, EGLint, EGLint *, EGLClientBuffer *);
EGLBoolean eglplatformcommon_eglHybrisCreateRemoteBuffer(EGLint, EGLint, EGLint, EGLint, EGLint, int, int *, int, int *, EGLClientBuffer *);
EGLBoolean eglplatformcommon_eglHybrisReleaseNativeBuffer(EGLClientBuffer);
void eglplatformcommon_eglHybrisGetNativeBufferInfo(EGLClientBuffer, int *, int *);
void eglplatformcommon_eglHybrisSerializeNativeBuffer(EGLClientBuffer, int *, int *);

struct msg { int slot, shade, stride, n_ints, n_fds, ints[MAX_INTS]; };
struct slot { EGLClientBuffer buf; EGLImageKHR image; GLuint tex, fbo; };

static const char *me;
static EGLDisplay dpy;
static struct slot slots[SLOTS];
static PFNEGLCREATEIMAGEKHRPROC create_image;
static PFNEGLDESTROYIMAGEKHRPROC destroy_image;
static PFNGLEGLIMAGETARGETTEXTURE2DOESPROC image_texture;

static void need(int ok, const char *what)
{
	if (ok)
		return;
	printf("FAIL  %s: %s (EGL 0x%x, GL 0x%x)\n", me, what, eglGetError(), glGetError());
	_exit(1);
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

static void send_msg(int sock, struct msg *m, int *fds)
{
	char ctl[CMSG_SPACE(sizeof(int) * MAX_FDS)] = { 0 };
	struct iovec io = { m, sizeof(*m) };
	struct msghdr h = { .msg_iov = &io, .msg_iovlen = 1 };

	if (m->n_fds) {
		h.msg_control = ctl;
		h.msg_controllen = CMSG_SPACE(sizeof(int) * m->n_fds);
		struct cmsghdr *c = CMSG_FIRSTHDR(&h);

		c->cmsg_level = SOL_SOCKET;
		c->cmsg_type = SCM_RIGHTS;
		c->cmsg_len = CMSG_LEN(sizeof(int) * m->n_fds);
		memcpy(CMSG_DATA(c), fds, sizeof(int) * m->n_fds);
	}
	need(sendmsg(sock, &h, MSG_NOSIGNAL) == sizeof(*m), "send to the other program");
}

static void recv_msg(int sock, struct msg *m, int *fds)
{
	char ctl[CMSG_SPACE(sizeof(int) * MAX_FDS)];
	struct iovec io = { m, sizeof(*m) };
	struct msghdr h = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = ctl, .msg_controllen = sizeof(ctl) };

	need(recvmsg(sock, &h, MSG_CMSG_CLOEXEC) == sizeof(*m), "the other program stopped");
	struct cmsghdr *c = CMSG_FIRSTHDR(&h);

	if (c && fds)
		memcpy(fds, CMSG_DATA(c), c->cmsg_len - CMSG_LEN(0));
}

static void init_gpu(void)
{
	const EGLint cattr[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
				 EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
	const EGLint xattr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
	EGLConfig cfg;
	EGLint n;

	dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	need(eglInitialize(dpy, NULL, NULL), "start EGL");
	eglBindAPI(EGL_OPENGL_ES_API);
	need(eglChooseConfig(dpy, cattr, &cfg, 1, &n) && n, "choose config");
	EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, xattr);

	need(ctx && eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx), "create context");
	create_image = (void *)eglGetProcAddress("eglCreateImageKHR");
	destroy_image = (void *)eglGetProcAddress("eglDestroyImageKHR");
	image_texture = (void *)eglGetProcAddress("glEGLImageTargetTexture2DOES");
	need(create_image && destroy_image && image_texture, "find image functions");
}

static GLuint build_program(const char *fs)
{
	const char *vs = "attribute vec2 p;varying highp vec2 v;void main(){v=p*0.5+0.5;gl_Position=vec4(p,0.0,1.0);}";
	static const float quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
	GLuint prog = glCreateProgram(), v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
	GLint ok = 0;

	glShaderSource(v, 1, &vs, NULL);
	glCompileShader(v);
	glShaderSource(f, 1, &fs, NULL);
	glCompileShader(f);
	glAttachShader(prog, v);
	glAttachShader(prog, f);
	glBindAttribLocation(prog, 0, "p");
	glLinkProgram(prog);
	glGetProgramiv(prog, GL_LINK_STATUS, &ok);
	need(ok, "compile shaders");
	glUseProgram(prog);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
	glEnableVertexAttribArray(0);
	glViewport(0, 0, W, H);
	return prog;
}

static void drop_slots(void)
{
	for (int i = 0; i < SLOTS; i++) {
		struct slot *s = &slots[i];

		if (!s->buf)
			continue;
		if (s->fbo)
			glDeleteFramebuffers(1, &s->fbo);
		glDeleteTextures(1, &s->tex);
		destroy_image(dpy, s->image);
		eglplatformcommon_eglHybrisReleaseNativeBuffer(s->buf);
		memset(s, 0, sizeof(*s));
	}
}

/* Either allocate the buffers and send their handles, or receive and import them. */
static void renew_slots(int sock, int allocate, GLenum target)
{
	drop_slots();
	for (int i = 0; i < SLOTS; i++) {
		struct slot *s = &slots[i];
		struct msg m = { .slot = i };
		int fds[MAX_FDS];

		if (allocate) {
			need(eglplatformcommon_eglHybrisCreateNativeBuffer(W, H, USAGE, RGBA8888, &m.stride, &s->buf),
			     "allocate shared GPU memory");
			eglplatformcommon_eglHybrisGetNativeBufferInfo(s->buf, &m.n_ints, &m.n_fds);
			need(m.n_ints <= MAX_INTS && m.n_fds <= MAX_FDS, "handle fits");
			eglplatformcommon_eglHybrisSerializeNativeBuffer(s->buf, m.ints, fds);
			send_msg(sock, &m, fds);
		} else {
			recv_msg(sock, &m, fds);
			need(eglplatformcommon_eglHybrisCreateRemoteBuffer(W, H, USAGE, RGBA8888, m.stride,
									   m.n_ints, m.ints, m.n_fds, fds, &s->buf),
			     "import the other program's GPU memory");
		}
		const EGLint attr[] = { EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE };

		s->image = create_image(dpy, EGL_NO_CONTEXT, NATIVE_BUFFER, s->buf, attr);
		need(s->image != EGL_NO_IMAGE_KHR, "use the shared memory as an image");
		glGenTextures(1, &s->tex);
		glBindTexture(target, s->tex);
		glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		image_texture(target, s->image);
		need(glGetError() == GL_NO_ERROR, "attach the shared image");
	}
}

static int run_app(int sock, int allocate, int frames)
{
	int fd0 = 0;

	me = "app";
	init_gpu();
	GLuint prog = build_program("varying highp vec2 v;uniform highp float b;void main(){gl_FragColor=vec4(v,b,1.0);}");
	GLint shade = glGetUniformLocation(prog, "b");

	for (int i = 0; i < frames; i++) {
		struct slot *s = &slots[i % SLOTS];
		struct msg m = { .slot = i % SLOTS, .shade = (i * 7) % 256 };

		if (i % RENEW == 0)
			renew_slots(sock, allocate, GL_TEXTURE_2D);
		if (!s->fbo) {
			glGenFramebuffers(1, &s->fbo);
			glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->tex, 0);
			need(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "draw into the shared image");
		}
		glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
		glUniform1f(shade, m.shade / 255.0f);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glFinish();
		send_msg(sock, &m, NULL);
		recv_msg(sock, &m, NULL);
		if (i == RENEW)
			fd0 = count_fds();
	}
	if (frames > RENEW && count_fds() - fd0 > 2) {
		printf("FAIL  app leaks files: %d -> %d\n", fd0, count_fds());
		return 1;
	}
	return 0;
}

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

static int run_compositor(int sock, int allocate, int frames)
{
	uint8_t *px = malloc(4 * W * H);
	int wrong = 0, fd0 = 0, fd1;
	double t0 = 0, combine = 0;
	GLuint tex, fbo;

	me = "compositor";
	init_gpu();
	printf("      GPU: %s\n", glGetString(GL_RENDERER));
	build_program("#extension GL_OES_EGL_image_external : require\n"
		      "varying highp vec2 v;uniform samplerExternalOES t;void main(){gl_FragColor=texture2D(t,v);}");
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
	need(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "create the output picture");

	for (int i = 0; i < frames; i++) {
		struct msg m;

		if (i % RENEW == 0)
			renew_slots(sock, allocate, GL_TEXTURE_EXTERNAL_OES);
		recv_msg(sock, &m, NULL);
		double a = now_ms();

		glBindTexture(GL_TEXTURE_EXTERNAL_OES, slots[m.slot].tex);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		glFinish();
		combine += now_ms() - a;
		memset(px, 0x5a, 4 * W * H);
		glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
		wrong += bad_pixels(px, m.shade) != 0;
		if (i == 0)
			printf("%s  first picture arrives correctly\n", wrong ? "FAIL" : "PASS");
		send_msg(sock, &m, NULL);
		if (i == RENEW) {
			fd0 = count_fds();
			t0 = now_ms();
		}
	}
	fd1 = count_fds();
	printf("%s  %d of %d pictures correct\n", wrong ? "FAIL" : "PASS", frames - wrong, frames);
	if (frames > RENEW) {
		printf("%s  compositor files after %d buffer replacements: %d -> %d\n", fd1 - fd0 > 2 ? "FAIL" : "PASS",
		       (frames - 1) / RENEW, fd0, fd1);
		printf("      %.1f ms a frame in total, %.1f ms of it combining\n",
		       (now_ms() - t0) / (frames - RENEW - 1), combine / frames);
	}
	return wrong || (frames > RENEW && fd1 - fd0 > 2);
}

int main(int argc, char **argv)
{
	int app_allocates = argc < 2 || !strcmp(argv[1], "app");
	int frames = argc > 2 ? atoi(argv[2]) : 200;
	int sock[2], status = 0, failed;

	setvbuf(stdout, NULL, _IONBF, 0);
	if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sock))
		return perror("socketpair"), 2;
	/* Fork before touching EGL, so both start libhybris separately. */
	pid_t pid = fork();

	if (pid == 0) {
		close(sock[0]);
		_exit(run_app(sock[1], app_allocates, frames));
	}
	close(sock[1]);
	failed = run_compositor(sock[0], !app_allocates, frames);
	waitpid(pid, &status, 0);
	failed |= status != 0;
	printf("%s (memory allocated by the %s)\n", failed ? "FAILED" : "ALL PASSED", app_allocates ? "app" : "compositor");
	fflush(stdout);
	_exit(failed);
}
