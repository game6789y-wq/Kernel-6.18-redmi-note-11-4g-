// SPDX-License-Identifier: GPL-2.0-only
// Isolated QEMU guest only. No firmware, physical network or user media.
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sound/asound.h>
#include <sys/ioctl.h>
#include <unistd.h>

void test_radio(void);
void test_rmnet(void);

#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL %s (%s)\n", #expr, strerror(errno)); return 1; \
} } while (0)

static int camera(void)
{
    int fd = open("/dev/video0", O_RDWR);
    struct v4l2_capability cap = {0};
    struct v4l2_format fmt = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE };
    struct v4l2_pix_format *pix = &fmt.fmt.pix;
    static uint8_t frame[1024 * 1024];

    REQUIRE(fd >= 0);
    REQUIRE(ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0);
    REQUIRE(!strcmp((char *)cap.driver, "vivid"));
    REQUIRE(cap.device_caps & V4L2_CAP_VIDEO_CAPTURE);
    pix->width = 640;
    pix->height = 360;
    pix->pixelformat = V4L2_PIX_FMT_YUYV;
    pix->field = V4L2_FIELD_NONE;
    REQUIRE(ioctl(fd, VIDIOC_S_FMT, &fmt) == 0);
    REQUIRE(pix->pixelformat == V4L2_PIX_FMT_YUYV);
    REQUIRE(pix->width && pix->height && pix->bytesperline >= pix->width * 2);
    REQUIRE(pix->sizeimage == pix->bytesperline * pix->height && pix->sizeimage <= sizeof(frame));
    REQUIRE(read(fd, frame, pix->sizeimage) == pix->sizeimage);
    /* Compare luma within a row, ignoring padding and chroma. */
    unsigned x;
    for (x = 1; x < pix->width && frame[2 * x] == frame[0]; x++) {}
    REQUIRE(x < pix->width);
    close(fd);
    puts("PASS V4L2 vivid YUYV frame");
    return 0;
}

static int pcm_params(int fd)
{
    struct snd_pcm_hw_params p = { .rmask = ~0U };
    p.masks[SNDRV_PCM_HW_PARAM_ACCESS].bits[0] = 1U << SNDRV_PCM_ACCESS_RW_INTERLEAVED;
    p.masks[SNDRV_PCM_HW_PARAM_FORMAT].bits[0] = 1U << SNDRV_PCM_FORMAT_S16_LE;
    p.masks[SNDRV_PCM_HW_PARAM_SUBFORMAT].bits[0] = 1U << SNDRV_PCM_SUBFORMAT_STD;
    for (unsigned i = 0; i < sizeof(p.intervals)/sizeof(*p.intervals); i++)
        p.intervals[i].max = ~0U;
#define FIX(field, val) p.intervals[SNDRV_PCM_HW_PARAM_##field - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL] = \
    (struct snd_interval){ .min = val, .max = val, .integer = 1 }
    FIX(CHANNELS, 1);
    FIX(RATE, 8000);
    FIX(PERIOD_SIZE, 256);
    FIX(PERIODS, 32);
#undef FIX
    REQUIRE(ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &p) == 0);
    REQUIRE(ioctl(fd, SNDRV_PCM_IOCTL_PREPARE, 0) == 0);
    return 0;
}

static int audio(void)
{
    struct snd_ctl_card_info info = {0};
    int ctl = open("/dev/snd/controlC0", O_RDONLY);
    REQUIRE(ctl >= 0 && ioctl(ctl, SNDRV_CTL_IOCTL_CARD_INFO, &info) == 0);
    REQUIRE(!strcmp((char *)info.driver, "Loopback"));
    close(ctl);

    int out = open("/dev/snd/pcmC0D0p", O_WRONLY);
    int in = open("/dev/snd/pcmC0D1c", O_RDONLY);
    REQUIRE(out >= 0 && in >= 0);
    REQUIRE(!pcm_params(out) && !pcm_params(in));
    int16_t samples[4096], buf[2048];
    for (int i = 0; i < 4096; i++)
        samples[i] = i + 1;
    REQUIRE(ioctl(in, SNDRV_PCM_IOCTL_START, 0) == 0);
    REQUIRE(write(out, samples, sizeof(samples)) == sizeof(samples));
    REQUIRE(read(in, buf, sizeof(buf)) == sizeof(buf));
    /* Capture can start a few ticks before playback. Require 256 exact samples. */
    unsigned i;
    for (i = 0; i <= 2048 - 256; ++i) {
        if (buf[i] > 0 && buf[i] <= 4096 - 255 &&
            !memcmp(&buf[i], &samples[buf[i] - 1], 256 * sizeof(*buf)))
            break;
    }
    REQUIRE(i <= 2048 - 256);
    close(in);
    close(out);
    puts("PASS ALSA Loopback S16_LE playback and capture");
    return 0;
}

int main(void)
{
    setbuf(stdout, NULL);
    assert(getppid() == 1 && access("/system/proof", R_OK) == 0);
    alarm(20);
    if (camera() || audio())
        return 1;
    test_radio();
    test_rmnet();
    return 0;
}
