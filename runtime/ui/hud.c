#include "hud.h"
#include "dialogue.h"
#include <saturn/color.h>
#include <saturn/vdp1.h>
#define ONE SAT_FX16_ONE
#ifndef SM64DS_VISUAL_DIAGNOSTICS
#define SM64DS_VISUAL_DIAGNOSTICS 0
#endif
#ifndef SM64DS_DIAG_SHOW_UI
#define SM64DS_DIAG_SHOW_UI 0
#endif
#if !SM64DS_VISUAL_DIAGNOSTICS || SM64DS_DIAG_SHOW_UI
typedef struct hud_buf {
    char data[48];
    uint8_t len;
} hud_buf_t;

static void hud_put_str(hud_buf_t *b,const char *s) {
    while (*s && b->len<40u) b->data[b->len++]=*s++;
    b->data[b->len]='\0';
}
static void hud_put_u32(hud_buf_t *b,uint32_t v) {
    char tmp[12];unsigned n=0;
    do { tmp[n++]=(char)('0'+(v%10u));v/=10u; } while (v);
    while (n && b->len<40u) b->data[b->len++]=tmp[--n];
    b->data[b->len]='\0';
}
static void hud_put_i32(hud_buf_t *b,int32_t v) {
    if (v<0) {
        if (b->len<40u) b->data[b->len++]='-';
        hud_put_u32(b,(uint32_t)(-(int64_t)v));
    } else hud_put_u32(b,(uint32_t)v);
}
static void hud_draw_box(int16_t x,int16_t y,uint16_t w,uint16_t h) {
    sat_polygon_cmd_t cmd={
        .x={(int16_t)(x-160),(int16_t)(x+(int16_t)w-160),
            (int16_t)(x+(int16_t)w-160),(int16_t)(x-160)},
        .y={(int16_t)(y-112),(int16_t)(y-112),
            (int16_t)(y+(int16_t)h-112),(int16_t)(y+(int16_t)h-112)},
        .color=SAT_RGB555(0,0,0),
        .flags=SAT_SPRITE_FLAG_HALF_TRANSPARENT
    };
    SAT_PANIC_IF_ERROR(sat_vdp1_draw_polygon(&cmd));
}
/* Full-screen tint for damage feedback (i-frames flash). */
static void hud_draw_flash(uint16_t color) {
    sat_polygon_cmd_t cmd={
        .x={-160,160,160,-160},.y={-112,-112,112,112},
        .color=color,.flags=SAT_SPRITE_FLAG_HALF_TRANSPARENT
    };
    SAT_PANIC_IF_ERROR(sat_vdp1_draw_polygon(&cmd));
}
static void hud_draw_rect(int16_t x,int16_t y,uint16_t w,uint16_t h,uint16_t color) {
    sat_polygon_cmd_t cmd={
        .x={(int16_t)(x-160),(int16_t)(x+(int16_t)w-160),
            (int16_t)(x+(int16_t)w-160),(int16_t)(x-160)},
        .y={(int16_t)(y-112),(int16_t)(y-112),
            (int16_t)(y+(int16_t)h-112),(int16_t)(y+(int16_t)h-112)},
        .color=color,.flags=0u
    };
    SAT_PANIC_IF_ERROR(sat_vdp1_draw_polygon(&cmd));
}
/* Segmented power meter (DS-style wedges), shown once Mario is hurt. */
static void hud_draw_hp_bar(const sm64ds_player_t *player) {
    if (player->health>=player->max_health && !player->dead) return;
    const int16_t x=320-8*8-4,y=22;
    hud_draw_box(x-2,y-2,68,9);
    for (uint32_t i=0;i<player->max_health && i<8u;++i)
        hud_draw_rect((int16_t)(x+(int16_t)i*8),y,6,5,
                      i<player->health?SAT_RGB555(8,24,6):SAT_RGB555(24,6,6));
}
static void draw_text(int x,int y,const char *text);
/* Dialogue box (buddy/boss talks): five extracted DS lines per page at
 * the bottom of the screen, A advances (sim-fed timeout also pages). */
static void hud_draw_dialogue(uint16_t msg,uint8_t page) {
    const uint8_t pages=sm64ds_dialogue_pages(msg);
    if (!pages) return;
    if (page>=pages) page=(uint8_t)(pages-1u);
    const int16_t bx=8,by=156,bw=304,bh=62;
    const uint16_t white=SAT_RGB555(31,31,31);
    hud_draw_box(bx,by,bw,bh);
    hud_draw_rect(bx,by,bw,2,white);
    hud_draw_rect(bx,by+bh-2,bw,2,white);
    hud_draw_rect(bx,by,2,bh,white);
    hud_draw_rect(bx+bw-2,by,2,bh,white);
    for (uint8_t line=0;line<SM64DS_DIALOGUE_LINES_PER_PAGE;++line) {
        const char *src=sm64ds_dialogue_line(msg,(uint8_t)(page*SM64DS_DIALOGUE_LINES_PER_PAGE+line));
        if (!src) break;
        char run[40];uint8_t n=0;
        while (src[n] && src[n]!='\n' && n<39u) {run[n]=src[n];++n;}
        run[n]='\0';
        draw_text(bx+10,by+8+(int)line*11,run);
    }
    if (page+1u<pages) draw_text(bx+bw-52,by+bh-12,"A:NEXT");
}
static sat_ascii_font_t hud_font __attribute__((section(".wram_l"),aligned(4)));
static void draw_text(int x,int y,const char *text) {
    char run[44];
    int col=0;
    while (text[col]!='\0') {
        while (text[col]==' ') ++col;
        if (text[col]=='\0') break;
        int start=col,n=0;
        while (text[col]!='\0' && text[col]!=' ' && n<(int)(sizeof(run)-1))
            run[n++]=text[col++];
        run[n]='\0';
        if (x+start*8>=320) break;
        SAT_PANIC_IF_ERROR(sat_ascii_font_draw_text_screen_indexed8(
            &hud_font,run,x+start*8,y,8,3,0));
    }
}
static uint8_t current_mode=1;
void sm64ds_hud_init(void) {
    SAT_PANIC_IF_ERROR(sat_ascii_font_init_8x8_indexed8(&hud_font,SAT_COLOR_WHITE,0,3));
}
uint8_t sm64ds_hud_mode(void) { return current_mode; }
void sm64ds_hud_set_mode(uint8_t mode) { if(mode<3u) current_mode=mode; }
void sm64ds_hud_cycle_mode(void) { current_mode=(uint8_t)((current_mode+1u)%3u); }
void sm64ds_hud_draw_text(int x,int y,const char *text) {
    draw_text(x,y,text);
}
void sm64ds_hud_draw_pause_menu(uint8_t selection,uint8_t exit_available) {
    const int16_t bx=64,by=58,bw=192,bh=112;
    const uint16_t white=SAT_RGB555(31,31,31);
    hud_draw_box(bx,by,bw,bh);
    hud_draw_rect(bx,by,bw,2,white);
    hud_draw_rect(bx,by+bh-2,bw,2,white);
    hud_draw_rect(bx,by,2,bh,white);
    hud_draw_rect(bx+bw-2,by,2,bh,white);
    hud_draw_rect(bx+2,by+2,bw-4,18,SAT_RGB555(4,8,20));
    draw_text(136,by+7,"PAUSED");
    if (selection==0u)
        hud_draw_rect(bx+8,96,bw-16,14,SAT_RGB555(20,16,2));
    draw_text(104,99,selection==0u?"> RESUME":"  RESUME");
    if (exit_available) {
        if (selection==1u)
            hud_draw_rect(bx+8,116,bw-16,14,SAT_RGB555(20,16,2));
        draw_text(104,119,selection==1u?"> EXIT COURSE":"  EXIT COURSE");
    }
    draw_text(108,148,"START: RESUME");
}
void sm64ds_hud_draw(const sm64ds_hud_frame_t *frame) {
    const sm64ds_player_t *player=frame->player;
    const camera_controller_t *camera_state=frame->camera_state;
    const sat_camera3d_t *camera=frame->view;
    const sat_scene_stats_t *stats=frame->stats;
    const int facing=frame->facing, paused=frame->paused;
    const uint16_t clip=frame->clip;
    const uint8_t hud_mode=frame->mode;
    const uint8_t hud_floor_ok=frame->floor_ok, cam_high=frame->camera_high;
    const int16_t hud_floor_ny_pct=frame->floor_ny_pct;
    const int32_t hud_floor_height=frame->floor_height;
    const uint16_t hud_support_pushed=frame->support_pushed;
    const uint16_t hud_trees_drawn=frame->trees_drawn, hud_signs_drawn=frame->signs_drawn;
    const uint16_t hud_chunks_drawn=frame->chunks_drawn, hud_rooms_drawn=frame->rooms_drawn;
    const uint16_t current_room=frame->current_room;
    const uint8_t g_stars=frame->stars;
    const uint32_t fps=frame->fps, avg_ms=frame->avg_ms, avg_cpu_ms=frame->avg_cpu_ms;
    const uint32_t late_delta=frame->late_delta;
    if (player->invuln && (player->invuln&8u)) hud_draw_flash(SAT_RGB555(24,0,0));
    if (frame->talk_msg) hud_draw_dialogue(frame->talk_msg,frame->talk_page);
    if (hud_mode>=2u) return;
    hud_buf_t b;
    if (hud_mode==1u) {
        hud_draw_box(0,1,320,10);
        b.len=0;b.data[0]='\0';
        hud_put_u32(&b,fps);hud_put_str(&b,"FPS ");
        hud_put_u32(&b,avg_ms);hud_put_str(&b,"M CMD:");
        hud_put_u32(&b,stats->commands_used);hud_put_str(&b," M:");
        hud_put_i32(&b,player->feet.x/ONE);hud_put_str(&b,",");
        hud_put_i32(&b,player->feet.y/ONE);hud_put_str(&b,",");
        hud_put_i32(&b,player->feet.z/ONE);hud_put_str(&b," Y:");
        hud_put_i32(&b,camera_state->yaw_view);
        draw_text(2,2,b.data);
        hud_draw_hp_bar(player);
        return;
    }
    /* 4 and 5 are the swim clips: the stroke and treading water. */
    static const char *const clip_names[6]={"IDL","WLK","RUN","JMP","SWM","FLT"};
    hud_draw_box(0,1,320,20);
    /* Line 1: timing, CPU work, VDP1 commands/capacity, late VBlanks, VRAM free */
    b.len=0;b.data[0]='\0';
    hud_put_u32(&b,fps);hud_put_str(&b,"FPS ");
    hud_put_u32(&b,avg_ms);hud_put_str(&b,"M CPU:");
    hud_put_u32(&b,avg_cpu_ms);hud_put_str(&b," CMD:");
    hud_put_u32(&b,stats->commands_used);hud_put_str(&b,"/");
    hud_put_u32(&b,stats->commands_capacity);hud_put_str(&b," L:");
    hud_put_u32(&b,late_delta);hud_put_str(&b," ");
    hud_put_u32(&b,frame->texture_remaining/1024u);
    hud_put_str(&b,"K");
    draw_text(2,2,b.data);

    /* Line 2: submitted/culled/clipped/fallback/skipped faces + support pushes */
    b.len=0;b.data[0]='\0';
    hud_put_str(&b,"F:");hud_put_u32(&b,stats->submitted_faces);
    hud_put_str(&b," CU:");hud_put_u32(&b,stats->culled_faces);
    hud_put_str(&b," CL:");hud_put_u32(&b,stats->clipped_faces);
    hud_put_str(&b," FB:");hud_put_u32(&b,stats->fallback_faces);
    hud_put_str(&b," SK:");hud_put_u32(&b,stats->skipped_faces);
    hud_put_str(&b," SP:");hud_put_u32(&b,hud_support_pushed);
    draw_text(2,11,b.data);

    hud_draw_box(0,203,320,20);
    /* Line 3: Mario position, facing, grounded/air/paused, anim, floor slope, height/walls */
    b.len=0;b.data[0]='\0';
    hud_put_str(&b,"M:");
    hud_put_i32(&b,player->feet.x/ONE);hud_put_str(&b,",");
    hud_put_i32(&b,player->feet.y/ONE);hud_put_str(&b,",");
    hud_put_i32(&b,player->feet.z/ONE);
    hud_put_str(&b," F:");hud_put_i32(&b,facing);
    hud_put_str(&b,paused?" P PAU":(player->swimming?" W ":player->grounded?" G ":" A "));
    if (!paused) hud_put_str(&b,clip<6u?clip_names[clip]:"???");
    hud_put_str(&b," NY:");
    if (hud_floor_ok) hud_put_i32(&b,hud_floor_ny_pct);
    else hud_put_str(&b,"--");
    if (!player->grounded) {
        hud_put_str(&b," H:");hud_put_i32(&b,hud_floor_height);
    } else {
        hud_put_str(&b," W:");hud_put_u32(&b,player->wall_hits);
    }
    draw_text(2,204,b.data);

    /* Line 4: Camera eye position, req/actual yaw, clearance, zoom, visible props */
    b.len=0;b.data[0]='\0';
    hud_put_str(&b,"C:");
    hud_put_i32(&b,camera->eye.x/ONE);hud_put_str(&b,",");
    hud_put_i32(&b,camera->eye.y/ONE);hud_put_str(&b,",");
    hud_put_i32(&b,camera->eye.z/ONE);
    hud_put_str(&b," Y:");hud_put_i32(&b,camera_state->heading_yaw);
    hud_put_str(&b,"/");hud_put_i32(&b,camera_state->yaw_view);
    hud_put_str(&b," D:");hud_put_i32(&b,frame->camera_clearance/ONE);
    hud_put_str(&b,cam_high?" H":" N");
    if (player->health<player->max_health) {
        hud_put_str(&b," HP:");hud_put_u32(&b,player->health);
        hud_put_str(&b,"/");hud_put_u32(&b,player->max_health);
        if (player->dead) hud_put_str(&b," DOWN");
    }
    if (player->coins) {hud_put_str(&b," $:");hud_put_u32(&b,player->coins);}
    if (frame->show_props) {
        if (frame->stars) {hud_put_str(&b," STAR:");hud_put_u32(&b,frame->stars);}
        hud_put_str(&b," T:");hud_put_u32(&b,hud_trees_drawn);
        hud_put_str(&b," S:");hud_put_u32(&b,hud_signs_drawn);
        if (frame->show_chunks) {hud_put_str(&b," V:");hud_put_u32(&b,hud_chunks_drawn);}
    } else if (frame->show_rooms) {
        hud_put_str(&b," R:");hud_put_u32(&b,current_room);
        hud_put_str(&b," V:");hud_put_u32(&b,hud_rooms_drawn);
    }
    draw_text(2,213,b.data);
    hud_draw_hp_bar(player);
}

#else
void sm64ds_hud_init(void) {}
uint8_t sm64ds_hud_mode(void) { return 1u; }
void sm64ds_hud_set_mode(uint8_t mode) { (void)mode; }
void sm64ds_hud_cycle_mode(void) {}
void sm64ds_hud_draw_text(int x,int y,const char *text) { (void)x;(void)y;(void)text; }
void sm64ds_hud_draw_pause_menu(uint8_t selection,uint8_t exit_available) {
    (void)selection;(void)exit_available;
}
void sm64ds_hud_draw(const sm64ds_hud_frame_t *frame) { (void)frame; }
#endif
