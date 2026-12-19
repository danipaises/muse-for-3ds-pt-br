// Offline dispatch probes. The app source is included unmodified. No networking,
// credentials or SD files are used. The mock accepts outbound frames locally.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <xplat/noise/core/ClientSession.h>
#include <xplat/noise/core/MbedtlsCryptoBackend.h>
#include <xplat/noise/core/ServiceCodec.h>
using namespace musegadgets::noise::core;
struct NoCrypto {};
struct LocalSession {
    explicit LocalSession(NoCrypto&) {}
    bool HasOutboundWebSocketPayload() { return false; }
    bool isEstablished() { return false; }
    StatusWithSize WriteNextOutboundWebSocketPayload(...) { std::abort(); }
    StatusWithSize WriteHandshakeMessage1(...) { std::abort(); }
    StatusWithSize WriteHandshakeMessage3(...) { std::abort(); }
    Status ReadHandshakeMessage2(...) { std::abort(); }
    StatusWithSize StartOutboundApplicationRequest(...) { return {}; }
    StatusWithSize StartOutboundBodyChunk(...) { return {}; }
    StatusWithSize StartOutboundReset(...) { return {}; }
    ClientSessionInboundResult ProcessInboundWebSocketPayload(...) { std::abort(); }
};
static unsigned io_attempts;
static FILE* no_files(const char*,const char*) { ++io_attempts; return nullptr; }
#define MbedtlsCryptoBackend NoCrypto
#define ClientSession LocalSession
#define fopen no_files
#include "source/muse_link.cpp"
#undef fopen
#undef ClientSession
#undef MbedtlsCryptoBackend

extern "C" {
uint32_t net_now_ms(void) { static uint32_t tick=0; return ++tick; }
int net_tcp_connect(const char*,int,int) { return -1; }
void net_close(int) {}
int mbedtls_hardware_poll(void*,unsigned char* p,size_t n,size_t* out) {
    static int seq=0; memset(p,++seq,n); *out=n; return 0;
}
static int requests;
int https_request(const char*host,const char*method,const char*path,const char*const*headers,
                  const char*body,size_t,http_response_t*resp) {
    if(strcmp(host,"api.muse.ai")) std::abort();
    ++requests;
    const char *reply="{}";
    resp->status=200;
    if (!strcmp(path,"/fetch_vms") && !strcmp(method,"GET")) {
        if (!strcmp(headers[0],"Authorization: Bearer first")) resp->status=401;
        else if (!strcmp(headers[0],"Authorization: Bearer changed")) reply=R"({"vm_list":[
          {"vm_id":"other","default":true,"vm_auth_token":"wrong"},
          {"vm_id":"target","vm_auth_token":"selected"}]})";
        else std::abort();
    } else if (!strcmp(path,"/device_token/refresh") && !strcmp(method,"POST")) {
        if (!strstr(body,"gadget-123456")) std::abort();
        if (!strcmp(headers[0],"Authorization: Bearer hatch_refresh:second"))
            reply=R"({"payload":{"access_token":"changed","refresh_token":"replacement"}})";
        else resp->status=401;
    } else std::abort();
    resp->body=const_cast<char*>(reply);
    resp->body_len=strlen(reply);
    return 0;
}
void http_response_free(http_response_t*) {}
int http_url_encode(const char *value, char *out, size_t cap) {
    if (strcmp(value, "voice-reply")) std::abort();
    return snprintf(out, cap, "%s", value);
}
int tls_connect(tls_t*,int,const char*) { std::abort(); }
const char *tls_last_error(void) { return "stub"; }
void tls_close(tls_t*) {}
int ws_connect(ws_t*,tls_t*,const char*,const char*,const char*,int) { std::abort(); }
void ws_free(ws_t*) {}
int ws_send_binary(ws_t*,const uint8_t*,size_t) { std::abort(); }
int ws_send_ping(ws_t*) { std::abort(); }
int ws_recv(ws_t*,uint8_t*,size_t,int ms) { if (ms != 3) std::abort(); return 0; }
}
static int failures, done_count, transcript_seen;
static std::string final_text, received_audio;
static int audio_calls;
static void audio_reply(const uint8_t *data, size_t len) {
    ++audio_calls;
    received_audio = data ? std::string(reinterpret_cast<const char *>(data), len) : "";
}
static void check(const char *label,bool ok) {
    printf("%s %s\n",ok?"PASS":"FAIL",label);
    if(!ok) ++failures;
}
static void done(const char *s) { ++done_count; final_text=s; }
static void log_cb(const char *s) { if(strstr(s,"TRANSCRIPT_SENTINEL")) ++transcript_seen; }
static void event(Link* l,const char* s) { handle_event_line(l,s,strlen(s)); }
static void answer(Link* l,int64_t stream,int status,const char* body) {
    DecodedServiceFrame f{};
    f.kind=ServiceFrameKind::Response;
    f.stream_id=stream;
    f.response.status=status;
    f.response.end_body=true;
    f.response.body=ConstByteSpan(reinterpret_cast<const uint8_t*>(body),strlen(body));
    handle_frame(l,f);
}
static Link* fresh() {
    if(g_link) { muse_disconnect(); delete g_link; }
    g_link=new Link();
    g_link->connected=true;
    g_link->subscribed=true;
    g_link->status=MUSE_STATUS_READY;
    g_link->session=new LocalSession(g_link->crypto);
    g_cb = {};
    g_cb.on_reply_done=done;
    g_cb.on_log=log_cb;
    done_count=transcript_seen=0;
    final_text.clear();
    return g_link;
}
int main() {
    auto l=fresh();
    check("can start a simulated text turn",muse_send_chat("sample")==0);
    event(l,R"({"type":"event","event":"delta.text_append","payload":{"message_id":"one","text":"hello"}})");
    event(l,R"({"type":"event","event":"delta.message_done","payload":{"message_id":"one"}})");
    check("normal reply ends once with assembled text",done_count==1 && final_text=="hello" && !l->turn_active);
    event(l,R"({"type":"event","event":"message.assistant","payload":{"message_id":"one","display_text":"hello"}})");
    printf("  final callbacks for one ID = %d\n",done_count);
    check("a second final event for the same ID does not duplicate it",done_count==1);

    l=fresh();
    muse_send_chat("sample");
    event(l,R"({"type":"event","event":"delta.text_append","payload":{"message_id":"one","text":"a"}})");
    event(l,R"({"type":"event","event":"delta.text_append","payload":{"message_id":"two","text":"b"}})");
    check("different message IDs never share one reply buffer",l->turn_text!="ab");

    l=fresh();
    muse_new_side_chat();
    std::string first=l->chat_id;
    muse_send_chat("first");
    const auto old_id=l->next_stream_id-1;
    muse_new_side_chat();
    std::string second=l->chat_id;
    check("two new chat IDs differ",first!=second);
    std::string ack="{\"result\":{\"session_id\":\""+first+"\"}}";
    answer(l,old_id,200,ack.c_str());
    check("a delayed acknowledgment leaves the second chat selected",second==l->chat_id && l->chat_pending_new);

    l=fresh();
    muse_send_chat("first");
    const auto delayed=l->next_stream_id-1;
    muse_new_side_chat();
    muse_send_chat("second");
    answer(l,delayed,503,"");
    check("an old HTTP error leaves the next turn active",l->turn_active);

    l=fresh();
    muse_switch_chat("side","sample");
    answer(l,l->sub_stream,503,"");
    check("refused subscription exits ready or starts recovery",
          !l->connected || l->status!=MUSE_STATUS_READY || find_stream(l,l->sub_stream));

    l=fresh();
    l->turn_active=l->turn_voice=true;
    event(l,R"({"type":"event","event":"message.user","payload":{"display_text":"TRANSCRIPT_SENTINEL"}})");
    check("voice transcript stays out of link logs",transcript_seen==0);

    l=fresh();
    event(l,R"({"type":"event","event":"message.assistant","payload":{"message_id":"q","display_text":"Choose","widgets":[{"kind":"option","widget_id":"w","data":{"options":["Yes","No"]}}]}})");
    check("option widget available",muse_choices() && muse_choices()->count==2);
    event(l,R"({"type":"event","event":"widget.state_updated","payload":{}})");
    check("state update invalidates choices",!muse_choices());
    int16_t pcm[16000]={};
    check("voice starts asynchronously",muse_send_voice(pcm,16000)==0 && l->voice_data);
    for (int i=0;i<20 && l->voice_data;i++) pump_upload(l);
    check("voice upload finishes",!l->voice_data && l->voice_offset==32044);
    g_cb.on_reply_audio = audio_reply;
    event(l,R"({"type":"event","event":"delta.message_done","payload":{"message_id":"voice-reply","display_text":"Olá"}})");
    pump_reply_audio(l, net_now_ms());
    answer(l, l->tts_stream, 404, "unavailable");
    pump_reply_audio(l, net_now_ms());
    answer(l, l->tts_stream, 200, "audio fixture");
    check("voice turn delivers audio once after primary route returns 404",
          audio_calls == 1 && received_audio == "audio fixture" && muse_can_send());

    l=fresh();
    g_cb.on_reply_audio = audio_reply;
    muse_send_voice(pcm,16000);
    while (l->voice_data) pump_upload(l);
    event(l,R"({"type":"event","event":"message.assistant","payload":{"message_id":"voice-reply","display_text":"Olá"}})");
    pump_reply_audio(l, net_now_ms());
    auto stopped_audio = l->tts_stream;
    muse_cancel_turn();
    answer(l, stopped_audio, 200, "late audio");
    check("cancelled download cannot play late audio", audio_calls == 1 && muse_can_send());

    l=fresh();
    // Nonempty flags simulate loaded state. All file operations are mocked.
    l->vm_id[0]=l->token[0]=l->notary[0]='x';
    muse_disconnect();
    io_attempts=0;
    char err[128]={};
    muse_connect(err,sizeof(err));
    printf("  reconnect with all files absent reached: %s\n",err);
    check("disconnect then missing cookie requires sign-in before TCP",strcmp(err,"not signed in")==0);
    l->phase=Link::Phase::Handshake;
    l->phase_start=net_now_ms();
    check("handshake yields to input",muse_connect(err,sizeof(err))==MUSE_CONNECT_PENDING);
    l->phase_start-=15001;
    check("expired handshake resets connection",muse_connect(err,sizeof(err))<0 &&
          l->phase==Link::Phase::Session);
    std::string sample=R"({"node_id":"gadget-123456","access_token":"first","refresh_token":"hatch_refresh:second","preferred_vm_id":"target","sdk_token":"mgst_)";
    sample+=std::string(43,'A')+"\"}";
    check("malformed gadget state refused",muse_import("{}",1,1)<0);
    check("confirmed device import",!muse_import(sample.c_str(),1,1) && muse_has_credentials());
    check("existing pairing cannot be shadowed by LAN",muse_import("{\"session\":\"ABCDEFGHIJKLMNOP\"}",0,0)<0);

    check("read device without using web session",muse_connect(err,sizeof err)==MUSE_CONNECT_PENDING &&
          l->phase==Link::Phase::Fetch && requests==0);
    check("401 requests a refresh",muse_connect(err,sizeof err)==MUSE_CONNECT_PENDING &&
          l->phase==Link::Phase::Refresh);
    check("rotate and select the paired VM",muse_connect(err,sizeof err)==MUSE_CONNECT_PENDING &&
          muse_connect(err,sizeof err)==MUSE_CONNECT_PENDING && l->phase==Link::Phase::Dial &&
          !strcmp(l->vm_id,"target") && !strcmp(l->token,"selected"));
    char path[128];
    check("device upgrade URL has no bearer",!build_upgrade_path(l,path,sizeof path) &&
          !strcmp(path,"/v1/noise?vm_id=target"));
    Device saved{};
    check("replacement pair persisted",saved.load()==1 && !strcmp(saved.refresh,"replacement"));
    check("revoked refresh requires new approval",saved.rotate()==401);
    check("interrupted rename recovers last pairing",!rename("device.json","device.json.bak") &&
          saved.load()==1 && !strcmp(saved.refresh,"replacement"));
    check("forget removes device credentials",!Device::forget() && saved.load()==0);
    check("LAN never accepts a header as a session",muse_import("{\"session\":\"1234567890123456\\r\\nInjected\"}",0,0)<0);
    check("one-launch LAN session stays in memory",!muse_import("{\"session\":\"ABCDEFGHIJKLMNOP\"}",0,0) &&
          muse_has_credentials());
    memset(once,0,sizeof once);
    muse_disconnect(); delete g_link; g_link=nullptr;
    printf("link assertions failed: %d\n",failures);
    return failures?1:0;
}
