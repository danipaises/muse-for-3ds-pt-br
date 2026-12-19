#define main preview_main
#include "tools/ui_preview/preview.c"
#undef main
#include "source/ui.c"
#include <sys/stat.h>
#define KEY_LEFT (1u<<5)
#define KEY_L (1u<<9)
#define KEY_R (1u<<8)
#define KEY_START (1u<<3)
#define KEY_SELECT (1u<<2)
#define KEY_ZL (1u<<14)
#define KEY_TOUCH (1u<<20)
#define MUSE_PLATFORM_H
#define mkdir(...) 0
#define fopen(...) NULL
#define remove(...) 0
#define gfxInitDefault()
#define gfxExit()
#define platform_init()
#define hidScanInput()
typedef struct { int px,py; } touchPosition;
typedef int SwkbdState;
typedef int SwkbdButton;
#define swkbdInit(...)
#define swkbdSetHintText(...)
#define swkbdSetValidation(...)
#define swkbdSetButton(...)
#define swkbdInputText(...) 0
#define SWKBD_BUTTON_RIGHT 1
#define hidTouchRead(t) (*(t) = (touchPosition){0,0})
static int frame=0,fail=0,uploads=0,starts=0;
static u32 inputs[8];
static int frames = 4;
static int aptMainLoop(void) { return ++frame <= frames; }
static u32 hidKeysHeld(void) { return inputs[frame]; }
static u32 hidKeysDown(void) { return inputs[frame] & ~inputs[frame-1]; }
static u32 hidKeysUp(void) { return inputs[frame-1] & ~inputs[frame]; }

typedef int APT_HookType, aptHookCookie;
enum {APTHOOK_ONSUSPEND,APTHOOK_ONSLEEP,APTHOOK_ONRESTORE,APTHOOK_ONWAKEUP};
#define aptHook(...)
#define aptUnhook(...)
// PTMU battery service used by main.c's battery_poll().
typedef int Result;
#define R_FAILED(r) ((r) < 0)
#define R_SUCCEEDED(r) ((r) >= 0)
static int ptmuInit(void){return 0;}
static void ptmuExit(void){}
static int PTMU_GetBatteryLevel(u8 *l){*l=4;return 0;}
static int PTMU_GetBatteryChargeState(u8 *c){*c=0;return 0;}
#define swkbdSetInitialText(...)
#define main muse_main
#include "source/main.c"
#undef main
void speech_stop(void){}
void speech_pump(void){}
int speech_toggle(const char*t){return 0;}
int speech_play_mp3(const uint8_t *p,size_t n){return -1;}
int speech_active(void){return 0;}
float speech_level(void){return 0;}
void speech_set_volume(unsigned v){}
int avatar_forget(void){return 0;}
int muse_forget(void){return 0;}
void muse_forget_memory(void){}
int muse_has_credentials(void){return 1;}
int muse_busy(void){return 0;}
int muse_can_send(void){return g_ui.status==MUSE_STATUS_READY;}
const muse_choices_t *muse_choices(void){return NULL;}
int muse_select(int i,char*b,size_t n){return -1;}
const char *muse_active_chat_title(void){return "main";}
int voice_init(void){return 0;}
void voice_shutdown(void){}
int voice_record_start(void){starts++; return 0;}
int voice_record_pump(float *level,unsigned *ms){*level=0;*ms=500;return 1;}
const int16_t *voice_record_stop(size_t *samples){static int16_t silence[8182];*samples=8182;return silence;}
int motion_init(void){return 0;}
void motion_shutdown(void){}
int motion_poll(unsigned now,int r){return -1;}
void avatar_init(void){}
int avatar_show_local(int e){return -1;}
void muse_avatar_set_revision(int64_t t){}
void avatar_on_connected(const char*v){}
void avatar_on_fetched(const uint8_t*j,size_t n,int64_t t){}
int net_init(void){return 0;}
void net_exit(void){}
uint32_t net_now_ms(void){return 500*frame;}
void setup_stop(setup_view *v){v->screen=SETUP_MENU;}
int setup_start(setup_view *v,uint32_t now){v->screen=SETUP_WAIT;return 0;}
int setup_accept(setup_view *v,int save){return 0;}
int setup_poll(setup_view *v,uint32_t now){return 0;}
void muse_link_set_callbacks(const muse_callbacks_t *cb){}
int muse_cookie_load(char *out,size_t cap){return 1;}
int muse_connect(char*err,size_t cap){on_status(MUSE_STATUS_READY,"online");return 0;}
void muse_disconnect(void){}
int muse_list_chats(void){return 0;}
int muse_send_chat(const char*t){return 0;}
int muse_fetch_avatar(void){return 0;}
const char *muse_vm_id(void){return "";}
const char *muse_active_chat_id(void){return "";}
int muse_active_is_side(void){return 0;}
int muse_switch_chat(const char*id,const char*t){return 0;}
int muse_new_side_chat(void){return 0;}
static int logout_test;
int muse_poll(int timeout) {
    if (logout_test && frame == 1) {
        ui_history_push(0,"account-A-placeholder");
        ui_stream_begin();
        ui_stream_append("account-A-partial");
        g_chat_n=1;
        strcpy(g_chat_items[0].title,"account-A");
        ui_chats_set(g_chat_items,1,0,1);
    }
    return 0;
}
void muse_cancel_turn(void){}
int muse_send_voice(const int16_t *pcm,size_t samples) {
    ++uploads;
    printf("voice send attempt frame=%d L-held=%d picker-open=%d result=%d\n",frame,!!(hidKeysHeld()&KEY_L),ui_chat_picker_is_open(),-fail);
    return -fail;
}
int main(int argc,char**argv) {
   const char *mode = argc>1 ? argv[1] : "picker";
   if (!strcmp(mode,"setup")) {
       setup_view *v=&g_ui.setup;
       setup_input(KEY_A,0);
       if (v->option!=SETUP_GADGET || v->screen!=SETUP_WAIT) return 1;
       setup_input(KEY_B,1);
       if (v->screen!=SETUP_MENU) return 1;
       setup_input(KEY_DOWN,2);
       setup_input(KEY_A,3);
       if (v->option!=SETUP_LAN || v->screen!=SETUP_WAIT) return 1;
       setup_input(KEY_B,4);
       setup_input(KEY_DOWN,5);
       setup_input(KEY_A,6);
       if (v->option!=SETUP_SD || v->screen!=SETUP_CARD) return 1;
       puts("PASS three setup options and back navigation");
       setup_input(KEY_B,7);
       for (int j=0;j<3;j++) {
           int y=54+57*j;
           ui_set_rotation(0);
           if (ui_setup_tap(v,100,y)!=j) return 1;
           ui_set_rotation(1);
           if (ui_setup_tap(v,y+40,139)!=j) return 1;
           ui_set_rotation(2);
           if (ui_setup_tap(v,319-y-40,100)!=j) return 1;
       }
       puts("PASS all setup touch targets rotate with the screen");
       return 0;
   }
   if (!strcmp(mode,"fallback")) {
       resume_side=1;
       strcpy(draft,"side draft");
       on_chat_changed("","Main chat",0);
       if (!draft[0] || !resume_side) return 1;
       g_ui.connected=1;
       ui_history_push(0,"side message");
       on_chat_changed("","Main chat",0);
       if (draft[0] || resume_side || s_hist_n) return 1;
       puts("PASS deleted side chat cannot transfer its draft to main");
       return 0;
   }
   if (!strcmp(mode,"touch")) {
       if (!ui_init()) return 1;
       ui_state_t st;
       memset(&st,0,sizeof st);
       st.status=MUSE_STATUS_READY;
       st.connected=1;
       ui_draw(&st,0);
       input_chips_t ch;
       input_chip_layout(&ch);
       if (!ch.have_chats || !ch.have_talk) return 1;
       float cy=chat_view_h()+INPUT_BAR_GAP+INPUT_BAR_H/2;
       // The left side of the pill still opens the composer.
       ui_handle_touch(1,0,0,60,cy);
       ui_handle_touch(0,0,1,0,0);
       if (!ui_take_input_tap() || ui_take_chats_tap() || ui_touch_talk_held()) return 1;
       // Tapping "B chats" queues one picker-open request.
       ui_handle_touch(1,0,0,ch.chats.x+ch.chats.w/2,cy);
       if (!s_touch_chats) return 1;
       ui_handle_touch(0,0,1,0,0);
       if (!ui_take_chats_tap() || ui_take_chats_tap()) return 1;
       // Sliding off the chip cancels the tap.
       ui_handle_touch(1,0,0,ch.chats.x+ch.chats.w/2,cy);
       ui_handle_touch(0,1,0,ch.chats.x-60,cy);
       ui_handle_touch(0,0,1,0,0);
       if (ui_take_chats_tap()) return 1;
       // Holding "L/R talk" stays held until the finger lifts.
       ui_handle_touch(1,0,0,ch.talk.x+ch.talk.w/2,cy);
       if (!ui_touch_talk_held()) return 1;
       ui_handle_touch(0,1,0,ch.talk.x+ch.talk.w/2,cy);
       if (!ui_touch_talk_held()) return 1;
       ui_handle_touch(0,0,1,0,0);
       if (ui_touch_talk_held()) return 1;
       puts("PASS input bar chips: A tap, B chats tap/cancel, L/R talk hold");
       return 0;
   }
   fail=!strcmp(mode,"failure");
   logout_test=!strcmp(mode,"logout");
   int normal=!strcmp(mode,"normal");
   if(logout_test) {
       frames=6;
       inputs[2]=KEY_Y;
       inputs[3]=KEY_UP;
       inputs[4]=KEY_A;
       inputs[6]=KEY_A;
   }
   else {
       inputs[1]=KEY_L;
       if(!normal && !fail) inputs[2]=KEY_L|KEY_B;
       if(!normal) inputs[3]=inputs[4]=KEY_L;
   }
   muse_main(0,NULL);
   if(logout_test) {
       printf("  sign-in=%d history=%d stream=%d picker rows cached by main=%d\n",
           g_ui.signin_active,s_hist_n,s_stream_on,g_chat_n);
   } else {
       printf("  starts=%d upload attempts=%d thinking=%d waiting for voice=%d\n",
           starts,uploads,g_ui.status==MUSE_STATUS_THINKING,g_voice_turn);
   }
   int ok=logout_test ? g_ui.signin_active && !s_hist_n && !s_stream_on && !g_chat_n
        : normal ? uploads==1 && starts==1
        : fail ? starts==2 && uploads==1
        : uploads==0;
   printf("%s %s\n",ok?"PASS":"FAIL",logout_test?"confirmed settings disconnect clears account UI":normal?"physical release sends once":fail?"can record again after immediate send error":"B while holding L does not send");
   return ok?0:1;
}
