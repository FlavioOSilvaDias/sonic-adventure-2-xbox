/* Sofdec, CRI's movie player, on the port's side: the mwPly and SFD calls
 * the event image's movie code (modules/event/fullscreen.c, movie_scene.c
 * and movie_texture.c) makes, over pl_mpeg's demuxer and libmpeg2's
 * decoder, which make pc links into 1ST_READ.BIN in place of Sofdec's
 * player, its SFD stream and its MPEG-1 video decoder (config/pc.mk's
 * PC_DROPPED). the ADX library, the ring joint and AHX's MPEG audio stay the
 * console's: the game's music and voices play through them. the events'
 * code, their fades, skips and timing, is the console's.
 *
 * a player plays one of two kinds of file, as its create says:
 * - an SFD (MWD_PLY_FTYPE_SFD), an MPEG-1 system stream of 480 by 336
 *   pictures, which plays full screen: its video on stream 0xe0, and its
 *   sound, ADX, on 0xc0 for the Japanese voices and 0xc1 for the English,
 *   which SFD_SetAudioCh picks between. a second demuxer over the file
 *   takes the sound's packets, the player copies their data into a ring
 *   joint, and an ADX stream started on the joint plays it, as Sofdec's
 *   SFADXT does. each picture goes to the host by its planes (host_api's
 *   video_movie_frame), a texture xbox/port/render.c draws under each
 *   frame's lists at the player's brightness.
 * - an M1V (MWD_PLY_FTYPE_MPV), bare MPEG-1 video of 320 by 240 pictures,
 *   without sound, which an event shows in its scene. each picture goes to
 *   a Kamui surface in video memory, a YUV422 stride texture as Sofdec's
 *   own (kmCreateTextureSurface, kmSetStrideWidth), which the renderer
 *   decodes as it decodes any. mwPlyGetMvFrm hands the surface out, so
 *   that movie_texture.c sets a model's texture to it, and mwPlyExecDrawSvr
 *   draws it over the scene, doubled to the screen's size at its display
 *   position and depth, in its composition mode, through Ninja's strips.
 *
 * the clock counts the blanks a player has played, unpaused. while an SFD's
 * ADX stream plays, the clock follows its time only where it strays from it
 * by DRIFT_BLANKS: the stream's time steps as its server copies samples to
 * sound RAM, and followed blank by blank it showed pictures for one blank
 * and three by turns. each server call decodes the pictures due by the
 * clock, skipping B-pictures while far behind, as Sofdec drops frames.
 *
 * pl_mpeg's and libmpeg2's memory is the room host_api's movie_memory
 * gives, which each start empties, and the player gives back as it ends */
#include <cri_adxt.h>
#include <kamui.h>
#include <ninja.h>
#include <nj_km.h>
#include <sfd_player.h>
#include <sfdfx_mw.h>
#include <sg_mwply.h>
#include <shinobi.h>
#include <sj.h>
#include <string.h>

#include "xbox/port/host.h"
#include "xbox/port/port.h"

int sprintf(char *, const char *, ...);
KMINT32 kmiCopyToFrameBuffer(KMDWORD offset, KMDWORD *src, KMDWORD size);
void *port_gdfs_take_file(GDFS gdfs);
extern volatile Uint32 port_blanks;

/* pl_mpeg's allocator: a bump of PORT_MOVIE, emptied per start. a block
 * keeps its size ahead of it, for realloc */
static Uint8 *movie_next;
static Uint8 *movie_room; /* PORT_MOVIE_SIZE bytes, while a movie plays */

static void *movie_alloc(Uint32 size)
{
    Uint32 *block;

    size = (size + 15) & ~15u;
    if (movie_next == NULL || movie_next + size + 16 > movie_room + PORT_MOVIE_SIZE) {
        port_log("movie: out of memory");
        return NULL;
    }
    block = (Uint32 *)movie_next;
    block[0] = size;
    movie_next += size + 16;
    return (Uint8 *)block + 16;
}

static void *movie_realloc(void *p, Uint32 size)
{
    void *to;

    if (p == NULL) {
        return movie_alloc(size);
    }
    to = movie_alloc(size);
    if (to != NULL) {
        Uint32 old = *(Uint32 *)((Uint8 *)p - 16);

        memcpy(to, p, old < size ? old : size);
    }
    return to;
}

static void movie_free(void *p)
{
    (void)p;
}

#define PLM_NO_STDIO
/* the SDK's stdlib.h has no abs */
#define abs(x) __builtin_abs(x)
#define PLM_MALLOC(size) movie_alloc((Uint32)(size))
#define PLM_REALLOC(p, size) movie_realloc((p), (Uint32)(size))
#define PLM_FREE(p) movie_free(p)
#define PL_MPEG_IMPLEMENTATION
#include "xbox/third_party/pl_mpeg.h"

#include "xbox/third_party/libmpeg2/mpeg2.h"

/* libmpeg2's memory, from the same room, at the 64 bytes its blocks want.
 * the room is emptied per start, so a free does nothing */
static void *mpeg2_room(unsigned size, mpeg2_alloc_t reason)
{
    Uint8 *p = movie_alloc((Uint32)size + 64);

    (void)reason;
    return p != NULL ? (void *)(((Uint32)p + 63) & ~63u) : NULL;
}

static int mpeg2_room_free(void *p)
{
    (void)p;
    return 1;
}

/* the full-screen movie's two textures' ids, past the renderer's texture
 * cache's: a picture goes to the one the last didn't, so that its upload
 * never waits for the GPU to finish drawing the last */
#define MOVIE_TEXTURE 2000
/* the video's packets, MPEG's video stream 0, and the sound's, stream 0
 * and on by SFD_SetAudioCh's channel */
#define VIDEO_PACKETS 0xe0
#define AUDIO_PACKETS 0xc0
/* the pictures the decoder may fall behind the clock before it skips the
 * B-pictures: some 0.2 s at 30 a second */
#define CATCH_UP 6
/* 27 MHz, the unit of a sequence's frame period, by a blank of 1/60 s */
#define PERIOD_PER_BLANK 450000u
/* how far the clock may stray from the ADX stream's time before it takes
 * it: two pictures at 30 a second */
#define DRIFT_BLANKS 4
/* an M1V's reads: the bytes the decoder is given at once */
#define MPV_CHUNK (32 * 1024)

/* the SFD's sound: the ring holds the packets' data, about 1.5 s of a
 * stereo stream at 44.1 kHz, and its extra bytes mirror its start for a
 * chunk past its end. the ADX stream's work holds ADXT_OBUF_WORK samples
 * of output for each channel, and an input ring of the rest */
#define AUDIO_RING (128 * 1024)
#define AUDIO_RING_EXTRA (32 * 1024)
#define AUDIO_WORK (ADXT_MAX_NCH * ADXT_OBUF_WORK * 2 + 64 + 64 * 1024)
/* the most a feed copies at once, which the ring's extra bytes take */
#define AUDIO_CHUNK AUDIO_RING_EXTRA
/* the blanks the clock waits for the ADX stream to start before it counts
 * without it */
#define AUDIO_START_BLANKS 60

/* the scene movie's surface: a 512 by 256 YUV422 stride texture, 320
 * pixels a row, as Sofdec's for an M1V of 320 by 240. a taller picture
 * takes a 512 high surface */
#define SURFACE_WIDTH 512
#define SURFACE_STRIDE 320
/* the scene draw's texture entry, whose global index no texture of the
 * game's takes */
#define SURFACE_GLOBAL_INDEX 0x7fffff00u

/* a demuxer's reads of the player's file, each at its own offset */
struct movie_source {
    struct movie_player *player;
    Uint32 offset;
};

/* the stream sfd_hn_last names: the sound's channel and the error report,
 * which fullscreen.c sets after the start */
struct sfd_handle {
    Sint32 audio_channel;
    void (*report)(void *, Sint32);
    void *object;
};

struct movie_player {
    MW_PLY_OBJ object;
    Sint32 ftype; /* MWD_PLY_FTYPE_SFD or MWD_PLY_FTYPE_MPV */
    /* the video: an SFD's demuxer or an M1V's reads, libmpeg2's decoder
     * and its state, the frame period of 27 MHz, the pictures decoded and
     * whether the stream ended */
    plm_demux_t *video_demux;
    Uint8 *mpv_buffer;
    mpeg2dec_t *mpeg2;
    const mpeg2_info_t *info;
    Uint32 frame_period;
    Uint32 pictures;
    int video_ended;
    void *file;
    Sint32 size;
    struct movie_source video, audio_source;
    /* the sound: its demuxer, the packet's data not yet in the ring, the
     * ring joint and the ADX stream. audio is null without sound */
    plm_demux_t *audio_demux;
    const Uint8 *pending;
    Sint32 pending_len;
    int audio_ended; /* its packets all in the ring */
    int audio_started; /* whether the start has been tried */
    SJ sj;
    ADXT audio;
    Sint32 volume;
    Bool audio_sw;
    /* the clock: the blanks played, the blank it last counted to, and
     * whether the ADX stream may yet lead it */
    Uint32 blanks;
    Uint32 last_blank;
    Uint32 waited; /* the blanks the clock has held for the stream's start */
    int audio_clock;
    int paused;
    MWE_PLY_STAT stat;
    Sint32 bright;
    /* the display: whether the scene draw shows the picture, where, at what
     * depth and in what composition */
    Bool video_sw;
    Float disp_x, disp_y, disp_z;
    Sint32 compo;
    int width, height;
    int has_frame;
    int texture; /* 0 or 1: the latest full-screen frame's of the two */
    /* an M1V's surface, while it has one, and the picture it holds */
    KMSURFACEDESC surface;
    int has_surface;
    int surface_frame;
};

static struct movie_player player;
struct sfd_handle *sfd_hn_last;
static struct sfd_handle stream;

/* what render.c draws under the lists: an SFD's texture, its size and its
 * brightness, while a player has a picture */
int port_movie_frame(unsigned *texture, int *width, int *height, int *bright)
{
    if (!player.has_frame || player.ftype != MWD_PLY_FTYPE_SFD || player.stat == MWE_PLY_STAT_STOP) {
        return 0;
    }
    *texture = MOVIE_TEXTURE + (unsigned)player.texture;
    *width = player.width;
    *height = player.height;
    *bright = player.bright;
    return 1;
}

/* the buffer's file callbacks, as pl_mpeg's own for a FILE, over the host's
 * reads at a source's offset */
static int read_at(struct movie_source *source, void *to, Sint32 room)
{
    struct movie_player *self = source->player;
    int got = 0;

    if (self->file != NULL && (Sint32)source->offset < self->size && room > 0) {
        got = HOST->file_read(self->file, source->offset, to, room);
    }
    if (got > 0) {
        source->offset += (Uint32)got;
    }
    return got;
}

static void load(plm_buffer_t *buffer, void *user)
{
    Sint32 room;
    int got;

    if (buffer->discard_read_bytes) {
        plm_buffer_discard_read_bytes(buffer);
    }
    room = (Sint32)(buffer->capacity - buffer->length);
    if (room <= 0) {
        /* a buffer full of bytes not yet read is no end */
        return;
    }
    got = read_at(user, buffer->bytes + buffer->length, room);
    if (got <= 0) {
        buffer->has_ended = TRUE;
        return;
    }
    buffer->length += (size_t)got;
}

static void seek(plm_buffer_t *buffer, size_t offset, void *user)
{
    (void)buffer;
    ((struct movie_source *)user)->offset = (Uint32)offset;
}

static size_t tell(plm_buffer_t *buffer, void *user)
{
    (void)buffer;
    return ((struct movie_source *)user)->offset;
}

/* give libmpeg2 the video's next bytes: an SFD's next video packet, or an
 * M1V's next chunk. it returns 0 at the end, or with none yet */
static int video_feed(struct movie_player *self)
{
    if (self->ftype == MWD_PLY_FTYPE_MPV) {
        int got = read_at(&self->video, self->mpv_buffer, MPV_CHUNK);

        if (got <= 0) {
            self->video_ended = 1;
            return 0;
        }
        mpeg2_buffer(self->mpeg2, self->mpv_buffer, self->mpv_buffer + got);
        return 1;
    }
    for (;;) {
        plm_packet_t *packet = plm_demux_decode(self->video_demux);

        if (packet == NULL) {
            self->video_ended = plm_buffer_has_ended(self->video_demux->buffer);
            return 0;
        }
        if (packet->type == VIDEO_PACKETS) {
            mpeg2_buffer(self->mpeg2, packet->data, packet->data + packet->length);
            return 1;
        }
    }
}

/* the M1V's picture into its surface, as YUV422: each pair of pixels U,
 * Y0, V, Y1, as the PowerVR's YUV converter writes them, a row of
 * SURFACE_STRIDE pixels after another */
static void surface_write(struct movie_player *self, const mpeg2_fbuf_t *shown)
{
    const mpeg2_sequence_t *sequence = self->info->sequence;
    int w = self->width < SURFACE_STRIDE ? self->width : SURFACE_STRIDE;
    int h = self->height;
    Uint32 *row;
    int x, y;

    if (!self->has_surface) {
        int tall = h > 256 ? 512 : 256;

        if (kmCreateTextureSurface(&self->surface, SURFACE_WIDTH, tall, KM_TEXTURE_STRIDE | KM_TEXTURE_YUV422) !=
            KMSTATUS_SUCCESS) {
            port_log("movie: no surface");
            return;
        }
        self->has_surface = 1;
    }
    if (h > (int)self->surface.u1.VSize) {
        h = (int)self->surface.u1.VSize;
    }
    kmSetStrideWidth(SURFACE_STRIDE);
    row = movie_alloc(SURFACE_STRIDE * 2);
    if (row == NULL) {
        return;
    }
    for (y = 0; y < h; y++) {
        const Uint8 *ys = shown->buf[0] + y * (int)sequence->width;
        const Uint8 *us = shown->buf[1] + (y >> 1) * (int)sequence->chroma_width;
        const Uint8 *vs = shown->buf[2] + (y >> 1) * (int)sequence->chroma_width;

        for (x = 0; x < w; x += 2) {
            row[x >> 1] = (Uint32)us[x >> 1] | (Uint32)ys[x] << 8 | (Uint32)vs[x >> 1] << 16 |
                          (Uint32)ys[x + 1] << 24;
        }
        for (; x < SURFACE_STRIDE; x += 2) {
            row[x >> 1] = 0x00800080u;
        }
        kmiCopyToFrameBuffer((KMDWORD)self->surface.pSurface + (KMDWORD)y * SURFACE_STRIDE * 2, (KMDWORD *)row,
                             SURFACE_STRIDE * 2);
    }
    /* the row is the bump's last block: give it back */
    movie_next = (Uint8 *)row - 16;
    self->surface_frame = 1;
}

/* decode up to the due picture. the last picture shown, if the last
 * decoded shows one, goes out once: an SFD's to the host, into the texture
 * the last didn't take, and an M1V's into its surface */
static void video_decode(struct movie_player *self, Uint32 due)
{
    const mpeg2_fbuf_t *shown = NULL;

    mpeg2_skip(self->mpeg2, (Sint32)(due - self->pictures) > CATCH_UP);
    while (self->pictures < due && !self->video_ended) {
        switch (mpeg2_parse(self->mpeg2)) {
        case STATE_BUFFER:
            if (!video_feed(self)) {
                goto done;
            }
            break;
        case STATE_SEQUENCE:
            if (self->info->sequence->frame_period != 0) {
                self->frame_period = self->info->sequence->frame_period;
            }
            break;
        case STATE_SLICE:
        case STATE_END:
        case STATE_INVALID_END:
            if (self->info->display_fbuf != NULL) {
                self->pictures++;
                shown = self->info->display_fbuf;
            }
            break;
        default:
            break;
        }
    }
done:
    if (shown != NULL && self->info->sequence != NULL) {
        const mpeg2_sequence_t *sequence = self->info->sequence;

        if (!self->has_frame) {
            static char line[64];

            sprintf(line, "movie: %dx%d", (int)sequence->picture_width, (int)sequence->picture_height);
            port_log(line);
        }
        self->width = (int)sequence->picture_width;
        self->height = (int)sequence->picture_height;
        if (self->ftype == MWD_PLY_FTYPE_MPV) {
            surface_write(self, shown);
        } else {
            self->texture = self->has_frame ? self->texture ^ 1 : 0;
            HOST->video_movie_frame(MOVIE_TEXTURE + (unsigned)self->texture, self->width, self->height,
                                    shown->buf[0], shown->buf[1], shown->buf[2], (int)sequence->width,
                                    (int)sequence->chroma_width);
        }
        self->has_frame = 1;
    }
}

/* the ADX stream's end, and the ring's */
static void audio_destroy(struct movie_player *self)
{
    if (self->audio != NULL) {
        ADXT_Stop(self->audio);
        ADXT_Destroy(self->audio);
        self->audio = NULL;
    }
    if (self->sj != NULL) {
        SJ_Destroy(self->sj);
        self->sj = NULL;
    }
    self->audio_demux = NULL;
    self->pending = NULL;
    self->pending_len = 0;
    self->audio_clock = 0;
}

/* copy the sound's packets' data into the ring while it has room */
static void audio_feed(struct movie_player *self)
{
    int packets = AUDIO_PACKETS + stream.audio_channel;

    while (self->sj != NULL && !self->audio_ended) {
        SJCK chunk;
        Sint32 count;

        if (self->pending_len == 0) {
            plm_packet_t *packet = plm_demux_decode(self->audio_demux);

            if (packet == NULL) {
                self->audio_ended = plm_buffer_has_ended(self->audio_demux->buffer);
                return;
            }
            if (packet->type != packets) {
                continue;
            }
            self->pending = packet->data;
            self->pending_len = (Sint32)packet->length;
            continue;
        }
        count = self->pending_len < AUDIO_CHUNK ? self->pending_len : AUDIO_CHUNK;
        self->sj->vtbl->GetChunk(self->sj, SJ_LIN_FREE, count, &chunk);
        if (chunk.len <= 0) {
            self->sj->vtbl->UngetChunk(self->sj, SJ_LIN_FREE, &chunk);
            return;
        }
        memcpy(chunk.data, self->pending, (size_t)chunk.len);
        self->pending += chunk.len;
        self->pending_len -= chunk.len;
        self->sj->vtbl->PutChunk(self->sj, SJ_LIN_DATA, &chunk);
        if (chunk.len < count) {
            /* the ring is full */
            return;
        }
    }
}

/* the ADX stream over a second demuxer of the file, from its start, on
 * the channel SFD_SetAudioCh picked. a movie whose memory, joint or stream
 * can't be had plays silent */
static void audio_start(struct movie_player *self)
{
    plm_buffer_t *buffer;
    char *ring;
    void *work;

    self->audio_started = 1;
    if (self->ftype != MWD_PLY_FTYPE_SFD || !self->audio_sw) {
        return;
    }
    self->audio_ended = 0;
    self->audio_source.player = self;
    self->audio_source.offset = 0;
    buffer = plm_buffer_create_with_callbacks(load, seek, tell, (size_t)self->size, &self->audio_source);
    ring = movie_alloc(AUDIO_RING + AUDIO_RING_EXTRA + 32);
    work = movie_alloc(AUDIO_WORK);
    if (buffer == NULL || ring == NULL || work == NULL) {
        return;
    }
    ring = (char *)(((Uint32)ring + 31) & ~31u);
    self->audio_demux = plm_demux_create(buffer, 1);
    if (self->audio_demux == NULL) {
        return;
    }
    self->sj = SJRBF_Create(ring, AUDIO_RING, AUDIO_RING_EXTRA);
    if (self->sj == NULL) {
        port_log("movie: no ring joint for the sound");
        return;
    }
    self->audio = ADXT_Create(ADXT_MAX_NCH, work, AUDIO_WORK);
    if (self->audio == NULL) {
        port_log("movie: no ADX stream for the sound");
        audio_destroy(self);
        return;
    }
    ADXT_SetOutVol(self->audio, self->volume);
    audio_feed(self);
    if (self->sj->vtbl->GetNumData(self->sj, SJ_LIN_DATA) == 0) {
        port_log("movie: no sound on the channel");
        audio_destroy(self);
        return;
    }
    ADXT_StartSj(self->audio, self->sj);
    if (self->paused) {
        ADXT_Pause(self->audio, TRUE);
    }
    self->audio_clock = 1;
}

/* the M1V's surface back to Kamui */
static void surface_free(struct movie_player *self)
{
    if (self->has_surface) {
        kmFreeTexture(&self->surface);
        self->has_surface = 0;
    }
    self->surface_frame = 0;
}

/* the file, the decoders and the room: all a start took */
static void player_release(struct movie_player *self)
{
    audio_destroy(self);
    if (self->file != NULL) {
        HOST->file_close(self->file);
        self->file = NULL;
    }
    if (self->mpeg2 != NULL) {
        mpeg2_close(self->mpeg2);
        self->mpeg2 = NULL;
    }
    self->video_demux = NULL;
    self->mpv_buffer = NULL;
    self->has_frame = 0;
    self->surface_frame = 0;
    if (movie_room != NULL) {
        HOST->movie_memory(0);
        movie_room = NULL;
        movie_next = NULL;
    }
}

static void player_destroy(MWPLY ply)
{
    struct movie_player *self = (struct movie_player *)ply;

    player_release(self);
    surface_free(self);
    self->stat = MWE_PLY_STAT_STOP;
    if (sfd_hn_last == &stream) {
        sfd_hn_last = NULL;
    }
}

/* where set, as HOST_POKE sets it, each movie ends as it starts: for a
 * machine too slow for them, as xemu's emulated CPU is, where a test means
 * to reach the menus */
int port_movie_skip;

/* fname names a file in the current directory, as gdFsOpen opens it. the
 * player prepares, and plays once unpaused: the clock starts with the
 * first service after */
static void player_start_fname(MWPLY ply, Sint8 *fname)
{
    struct movie_player *self = (struct movie_player *)ply;
    GDFS handle;

    player_release(self);
    memset(&stream, 0, sizeof stream);
    sfd_hn_last = self->ftype == MWD_PLY_FTYPE_SFD ? &stream : NULL;
    if (port_movie_skip) {
        self->stat = MWE_PLY_STAT_PLAYEND;
        return;
    }
    self->stat = MWE_PLY_STAT_ERROR;
    handle = gdFsOpen((const char *)fname, NULL);
    if (handle == NULL) {
        static char line[80];

        sprintf(line, "movie: no file %.48s", (const char *)fname);
        port_log(line);
        return;
    }
    /* the host's file behind the handle, read directly by offset */
    gdFsGetFileSize(handle, &self->size);
    self->file = port_gdfs_take_file(handle);
    self->video.player = self;
    self->video.offset = 0;
    movie_room = HOST->movie_memory(PORT_MOVIE_SIZE);
    if (movie_room == NULL) {
        port_log("movie: no memory");
        return;
    }
    movie_next = movie_room;
    if (self->ftype == MWD_PLY_FTYPE_MPV) {
        self->mpv_buffer = movie_alloc(MPV_CHUNK);
        if (self->mpv_buffer == NULL) {
            return;
        }
    } else {
        plm_buffer_t *buffer = plm_buffer_create_with_callbacks(load, seek, tell, (size_t)self->size, &self->video);

        self->video_demux = buffer != NULL ? plm_demux_create(buffer, 1) : NULL;
        if (self->video_demux == NULL) {
            return;
        }
    }
    /* libmpeg2's MMX and MMXEXT code, the Pentium III's, which it doesn't
     * detect here (config.h), and its memory from the room */
    mpeg2_accel(MPEG2_ACCEL_X86_MMX | MPEG2_ACCEL_X86_MMXEXT);
    mpeg2_malloc_hooks(mpeg2_room, mpeg2_room_free);
    self->mpeg2 = mpeg2_init();
    if (self->mpeg2 == NULL) {
        return;
    }
    self->info = mpeg2_info(self->mpeg2);
    self->frame_period = 900900; /* 29.97 frames a second, until the sequence says */
    self->pictures = 0;
    self->video_ended = 0;
    self->audio_started = 0;
    self->audio_clock = 0;
    self->blanks = 0;
    self->waited = 0;
    self->last_blank = port_blanks;
    self->stat = MWE_PLY_STAT_PREP;
}

static void player_stop(MWPLY ply)
{
    struct movie_player *self = (struct movie_player *)ply;

    if (self->stat == MWE_PLY_STAT_PLAYING || self->stat == MWE_PLY_STAT_PREP) {
        self->stat = MWE_PLY_STAT_STOP;
    }
    if (self->audio != NULL) {
        ADXT_Stop(self->audio);
    }
}

static MWE_PLY_STAT player_get_stat(MWPLY ply)
{
    return ((struct movie_player *)ply)->stat;
}

/* the time played, in blanks of 1/60 second */
static void player_get_time(MWPLY ply, Sint32 *ncount, Sint32 *tscale)
{
    *ncount = (Sint32)((struct movie_player *)ply)->blanks;
    *tscale = 60;
}

static void player_pause(MWPLY ply, Sint32 paused)
{
    struct movie_player *self = (struct movie_player *)ply;

    self->paused = paused != 0;
    self->last_blank = port_blanks;
    if (self->audio != NULL) {
        ADXT_Pause(self->audio, self->paused);
    }
}

/* vol in tenths of a decibel, 0 the loudest, as ADXT_SetOutVol takes it */
static void player_set_out_vol(MWPLY ply, Sint32 vol)
{
    struct movie_player *self = (struct movie_player *)ply;

    self->volume = vol;
    if (self->audio != NULL) {
        ADXT_SetOutVol(self->audio, vol);
    }
}

static Sint32 player_get_out_vol(MWPLY ply)
{
    return ((struct movie_player *)ply)->volume;
}

static MWD_IF player_calls = {
    NULL, NULL, NULL, NULL, NULL, player_destroy, player_start_fname, player_stop, player_get_stat,
    player_get_time, player_pause, player_set_out_vol, player_get_out_vol, NULL, NULL, NULL, NULL,
};

/* the clock, by the blanks since the last service while unpaused. it holds
 * while the ADX stream starts, for AUDIO_START_BLANKS at most, and follows
 * its time where it strays by DRIFT_BLANKS */
static void clock_update(struct movie_player *self)
{
    Uint32 now = port_blanks;
    Uint32 passed = now - self->last_blank;
    Sint32 stat;

    self->last_blank = now;
    if (self->paused) {
        return;
    }
    stat = self->audio != NULL ? ADXT_GetStat(self->audio) : ADXT_STAT_STOP;
    if (self->audio_clock && (stat == ADXT_STAT_DECINFO || stat == ADXT_STAT_PREP) && self->blanks == 0 &&
        self->waited < AUDIO_START_BLANKS) {
        self->waited += passed;
        return;
    }
    self->blanks += passed;
    if (self->audio_clock && (stat == ADXT_STAT_PLAYING || stat == ADXT_STAT_DECEND)) {
        Sint32 ncount;
        Sint32 tscale;

        ADXT_GetTime(self->audio, &ncount, &tscale);
        if (tscale > 0) {
            Uint32 heard = (Uint32)((long long)ncount * 60 / tscale);
            Sint32 off = (Sint32)(heard - self->blanks);

            if (off > DRIFT_BLANKS || off < -DRIFT_BLANKS) {
                self->blanks = heard;
            }
        }
        return;
    }
    self->audio_clock = self->audio_clock && stat != ADXT_STAT_PLAYEND && stat != ADXT_STAT_STOP;
}

/* one service of the player: the sound's start once it plays unpaused, the
 * clock, the sound's feed, and the pictures due by the clock. a prepared
 * player plays at its first unpaused service, with its first picture */
static void serve(struct movie_player *self)
{
    Uint32 due;

    if ((self->stat != MWE_PLY_STAT_PLAYING && self->stat != MWE_PLY_STAT_PREP) || self->mpeg2 == NULL) {
        return;
    }
    if (self->paused) {
        self->last_blank = port_blanks;
        return;
    }
    if (!self->audio_started) {
        audio_start(self);
    }
    if (self->stat == MWE_PLY_STAT_PREP) {
        self->last_blank = port_blanks;
        video_decode(self, 1);
        self->stat = self->video_ended && !self->has_frame ? MWE_PLY_STAT_PLAYEND : MWE_PLY_STAT_PLAYING;
        return;
    }
    clock_update(self);
    if (self->sj != NULL) {
        audio_feed(self);
    }
    due = (Uint32)((unsigned long long)self->blanks * PERIOD_PER_BLANK / self->frame_period) + 1;
    if (due > self->pictures) {
        video_decode(self, due);
    }
    if (self->video_ended) {
        self->stat = MWE_PLY_STAT_PLAYEND;
    }
}

void mwPlyPreInitSofdec(void)
{
}

void mwPlyInitSofdec(MWS_PLY_INIT_SFD *iprm)
{
    (void)iprm;
}

void mwPlyFinishSofdec(void)
{
}

/* the work the console's player takes. the port's takes none of it, and
 * the events test only that a work is given */
Sint32 mwPlyCalcWorkCprmSfd(MWS_PLY_CPRM_SFD *parameters)
{
    (void)parameters;
    return 0;
}

Sint32 mwPlyCalcWorkSofdec(Sint32 type, Sint32 bps, Sint32 width, Sint32 height, Sint32 frames)
{
    (void)type;
    (void)bps;
    (void)width;
    (void)height;
    (void)frames;
    return 0;
}

MWPLY mwPlyCreateSofdec(MWS_PLY_CPRM_SFD *cprm)
{
    if (player.object.vtbl != NULL) {
        player_destroy(&player.object);
    }
    memset(&player, 0, sizeof player);
    player.object.vtbl = &player_calls;
    player.ftype = cprm->ftype;
    player.compo = cprm->compo_mode;
    player.bright = 255;
    player.disp_z = 1.0F;
    player.stat = MWE_PLY_STAT_STOP;
    return &player.object;
}

static MW_PLY_ERRFN error_function;
static void *error_object;

void mwPlyEntryErrFunc(MW_PLY_ERRFN errfn, void *obj)
{
    error_function = errfn;
    error_object = obj;
}

Sint32 SFD_SetErrFn(struct sfd_handle *handle, void (*report)(void *, Sint32), void *object)
{
    if (handle != NULL) {
        handle->report = report;
        handle->object = object;
    }
    return 0;
}

/* the sound's channel, which an SFD's ADX stream plays once started */
Sint32 SFD_SetAudioCh(struct sfd_handle *handle, Sint32 channel)
{
    if (handle != NULL) {
        handle->audio_channel = channel;
    }
    return 0;
}

Sint32 SFD_SetVideoCh(struct sfd_handle *handle, Sint32 channel)
{
    (void)handle;
    (void)channel;
    return 0;
}

void mwPlySetAudioSw(MWPLY mwply, Sint32 sw)
{
    ((struct movie_player *)mwply)->audio_sw = sw != 0;
}

void mwPlySetVideoSw(MWPLY mwply, Sint32 sw)
{
    ((struct movie_player *)mwply)->video_sw = sw != 0;
}

void mwPlySetBright(MWPLY mwply, Sint32 val)
{
    ((struct movie_player *)mwply)->bright = val;
}

void mwPlySetCompoMode(MWPLY mwply, Sint32 mode)
{
    ((struct movie_player *)mwply)->compo = mode;
}

void mwPlySetDispPos(MWPLY mwply, Float x, Float y)
{
    ((struct movie_player *)mwply)->disp_x = x;
    ((struct movie_player *)mwply)->disp_y = y;
}

void mwPlySetDispZ(MWPLY mwply, Float z)
{
    ((struct movie_player *)mwply)->disp_z = z;
}

void mwPlySetAlphTbl(MWPLY mwply, Sint32 bank, const Float alpha[256])
{
    (void)mwply;
    (void)bank;
    (void)alpha;
}

void mwPlySetFastHalfpel(MWPLY mwply, Bool enabled)
{
    (void)mwply;
    (void)enabled;
}

/* the movie loop's frame start: nothing the port's clock needs */
void mwPlyStartFrame(void)
{
}

/* an SFD's service, which fullscreen.c's loop makes each blank */
void mwPlyExecServer(void)
{
    serve(&player);
}

/* an M1V's service, which the event's step makes each frame, through the
 * scene and the texture both */
void mwPlyExecTexSvr(void)
{
    serve(&player);
}

/* the latest picture's surface, for a texture: 1 while there is one */
Sint32 mwPlyGetMvFrm(MWPLY mwply, MWS_PLY_MVFRM *frame)
{
    struct movie_player *self = (struct movie_player *)mwply;

    if (!self->surface_frame || !self->has_surface) {
        return 0;
    }
    frame->srf = &self->surface;
    frame->width = self->width;
    frame->height = self->height;
    return 1;
}

/* the scene draw's blend, by Kamui's factors, as njColorBlendingMode sets
 * them in Ninja's context */
static void set_blend(Sint32 src, Sint32 dst)
{
    _nj_current_ctx_->RenderState = KM_SRCBLENDINGMODE;
    _nj_current_ctx_->SRCBlendingMode = src;
    kmProcessVertexRenderState(_nj_current_ctx_);
    _nj_current_ctx_->RenderState = KM_DSTBLENDINGMODE;
    _nj_current_ctx_->DSTBlendingMode = dst;
    kmProcessVertexRenderState(_nj_current_ctx_);
    kmSetVertexRenderState(_nj_current_ctx_);
}

/* a vertex's 32 bytes as Ninja's strips send them (sdk/ninja/njDraw.c) */
struct strip_vertex {
    Uint32 pcw;
    Float x, y, z;
    Float u, v;
    Uint32 col;
    Uint32 offset;
};

/* the scene movie over the scene: its surface as one strip, the picture
 * doubled from the display position, at the display depth, which Sofdec
 * takes as a distance, so the strip's 1/w is its inverse. OPEQ draws it
 * opaque, and the other compositions add it, as the overlays the events
 * cue, MWD_PLY_COMPO_ADD, do. the game's texture and blend come back after */
void mwPlyExecDrawSvr(void)
{
    struct movie_player *self = &player;
    NJS_TEXLIST *kept_list = _nj_current_texlist;
    Sint32 kept_src, kept_dst;
    static NJS_TEXMEMLIST entry;
    static NJS_TEXNAME name;
    static NJS_TEXLIST list = {&name, 1};
    struct strip_vertex *sq;
    Float u = (Float)self->width / SURFACE_WIDTH;
    Float v;
    Float z = 1.0F / (self->disp_z > 0.0F ? self->disp_z : 1.0F);
    Uint32 c;
    int opaque = self->compo == MWD_PLY_COMPO_OPEQ;
    int k;

    if (!self->video_sw || !self->surface_frame || !self->has_surface ||
        (self->stat != MWE_PLY_STAT_PLAYING && self->stat != MWE_PLY_STAT_PLAYEND)) {
        return;
    }
    v = (Float)self->height / (Float)self->surface.u1.VSize;
    c = (Uint32)(self->bright < 0 ? 0 : self->bright > 255 ? 255 : self->bright);
    c = 0xff000000u | c << 16 | c << 8 | c;
    memset(&entry, 0, sizeof entry);
    entry.globalIndex = SURFACE_GLOBAL_INDEX;
    memcpy(&entry.texinfo.texsurface, &self->surface, sizeof self->surface);
    njSetTextureParam(&entry);
    name.texaddr = (Uint32)&entry;
    kept_src = _nj_current_ctx_->SRCBlendingMode;
    kept_dst = _nj_current_ctx_->DSTBlendingMode;
    if (!opaque) {
        set_blend(KM_ONE, KM_ONE);
    }
    _nj_current_texlist = &list;
    njGetkmPointer();
    njSetkmColorMode(opaque ? NJD_COLOR_MODE_PACKED_TEXTURE : NJD_COLOR_MODE_PACKED_TEXTURE_TRANS);
    njSetkmTextureNum(0);
    sq = (struct strip_vertex *)(opaque ? njStartVertexTexOpaque() : njStartVertexTexTrans());
    for (k = 0; k < 4; k++) {
        Float x = self->disp_x + (k & 1 ? self->width * 2.0F : 0.0F);
        Float y = self->disp_y + (k & 2 ? self->height * 2.0F : 0.0F);

        sq[k].pcw = k == 3 ? KM_VERTEXPARAM_ENDOFSTRIP : KM_VERTEXPARAM_NORMAL;
        sq[k].x = port_wide_x(x);
        sq[k].y = y;
        sq[k].z = z;
        sq[k].u = k & 1 ? u : 0.0F;
        sq[k].v = k & 2 ? v : 0.0F;
        sq[k].col = c;
    }
    njEndVertex((Uint32 *)&sq[4]);
    njSetkmPointer();
    _nj_current_texlist = kept_list;
    /* the next texture call sets the game's texture again */
    _nj_current_texture = ~0u;
    if (!opaque) {
        set_blend(kept_src, kept_dst);
    }
}
