/*
 * kaos-audio-bridge: plays a distro's sound through Android and gives it the microphone.
 *
 * The distro's PulseAudio writes 48 kHz stereo 16-bit samples to one pipe and
 * reads the microphone (mono) from another, both in /dev/socket. It never
 * touches the sound chip, so Android's audio service keeps working.
 *
 * Streams are open only while used: playback closes after 3 s of quiet, and
 * the microphone opens only once PulseAudio starts emptying its pipe.
 */
#define LOG_TAG "kaos-audio-bridge"
#include <aaudio/AAudio.h>
#include <errno.h>
#include <fcntl.h>
#include <log/log.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <sys/stat.h>
#include <thread>
#include <time.h>
#include <unistd.h>

#define OUT_PIPE "/dev/socket/kaos_audio_out"
#define MIC_PIPE "/dev/socket/kaos_audio_mic"
#define RATE 48000
#define PIPE_BYTES 16384
#define CHUNK 480
#define SECOND 1000000000LL

static int64_t now_ns() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * SECOND + t.tv_nsec;
}

static int open_pipe(const char *path) {
    int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd >= 0) fcntl(fd, F_SETPIPE_SZ, PIPE_BYTES);
    return fd;
}

static AAudioStream *open_stream(aaudio_direction_t direction, int channels) {
    AAudioStreamBuilder *b = nullptr;
    AAudioStream *s = nullptr;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return nullptr;
    AAudioStreamBuilder_setDirection(b, direction);
    AAudioStreamBuilder_setSampleRate(b, RATE);
    AAudioStreamBuilder_setChannelCount(b, channels);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
    if (direction == AAUDIO_DIRECTION_OUTPUT) AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_MEDIA);
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &s);
    AAudioStreamBuilder_delete(b);
    if (r == AAUDIO_OK) r = AAudioStream_requestStart(s);
    if (r != AAUDIO_OK) {
        ALOGE("cannot open %s: %s", direction == AAUDIO_DIRECTION_OUTPUT ? "speaker" : "microphone", AAudio_convertResultToText(r));
        if (s) AAudioStream_close(s);
        return nullptr;
    }
    ALOGI("%s open", direction == AAUDIO_DIRECTION_OUTPUT ? "speaker" : "microphone");
    return s;
}

static void close_stream(AAudioStream *&s) {
    if (!s) return;
    AAudioStream_requestStop(s);
    AAudioStream_close(s);
    s = nullptr;
}

static void play(int fd) {
    AAudioStream *s = nullptr;
    int16_t buf[CHUNK * 2];
    size_t have = 0;
    while (true) {
        struct pollfd p = {fd, POLLIN, 0};
        if (poll(&p, 1, s ? 3000 : -1) == 0) { close_stream(s); ALOGI("speaker closed, nothing playing"); continue; }
        ssize_t n = read(fd, (char *)buf + have, sizeof(buf) - have);
        if (n <= 0) continue;
        have += n;
        int frames = have / 4;
        if (!frames) continue;
        if (!s && !(s = open_stream(AAUDIO_DIRECTION_OUTPUT, 2))) { have = 0; usleep(500000); continue; }
        aaudio_result_t w = AAudioStream_write(s, buf, frames, SECOND);
        /* Android moves streams when headphones come or go; just open a new one */
        if (w < 0) { ALOGI("speaker lost: %s", AAudio_convertResultToText(w)); close_stream(s); }
        size_t used = (size_t)frames * 4;
        memmove(buf, (char *)buf + used, have - used);
        have -= used;
    }
}

/* PulseAudio makes the microphone pipe itself, and a new one each time it starts */
static void record() {
    int16_t buf[CHUNK] = {};
    while (true) {
        int fd = open_pipe(MIC_PIPE);
        if (fd < 0) { sleep(2); continue; }
        struct stat st;
        while (fstat(fd, &st) == 0 && st.st_nlink > 0) {
            /* Keep the pipe full of silence; space in it means PulseAudio started reading */
            while (write(fd, buf, sizeof(buf)) > 0) {}
            struct pollfd p = {fd, POLLOUT, 0};
            if (poll(&p, 1, 2000) == 0) continue;
            AAudioStream *s = open_stream(AAUDIO_DIRECTION_INPUT, 1);
            if (!s) { sleep(1); continue; }
            int64_t last = now_ns();
            while (now_ns() - last < SECOND) {
                aaudio_result_t n = AAudioStream_read(s, buf, CHUNK, SECOND);
                if (n < 0) { ALOGI("microphone lost: %s", AAudio_convertResultToText(n)); break; }
                if (n > 0 && write(fd, buf, n * 2) > 0) last = now_ns();
            }
            close_stream(s);
            memset(buf, 0, sizeof(buf));
            ALOGI("microphone closed");
        }
        close(fd);
    }
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    unlink(OUT_PIPE);
    unlink(MIC_PIPE);
    if (mkfifo(OUT_PIPE, 0666)) { ALOGE("cannot create %s: %s", OUT_PIPE, strerror(errno)); return 1; }
    chmod(OUT_PIPE, 0666);
    int out = open_pipe(OUT_PIPE);
    if (out < 0) return 1;
    std::thread(record).detach();
    play(out);
}
