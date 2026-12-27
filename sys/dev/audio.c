#include <kern.h>
#include <vfs.h>
#include <proc.h>
#include <uaccess.h>
#include <audio_if.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/soundcard.h>

#define FRAME_OUT   4
#define DRAIN_LIMIT 2000

static const struct audio_hw_if *hw;
static void *hdl;
static bool opened, nonblock;
static unsigned rate, channels, format, fill, ncarry;
static uint8_t carry[FRAME_OUT];
static unsigned volume[AUDIO_NPORTS][2] = { { 100, 100 }, { 100, 100 } };

static unsigned frame_in(void)
{
    return channels * (format == AFMT_S16_LE ? 2 : 1);
}

static bool audio_full(void)
{
    return !fill && hw->queued(hdl) >= hw->nblks - 1;
}

static void audio_flush(void)
{
    if (fill)
        hw->start_output(hdl, fill);
    fill = 0;
    ncarry = 0;
}

static void audio_reset(void)
{
    hw->halt_output(hdl);
    fill = 0;
    ncarry = 0;
}

static long audio_drain(void)
{
    unsigned i;

    audio_flush();
    for (i = 0; hw->queued(hdl) && i < DRAIN_LIMIT; i++) {
        if (sig_ready(curproc))
            return -EINTR;
        proc_sleep_ticks(1);
    }
    return 0;
}

static void audio_convert(uint8_t *out)
{
    int16_t s[2];
    unsigned i;

    for (i = 0; i < channels; i++)
        s[i] = format == AFMT_S16_LE ? (int16_t)(carry[2 * i] | carry[2 * i + 1] << 8)
                                     : (int16_t)((carry[i] - 128) << 8);
    if (channels == 1)
        s[1] = s[0];
    memcpy(out, s, sizeof(s));
}

static long audio_write(struct vnode *vn, uint64_t off, const void *src, size_t n)
{
    const uint8_t *p = src;
    size_t done = 0;

    (void)vn;
    (void)off;
    while (done < n) {
        if (audio_full()) {
            if (nonblock)
                return done ? (long)done : -EAGAIN;
            if (sig_ready(curproc))
                return done ? (long)done : -EINTR;
            proc_sleep_ticks(1);
            continue;
        }
        carry[ncarry++] = p[done++];
        if (ncarry < frame_in())
            continue;
        audio_convert((uint8_t *)hw->get_block(hdl) + fill);
        ncarry = 0;
        fill += FRAME_OUT;
        if (fill == AUDIO_BLKSZ)
            audio_flush();
    }
    return (long)done;
}

static long put_int(uint64_t arg, int v)
{
    return copy_to_user(arg, &v, sizeof(v)) < 0 ? -EFAULT : 0;
}

static long audio_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    unsigned blk = AUDIO_BLKSZ / FRAME_OUT * frame_in();
    audio_buf_info info;
    unsigned used;
    long r;
    int v;

    (void)vn;
    switch ((uint32_t)req) {
    case SNDCTL_DSP_RESET:
        audio_reset();
        return 0;
    case SNDCTL_DSP_SYNC:
        return audio_drain();
    case SNDCTL_DSP_POST:
        audio_flush();
        return 0;
    case SNDCTL_DSP_NONBLOCK:
        nonblock = true;
        return 0;
    case SNDCTL_DSP_GETBLKSIZE:
        return put_int(arg, (int)blk);
    case SNDCTL_DSP_GETFMTS:
        return put_int(arg, AFMT_U8 | AFMT_S16_LE);
    case SNDCTL_DSP_GETCAPS:
        return put_int(arg, PCM_CAP_BATCH);
    case SNDCTL_DSP_GETODELAY:
        used = hw->queued(hdl) * blk + fill / FRAME_OUT * frame_in() + ncarry;
        return put_int(arg, (int)used);
    case SNDCTL_DSP_GETOSPACE:
        used = hw->queued(hdl) + (fill != 0);
        info.fragstotal = (int)hw->nblks - 1;
        info.fragments = used < hw->nblks - 1 ? (int)(hw->nblks - 1 - used) : 0;
        info.fragsize = (int)blk;
        info.bytes = info.fragments * info.fragsize;
        return copy_to_user(arg, &info, sizeof(info)) < 0 ? -EFAULT : 0;
    case SNDCTL_DSP_SPEED:
    case SNDCTL_DSP_STEREO:
    case SNDCTL_DSP_CHANNELS:
    case SNDCTL_DSP_SETFMT:
    case SNDCTL_DSP_SETFRAGMENT:
        break;
    default:
        return -ENOTTY;
    }

    if (copy_from_user(&v, arg, sizeof(v)) < 0)
        return -EFAULT;
    switch ((uint32_t)req) {
    case SNDCTL_DSP_SPEED:
        if (v > 0 && (unsigned)v != rate) {
            if ((r = audio_drain()) < 0)
                return r;
            rate = hw->set_rate(hdl, (unsigned)v);
        }
        v = (int)rate;
        break;
    case SNDCTL_DSP_STEREO:
        channels = v ? 2 : 1;
        ncarry = 0;
        v = (int)channels - 1;
        break;
    case SNDCTL_DSP_CHANNELS:
        if (v > 0)
            channels = v == 1 ? 1 : 2;
        ncarry = 0;
        v = (int)channels;
        break;
    case SNDCTL_DSP_SETFMT:
        if (v != AFMT_QUERY)
            format = v == AFMT_U8 ? AFMT_U8 : AFMT_S16_LE;
        ncarry = 0;
        v = (int)format;
        break;
    }
    return put_int(arg, v);
}

static int audio_poll(struct vnode *vn, int events)
{
    (void)vn;
    return audio_full() ? 0 : events & POLLOUT;
}

static void audio_setfl(struct vnode *vn, int flags)
{
    (void)vn;
    nonblock = flags & O_NONBLOCK;
}

static int audio_open(struct vnode **vn)
{
    (void)vn;
    if (opened)
        return -EBUSY;
    opened = true;
    nonblock = false;
    channels = 2;
    format = AFMT_S16_LE;
    ncarry = 0;
    rate = hw->set_rate(hdl, 48000);
    return 0;
}

static void audio_release(struct vnode *vn)
{
    (void)vn;
    audio_flush();
    opened = false;
}

static long mixer_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    uint32_t cmd = (uint32_t)req;
    unsigned dev = cmd & 0xff;
    unsigned port, l, r;
    int v;

    (void)vn;
    if (cmd == OSS_GETVERSION)
        return put_int(arg, SOUND_VERSION);
    if (cmd == MIXER_READ(SOUND_MIXER_DEVMASK) || cmd == MIXER_READ(SOUND_MIXER_STEREODEVS))
        return put_int(arg, SOUND_MASK_VOLUME | SOUND_MASK_PCM);
    if (cmd == MIXER_READ(SOUND_MIXER_RECMASK) || cmd == MIXER_READ(SOUND_MIXER_RECSRC) ||
        cmd == MIXER_READ(SOUND_MIXER_CAPS))
        return put_int(arg, 0);
    if (dev != SOUND_MIXER_VOLUME && dev != SOUND_MIXER_PCM)
        return -EINVAL;
    port = dev == SOUND_MIXER_PCM ? AUDIO_PORT_PCM : AUDIO_PORT_MASTER;
    if (cmd == MIXER_WRITE(dev)) {
        if (copy_from_user(&v, arg, sizeof(v)) < 0)
            return -EFAULT;
        l = (unsigned)v & 0xff;
        r = (unsigned)v >> 8 & 0xff;
        volume[port][0] = l > 100 ? 100 : l;
        volume[port][1] = r > 100 ? 100 : r;
        hw->set_volume(hdl, (int)port, volume[port][0], volume[port][1]);
    } else if (cmd != MIXER_READ(dev)) {
        return -ENOTTY;
    }
    return put_int(arg, (int)(volume[port][0] | volume[port][1] << 8));
}

static long mixer_write(struct vnode *vn, uint64_t off, const void *src, size_t n)
{
    (void)vn;
    (void)off;
    (void)src;
    (void)n;
    return -EINVAL;
}

static const struct vnops audio_ops = {
    .write = audio_write, .ioctl = audio_ioctl, .poll = audio_poll,
    .setfl = audio_setfl, .open = audio_open, .release = audio_release,
};
static const struct vnops mixer_ops = { .write = mixer_write, .ioctl = mixer_ioctl };

static struct vnode dsp_vnode = { .type = VCHR, .ops = &audio_ops, .name = "dsp", .mode = 020660 };
static struct vnode audio_vnode = { .type = VCHR, .ops = &audio_ops, .name = "audio", .mode = 020660 };
static struct vnode mixer_vnode = { .type = VCHR, .ops = &mixer_ops, .name = "mixer", .mode = 020660 };

void audio_attach(const struct audio_hw_if *hwif, void *cookie)
{
    int port;

    hw = hwif;
    hdl = cookie;
    for (port = 0; port < AUDIO_NPORTS; port++)
        hw->set_volume(hdl, port, volume[port][0], volume[port][1]);
    devfs_add_chr(&dsp_vnode);
    devfs_add_chr(&audio_vnode);
    devfs_add_chr(&mixer_vnode);
}
