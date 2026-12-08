/* the report's entry points, which the renderer and the port call. the
 * first game's port wrote a report of the game's state here, from its own
 * records; the second game's has none of it yet, so these keep the frames'
 * table and nothing else. the host's reports and watch come back with the
 * second game's records (XBOX.md#plan) */
#include <ninja.h>
#include <sg_xpt.h>

#include "system/game_state.h"
#include "system/task.h"
#include "xbox/port/host.h"
#include "xbox/port/port.h"

/* the game's records the place is read from: player 0's task, whose work
 * holds its place and angles, Ninja's camera, the stage's number and the
 * character (src/player/player.h, src/main.h, src/stage/stage.h) */
extern struct task *player_tasks[];
extern NJS_CAMERA camera;
int stage_current_id(void);
int player_character(int slot);

/* the game's place as the frame ends, for the host's report and fault
 * dump: the mode, the stage and its mission (in the act's place: the
 * second game's stages have missions, not acts), the character, player
 * 0's place and angles, and the camera's place. the camera's angles stay
 * 0: Ninja's camera holds a direction, not angles */
static void where_update(void)
{
    const struct task *player = player_tasks[0];

    port_where.game_mode = game_state.mode;
    port_where.stage = stage_current_id();
    port_where.act = game_state.mission;
    port_where.character = player != NULL ? player_character(0) : -1;
    port_where.player = player != NULL && player->work != NULL;
    if (port_where.player) {
        port_where.player_pos[0] = player->work->pos.x;
        port_where.player_pos[1] = player->work->pos.y;
        port_where.player_pos[2] = player->work->pos.z;
        port_where.player_ang[0] = player->work->ang.x;
        port_where.player_ang[1] = player->work->ang.y;
        port_where.player_ang[2] = player->work->ang.z;
    }
    /* a place armed for this stage (HOST_POKE of port_place, as a report
     * gave it): player 0 moves there once, 30 frames into the stage, for
     * a run to look where the report was made */
    if (port_where.player && port_place.armed && port_place.stage == port_where.stage) {
        static int frames;

        if (++frames >= 30) {
            struct task_work *work = player_tasks[0]->work;

            frames = 0;
            port_place.armed = 0;
            work->pos.x = port_place.pos[0];
            work->pos.y = port_place.pos[1];
            work->pos.z = port_place.pos[2];
            work->ang.x = port_place.ang[0];
            work->ang.y = port_place.ang[1];
            work->ang.z = port_place.ang[2];
            port_log("report: player 0 placed at the armed place");
        }
    }
    port_where.camera = 1;
    port_where.camera_pos[0] = camera.px;
    port_where.camera_pos[1] = camera.py;
    port_where.camera_pos[2] = camera.pz;
    port_where.camera_ang[0] = port_where.camera_ang[1] = port_where.camera_ang[2] = 0;
}

struct port_frame port_frames[PORT_FRAMES];
volatile unsigned port_frame_count;
struct port_where port_where;
volatile int port_report;
volatile struct port_place port_place;

int port_place_enter(void)
{
    return FALSE;
}

void port_watch_model(const void *model)
{
    (void)model;
}

void port_report_frame(unsigned long long render_tsc, unsigned long long lists_tsc, unsigned long long draws_tsc,
                       unsigned long long sort_tsc, int strips, int vertices)
{
    struct port_frame *frame = &port_frames[port_frame_count % PORT_FRAMES];

    (void)render_tsc;
    (void)lists_tsc;
    (void)draws_tsc;
    (void)sort_tsc;
    where_update();
    frame->number = port_frame_count;
    {
        /* the steps the game takes this frame (src/system/frame.c) */
        extern int frame_step_count;

        frame->steps = (unsigned char)frame_step_count;
        frame->steps_meant = (unsigned char)frame_step_count;
    }
    frame->strips = (unsigned short)strips;
    frame->vertices = (unsigned)vertices;
    port_frame_count++;
    port_report = 0;
}

void port_report_counts_reset(void)
{
}

void port_report_host_us(unsigned out[4])
{
    out[0] = out[1] = out[2] = out[3] = 0;
}
