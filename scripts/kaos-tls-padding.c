/*
 * LD_PRELOAD shim for glibc programs that use Android's GPU driver.
 * Android code writes to fixed thread slots (4 = OpenGL, 8 = libhybris), where
 * glibc keeps its locale pointers, so a later printf("%f") can crash.
 * This reserves those slots. It must be readable by the program's user.
 *   gcc -O2 -shared -fPIC -o kaos-tls-padding.so kaos-tls-padding.c
 */
__thread void *kaos_tls_padding[16] __attribute__((tls_model("initial-exec")));

__attribute__((constructor)) static void keep(void)
{
	__asm__ volatile("" : : "r"(kaos_tls_padding));
}
