#include <kern.h>
#include <vfs.h>
#include <proc.h>
#include <uaccess.h>
#include <audio_if.h>
#include <cpu.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/soundcard.h>

#define FRAME_HW      4
#define MAX_QUEUED    (AUDIO_NBLKS - 1)
#define START_BLOCKS  2
#define STALL_SECONDS 2
#define AUDIO_GID     63

struct stream {
    uint8_t *buf;
    unsigned head, count, fill, last, rate;
    uint64_t progress;
    bool run;
};

static const struct audio_hw_if *hw;
static void *hdl;
static bool opened, nonblock, stale;
static unsigned channels, format, ncarry;
static uint8_t carry[FRAME_HW];
static char audio_chan;
static struct stream play, rec;
static unsigned volume[AUDIO_NPORTS][2] = { { 100, 100 }, { 100, 100 }, { 70, 70 } };

static unsigned frame_user(void)
{
    return channels * (format == AFMT_S16_LE ? 2 : 1);
}

static unsigned blk_user(void)
{
    return AUDIO_BLKSZ / FRAME_HW * frame_user();
}

static void stream_trigger(struct stream *s, int dir)
{
    s->last = 0;
    s->run = true;
    s->progress = pit_ticks();
    hw->trigger(hdl, dir);
}

static void stream_reset(struct stream *s, int dir)
{
    if (s->run)
        hw->halt(hdl, dir);
    s->run = false;
    s->head = s->count = s->fill = 0;
    memset(s->buf, 0, AUDIO_NBLKS * AUDIO_BLKSZ);
}

static unsigned stream_advance(struct stream *s, int dir)
{
    unsigned pos = hw->position(hdl, dir);
    unsigned done = (pos + AUDIO_NBLKS - s->last) % AUDIO_NBLKS;

    s->last = pos;
    if (done)
        s->progress = pit_ticks();
    return done;
}

static void play_update(void)
{
    unsigned done = stream_advance(&play, AUDIO_PLAY);

    for (; done && play.count; done--, play.count--)
        memset(play.buf + (play.head + AUDIO_NBLKS - play.count) % AUDIO_NBLKS * AUDIO_BLKSZ, 0,
               AUDIO_BLKSZ);
    if (play.count)
        return;
    hw->halt(hdl, AUDIO_PLAY);
    play.run = false;
    if (play.head && play.fill) {
        memcpy(play.buf, play.buf + play.head * AUDIO_BLKSZ, play.fill);
        memset(play.buf + play.head * AUDIO_BLKSZ, 0, play.fill);
    }
    play.head = 0;
}

static void rec_update(void)
{
    unsigned done = stream_advance(&rec, AUDIO_RECORD);

    rec.count += done;
    if (rec.count > MAX_QUEUED) {
        rec.head = (rec.head + rec.count - MAX_QUEUED) % AUDIO_NBLKS;
        rec.count = MAX_QUEUED;
        rec.fill = 0;
    }
}

void audio_intr(void)
{
    if (!hw)
        return;
    if (play.run)
        play_update();
    if (rec.run)
        rec_update();
    proc_wakeup(&audio_chan);
}

static void set_rate(unsigned rate)
{
    play.rate = hw->set_rate(hdl, AUDIO_PLAY, rate);
    rec.rate = hw->set_rate(hdl, AUDIO_RECORD, play.rate);
}

static long audio_wait(const struct stream *s)
{
    if (nonblock)
        return -EAGAIN;
    if (sig_ready(curproc))
        return -EINTR;
    if (s->run && pit_ticks() - s->progress > STALL_SECONDS * pit_hz())
        return -EIO;
    curproc->wchan = &audio_chan;
    proc_sleep_ticks(pit_hz() / 10);
    curproc->wchan = NULL;
    return 0;
}

static void play_start(void)
{
    if (!play.run && play.count)
        stream_trigger(&play, AUDIO_PLAY);
}

static void play_commit(void)
{
    play.head = (play.head + 1) % AUDIO_NBLKS;
    play.count++;
    play.fill = 0;
    if (play.count >= START_BLOCKS)
        play_start();
}

static void play_flush(void)
{
    if (play.fill && play.count < MAX_QUEUED)
        play_commit();
    ncarry = 0;
    play_start();
}

static long audio_drain(void)
{
    play_flush();
    while (play.count) {
        if (sig_ready(curproc))
            return -EINTR;
        if (pit_ticks() - play.progress > STALL_SECONDS * pit_hz())
            return -EIO;
        curproc->wchan = &audio_chan;
        proc_sleep_ticks(pit_hz() / 10);
        curproc->wchan = NULL;
    }
    return 0;
}

static void audio_reset(void)
{
    stream_reset(&play, AUDIO_PLAY);
    stream_reset(&rec, AUDIO_RECORD);
    ncarry = 0;
}

static void audio_defaults(void)
{
    audio_reset();
    set_rate(48000);
    stale = false;
}

/* The last owner's sound is still queued: let it finish before reusing the device. */
static long audio_settle(void)
{
    long r;

    if (!stale)
        return 0;
    while (play.count)
        if ((r = audio_wait(&play)) < 0)
            return r;
    audio_defaults();
    return 0;
}

static void convert_out(uint8_t *out)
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

static void convert_in(const uint8_t *in, uint8_t *out)
{
    int16_t s[2];
    unsigned i;

    memcpy(s, in, sizeof(s));
    if (channels == 1)
        s[0] = (int16_t)((s[0] + s[1]) / 2);
    for (i = 0; i < channels; i++) {
        if (format == AFMT_S16_LE) {
            out[2 * i] = (uint8_t)s[i];
            out[2 * i + 1] = (uint8_t)((uint16_t)s[i] >> 8);
        } else {
            out[i] = (uint8_t)((s[i] >> 8) + 128);
        }
    }
}

static long audio_write(struct vnode *vn, uint64_t off, const void *src, size_t n)
{
    const uint8_t *p = src;
    size_t done = 0;
    long r;

    (void)vn;
    (void)off;
    if ((r = audio_settle()) < 0)
        return r;
    while (done < n) {
        if (play.count >= MAX_QUEUED) {
            if ((r = audio_wait(&play)) < 0)
                return done ? (long)done : r;
            continue;
        }
        carry[ncarry++] = p[done++];
        if (ncarry < frame_user())
            continue;
        convert_out(play.buf + play.head * AUDIO_BLKSZ + play.fill);
        ncarry = 0;
        play.fill += FRAME_HW;
        if (play.fill == AUDIO_BLKSZ)
            play_commit();
    }
    return (long)done;
}

static long audio_read(struct vnode *vn, uint64_t off, void *dst, size_t n)
{
    unsigned frame = frame_user();
    uint8_t *p = dst;
    size_t done = 0;
    long r;

    (void)vn;
    (void)off;
    if (n < frame)
        return n ? -EINVAL : 0;
    if ((r = audio_settle()) < 0)
        return r;
    if (!rec.run)
        stream_trigger(&rec, AUDIO_RECORD);
    while (done + frame <= n) {
        if (!rec.count) {
            if (done && nonblock)
                break;
            if ((r = audio_wait(&rec)) < 0)
                return done ? (long)done : r;
            continue;
        }
        convert_in(rec.buf + rec.head * AUDIO_BLKSZ + rec.fill, p + done);
        done += frame;
        rec.fill += FRAME_HW;
        if (rec.fill == AUDIO_BLKSZ) {
            rec.fill = 0;
            rec.head = (rec.head + 1) % AUDIO_NBLKS;
            rec.count--;
        }
    }
    return (long)done;
}

static long put_int(uint64_t arg, int v)
{
    return copy_to_user(arg, &v, sizeof(v)) < 0 ? -EFAULT : 0;
}

static long audio_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    unsigned blk = blk_user();
    audio_buf_info info;
    long r;
    int v;

    (void)vn;
    switch ((uint32_t)req) {
    case SNDCTL_DSP_RESET:
        audio_reset();
        if (stale)
            audio_defaults();
        return 0;
    case SNDCTL_DSP_SYNC:
        return audio_drain();
    case SNDCTL_DSP_POST:
        play_flush();
        return 0;
    case SNDCTL_DSP_NONBLOCK:
        nonblock = true;
        return 0;
    case SNDCTL_DSP_GETBLKSIZE:
        return put_int(arg, (int)blk);
    case SNDCTL_DSP_GETFMTS:
        return put_int(arg, AFMT_U8 | AFMT_S16_LE);
    case SNDCTL_DSP_GETCAPS:
        return put_int(arg, PCM_CAP_BATCH | PCM_CAP_DUPLEX);
    case SNDCTL_DSP_GETODELAY:
        return put_int(arg, (int)(play.count * blk + play.fill / FRAME_HW * frame_user() + ncarry));
    case SNDCTL_DSP_GETOSPACE:
        info.fragstotal = MAX_QUEUED;
        info.fragments = (int)(MAX_QUEUED - play.count - (play.fill && play.count < MAX_QUEUED));
        info.fragsize = (int)blk;
        info.bytes = info.fragments * info.fragsize;
        return copy_to_user(arg, &info, sizeof(info)) < 0 ? -EFAULT : 0;
    case SNDCTL_DSP_GETISPACE:
        info.fragstotal = MAX_QUEUED;
        info.fragments = (int)rec.count;
        info.fragsize = (int)blk;
        info.bytes = rec.count ? (int)(rec.count * blk - rec.fill / FRAME_HW * frame_user()) : 0;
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
        if (v > 0 && (stale || (unsigned)v != play.rate)) {
            if ((r = audio_drain()) < 0)
                return r;
            audio_reset();
            set_rate((unsigned)v);
            stale = false;
        }
        v = (int)play.rate;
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
    int ready = 0;

    (void)vn;
    if (stale && play.count)
        return 0;
    audio_settle();
    if (play.count < MAX_QUEUED)
        ready |= events & POLLOUT;
    if ((events & POLLIN) && !rec.run)
        stream_trigger(&rec, AUDIO_RECORD);
    if (rec.count)
        ready |= events & POLLIN;
    return ready;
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
    stale = play.count != 0;
    if (!stale)
        audio_defaults();
    return 0;
}

static void audio_release(struct vnode *vn)
{
    (void)vn;
    play_flush();
    stream_reset(&rec, AUDIO_RECORD);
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
        return put_int(arg, SOUND_MASK_VOLUME | SOUND_MASK_PCM | SOUND_MASK_RECLEV);
    if (cmd == MIXER_READ(SOUND_MIXER_RECMASK) || cmd == MIXER_READ(SOUND_MIXER_RECSRC))
        return put_int(arg, SOUND_MASK_MIC);
    if (cmd == MIXER_READ(SOUND_MIXER_CAPS))
        return put_int(arg, 0);
    if (dev == SOUND_MIXER_VOLUME)
        port = AUDIO_PORT_MASTER;
    else if (dev == SOUND_MIXER_PCM)
        port = AUDIO_PORT_PCM;
    else if (dev == SOUND_MIXER_RECLEV)
        port = AUDIO_PORT_REC;
    else
        return -EINVAL;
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
    .read = audio_read, .write = audio_write, .ioctl = audio_ioctl, .poll = audio_poll,
    .setfl = audio_setfl, .open = audio_open, .release = audio_release,
};
static const struct vnops mixer_ops = { .write = mixer_write, .ioctl = mixer_ioctl };

static struct vnode dsp_vnode = { .type = VCHR, .ops = &audio_ops, .name = "dsp", .mode = 020660, .gid = AUDIO_GID };
static struct vnode audio_vnode = { .type = VCHR, .ops = &audio_ops, .name = "audio", .mode = 020660, .gid = AUDIO_GID };
static struct vnode mixer_vnode = { .type = VCHR, .ops = &mixer_ops, .name = "mixer", .mode = 020660, .gid = AUDIO_GID };

bool audio_present(void)
{
    return hw != NULL;
}

void audio_attach(const struct audio_hw_if *hwif, void *cookie)
{
    int port;

    hdl = cookie;
    hw = hwif;
    play.buf = hw->buffer(hdl, AUDIO_PLAY);
    rec.buf = hw->buffer(hdl, AUDIO_RECORD);
    for (port = 0; port < AUDIO_NPORTS; port++)
        hw->set_volume(hdl, port, volume[port][0], volume[port][1]);
    devfs_add_chr(&dsp_vnode);
    devfs_add_chr(&audio_vnode);
    devfs_add_chr(&mixer_vnode);
}
