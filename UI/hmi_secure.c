#include "hmi_dgus.h"
#include "hmi_gui.h"
#include "hmi_single_axis.h"
#include <string.h>
#include <limits.h>
static const uint16_t actions[HMI_SECURE_ACTIONS] = {
    HMI_KEY_BACK,HMI_KEY_RECORD_FINISH,HMI_GUI_OPERATIONS,HMI_GUI_FILES,
    HMI_GUI_HOME,HMI_GUI_SMALL,HMI_GUI_MEDIUM,HMI_GUI_LARGE,
    HMI_GUI_START,HMI_GUI_START_YES,HMI_GUI_BACK,
    HMI_GUI_REFRESH,HMI_GUI_FILE_PREV,HMI_GUI_FILE_NEXT,
    HMI_GUI_FILE_0,HMI_GUI_FILE_1,HMI_GUI_FILE_2,
    HMI_GUI_USE_FILE,HMI_GUI_DELETE,HMI_GUI_DELETE_YES,
    0x70U,0x71U,0x72U,0x73U,0x74U,0x75U,0x76U,0x77U,0x78U,0x79U,0x7AU,0x7BU};
_Static_assert(GUI_SECURE_BLOCK_WORDS*2U+6U<=DGUS_MAX_BODY,"Tagged read reply exceeds DGUS parser body");
static void Word(uint8_t *p,uint16_t v) {p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static void Dword(uint8_t *p,uint32_t v) {Word(p,(uint16_t)(v>>16));Word(p+2,(uint16_t)v);}
static uint32_t Get32(const uint8_t *p) {return ((uint32_t)Dgus_GetWord(p)<<16)|Dgus_GetWord(p+2);}
static void Packet(uint8_t p[24],uint16_t action,const uint32_t session[4],uint32_t permit)
{
    Word(p,HMI_SECURE_VERSION);Word(p+2,action);
    for(unsigned i=0;i<4;i++)Dword(p+4+4*i,session[i]);
    Dword(p+20,permit);
}
unsigned HmiSecure_ActionIndex(uint16_t action)
{
    for(unsigned i=0;i<HMI_SECURE_ACTIONS;i++)if(actions[i]==action)return i;
    return HMI_SECURE_ACTIONS;
}
uint16_t HmiSecure_Slab(uint16_t action,bool press)
{return (uint16_t)(0x6000U+action*0x20U+(press?0x10U:0U));}
static bool NewSession(HmiDgus *h)
{
    HmiSecure *s=&h->secure;uint32_t nonce[4]={0};
    bool ok=s->entropy && s->entropy(s->entropy_context,nonce);
    uint32_t any=nonce[0]|nonce[1]|nonce[2]|nonce[3];
    ok=ok && any && memcmp(nonce,s->session,sizeof(nonce));
    s->observed_page_valid=false;s->navigation_changed=false;
    s->link_count=0;s->link_count_dirty=true;
    s->entropy_ok=ok;s->permit=1;s->probe=0;s->probe_pending=false;s->probe_written=false;s->probe_read_sent=false;
    s->pressed_action=0;s->pressed_permit=0;s->publication_ready=false;
    s->guard_written=s->probe_matched=s->guard_matched=false;
    s->config_ready=s->config_failed=s->config_pending=s->config_have_read=s->config_write_sent=false;
    s->read_pending=s->read_confirmed=s->commit_written=false;s->verify_cursor=s->slab_cursor=0;
    s->page_sent=s->page_pending=s->page_verified=false;
    s->page_seed_written=s->page_seed_verified=s->page_triggered=s->page_proof_read_sent=false;
    s->slab_written=false;
    h->gui_connected=false;h->exposed=false;
    if(ok)memcpy(s->session,nonce,sizeof(nonce));
    /* Retain last issued nonce on failure, so a later retry cannot reuse it. */
    return ok;
}
void HmiDgus_InitSecure(HmiDgus *h,bool crc,HmiEntropy entropy,void *context)
{
    HmiDgus_Init(h,crc);if(!h)return;
    h->secure.enabled=true;h->secure.entropy=entropy;h->secure.entropy_context=context;
    (void)NewSession(h);
}
void HmiSecure_Invalidate(HmiDgus *h)
{
    HmiSecure *s=&h->secure;
    s->pressed_action=0;s->pressed_permit=0;s->publication_ready=false;
    s->read_pending=s->read_confirmed=s->commit_written=false;s->verify_cursor=s->slab_cursor=0;
    s->page_sent=s->page_pending=s->page_verified=false;
    s->page_seed_written=s->page_seed_verified=s->page_triggered=s->page_proof_read_sent=false;
    s->slab_written=false;
    if(s->permit==UINT32_MAX){(void)NewSession(h);return;}
    ++s->permit;
}
void HmiSecure_Disconnect(HmiDgus *h)
{
    /* No journal, flash epoch, tick or UID fallback: every link session gets fresh HW entropy. */
    (void)NewSession(h);
}
void HmiDgus_SecureBind(HmiDgus *h,const void *context,size_t bytes,uint32_t allowed)
{
    if(!h || !h->secure.enabled)return;
    HmiSecure *s=&h->secure;
    if(!context || bytes>sizeof(s->context))
    {s->entropy_ok=false;h->exposed=false;h->gui_connected=false;return;}
    if(bytes!=s->context_bytes || memcmp(s->context,context,bytes) || allowed!=s->allowed)
    {
        HmiDgus_Invalidate(h);memcpy(s->context,context,bytes);s->context_bytes=bytes;s->allowed=allowed;
    }
}
static int Find(HmiSecure *s,const uint32_t session[4],uint32_t permit,uint16_t action)
{
    for(unsigned i=0;i<HMI_SECURE_CACHE;i++)if(s->cache[i].used && s->cache[i].permit==permit &&
        s->cache[i].action==action && !memcmp(s->cache[i].session,session,16))return (int)i;
    return -1;
}
static unsigned Add(HmiSecure *s,uint16_t action)
{
    unsigned i=s->victim,n;
    for(n=0;n<HMI_SECURE_CACHE;n++,i=(i+1)%HMI_SECURE_CACHE)
        if(!s->cache[i].used || s->cache[i].state!=HMI_REPLY_QUEUED)break;
    if(n==HMI_SECURE_CACHE)return HMI_SECURE_CACHE;
    /* At most one UI business command is in flight; pinned QUEUED entries are not evicted. */
    s->victim=(i+1)%HMI_SECURE_CACHE;
    s->cache[i]=(HmiCachedReply){.permit=s->permit,.action=action,.used=true,
        .state=HMI_REPLY_RECEIVED,.result=ARM_OK};
    memcpy(s->cache[i].session,s->session,16);return i;
}
static void ProbeMatched(HmiDgus *h)
{
    HmiSecure *s=&h->secure;
    if(!s->probe_matched || !s->guard_matched)return;
    if(!s->probe_pending)return; /* Duplicate replies do not advance the indicator. */
    ++s->link_count;s->link_count_dirty=true;
    s->probe_pending=false;s->probe_written=false;s->probe_read_sent=false;
    h->last_gui_ms=h->parser.last_byte_ms;
    if(!h->gui_connected)
    {HmiDgus_Invalidate(h);h->gui_connected=true;h->pending_gui=HMI_GUI_HELLO;}
}
bool HmiSecure_Receive(HmiDgus *h,const DgusFrame *f)
{
    HmiSecure *s=&h->secure;
    if(f->recovered || f->command!=0x83){++h->stale_events;return false;}
    if(f->vp==HMI_SECURE_VP_PAGE_NOW)
    {
        /* Advisory only: may revoke, never authorizes a page or action. */
        if(s->local_navigation && f->words==2) {
            uint16_t page=Dgus_GetWord(f->data);
            if(!s->observed_page_valid || page!=s->observed_page || Dgus_GetWord(f->data+2)!=0) {
                HmiSingle_Close();HmiCascade_Close();
                HmiDgus_Invalidate(h);
                s->observed_page=page;s->observed_page_valid=page<48U && Dgus_GetWord(f->data+2)==0;
                s->navigation_changed=s->observed_page_valid;
            }
        }
        ++h->stale_events;
        return false; /* Fresh tagged proof is still mandatory. */
    }
    if(f->vp==HMI_SECURE_VP_PAGE_PROOF && f->words==HMI_SECURE_WORDS && s->page_pending)
    {
        uint8_t marker[20];
        for(unsigned i=0;i<4;i++)Dword(marker+4*i,s->session[i]);
        Dword(marker+16,s->permit);
        if(!memcmp(f->data,marker,sizeof(marker)) &&
           Dgus_GetWord(f->data+20)==s->picture && Dgus_GetWord(f->data+22)==0)
        {s->page_verified=true;s->page_pending=false;return true;}
        ++h->bad_events;HmiDgus_Invalidate(h);return false;
    }
    if(f->vp==HMI_SECURE_VP_SYSTEM_CONFIG && f->words==2 && s->config_pending)
    {
        s->config_pending=false;
        uint8_t d0=f->data[3];
        if(((d0&0x80U)!=0)!=h->parser.crc)
        {s->config_failed=true;++h->bad_events;HmiDgus_Invalidate(h);return false;}
        if(!s->config_have_read)
        {
            memcpy(s->config_original,f->data,4);s->config_have_read=true;
            s->config_write[0]=0x5a;s->config_write[1]=s->config_write[2]=0;
            s->config_write[3]=(uint8_t)((d0&~0x40U)|0x10U);
            if(d0&0x10U)s->config_ready=true;
        }
        else if(s->config_write_sent)
        {
            /* Read-only CRC/load/mode/sensitivity and all writable audio/standby/orientation bits stay unchanged. */
            s->config_ready=(d0&0x10U)!=0 && (d0&0xAFU)==(s->config_original[3]&0xAFU) &&
                f->data[1]==s->config_original[1] && f->data[2]==s->config_original[2];
            if(!s->config_ready){s->config_failed=true;++h->bad_events;HmiDgus_Invalidate(h);}
        }
        return s->config_ready;
    }
    if(f->vp==HMI_SECURE_VP_PROBE && f->words==HMI_SECURE_WORDS)
    {
        uint8_t expected[24];Packet(expected,HMI_GUI_HEARTBEAT,s->session,s->expected_probe);
        if(s->entropy_ok && s->probe_pending && !memcmp(f->data,expected,24))
        {
            s->probe_matched=true;ProbeMatched(h);return true;
        }
        ++h->stale_events;return false;
    }
    if(f->vp==HMI_SECURE_VP_GUARD && f->words==HMI_SECURE_WORDS && s->probe_pending)
    {
        uint8_t expected[24];Packet(expected,HMI_GUI_HELLO,s->session,0);
        if(!memcmp(f->data,expected,24))
        {s->guard_matched=true;ProbeMatched(h);return true;}
        /* The guard is written once per session, never refreshed by heartbeat.
         * Screen XRAM reset therefore revokes the session instead of silently repairing it. */
        ++h->stale_events;HmiDgus_BeginRecovery(h);return false;
    }
    if(s->read_pending && f->vp==s->read_vp && f->words==s->read_words)
    {
        if(!memcmp(f->data,s->read_expected,2U*f->words))
        {s->read_pending=false;s->read_confirmed=true;return true;}
        /* A dropped write/old file label cannot acquire the next permit. Republish everything. */
        if(f->vp==HMI_SECURE_VP_REPLY)
        {s->reply_entry=s->reply_ack_entry;s->reply_pending=true;}
        ++h->bad_events;HmiDgus_Invalidate(h);return false;
    }
    if(f->vp!=HMI_SECURE_VP_REQUEST || f->words!=HMI_SECURE_WORDS || Dgus_GetWord(f->data)!=HMI_SECURE_VERSION)
    {++h->bad_events;return false;}
    uint16_t wire=Dgus_GetWord(f->data+2),action=wire&0x3FFFU;
    uint32_t nonce[4];for(unsigned i=0;i<4;i++)nonce[i]=Get32(f->data+4+4*i);
    uint32_t permit=Get32(f->data+20);
    unsigned index=HmiSecure_ActionIndex(action);
    if(index>=HMI_SECURE_ACTIONS || (wire&(HMI_SECURE_PRESS|HMI_SECURE_QUERY))==(HMI_SECURE_PRESS|HMI_SECURE_QUERY))
    {++h->bad_events;return false;}
    int found=Find(s,nonce,permit,action);
    if(!(wire&HMI_SECURE_PRESS) && found>=0)
    {s->reply_entry=(unsigned)found;s->reply_pending=true;return true;}
    if(wire&HMI_SECURE_QUERY)
    {
        s->unknown_reply=(HmiCachedReply){.permit=permit,.action=action,.state=HMI_REPLY_UNKNOWN,.result=ARM_NOT_READY};
        memcpy(s->unknown_reply.session,nonce,16);s->unknown_pending=true;
        ++h->stale_events;return false; /* Unknown never means permission to reissue. */
    }
    if(!s->entropy_ok || !h->gui_connected || !h->exposed || !permit || permit!=s->permit ||
        memcmp(nonce,s->session,16) || h->pending_stop)
    {++h->stale_events;return false;}
    if(wire&HMI_SECURE_PRESS)
    {s->pressed_action=action;s->pressed_permit=permit;return true;}
    if(s->pressed_action!=action || s->pressed_permit!=permit)
    {++h->stale_events;return false;}
    unsigned entry=Add(s,action);
    if(entry>=HMI_SECURE_CACHE)
    {++h->bad_events;HmiDgus_BeginRecovery(h);return false;} /* Fail closed if the pending-count invariant is broken. */
    bool allowed=(s->allowed&(1UL<<index))!=0;
    bool busy=h->pending_gui || h->pending_key || s->have_active;
    /* Consume BEFORE applying business gates, including BUSY/rejection. Never retry it as new work. */
    HmiDgus_Invalidate(h);
    s->active_entry=entry;s->have_active=true;s->reply_entry=entry;s->reply_pending=true;
    if(!allowed || busy)
    {
        s->cache[entry].state=HMI_REPLY_REJECTED;s->cache[entry].result=busy?ARM_QUEUE_FULL:ARM_NOT_READY;
        s->have_active=false;return true;
    }
    h->pending_gui=action;
    return true;
}
void HmiDgus_SecureActionResult(HmiDgus *h,bool accepted,uint32_t ticket,ArmResult result)
{
    if(!h || !h->secure.enabled || !h->secure.have_active)return;
    HmiSecure *s=&h->secure;unsigned i=s->active_entry;HmiCachedReply *r=&s->cache[i];
    r->ticket=ticket;r->result=result;r->verified=false;
    r->state=!accepted || result!=ARM_OK?HMI_REPLY_REJECTED:(ticket?HMI_REPLY_QUEUED:HMI_REPLY_APPLIED);
    s->reply_entry=i;s->reply_pending=true;s->have_active=false;
}
void HmiDgus_SecureCommandResult(HmiDgus *h,uint32_t ticket,ArmResult result,bool dispatched)
{
    if(!h || !h->secure.enabled || !ticket)return;
    HmiSecure *s=&h->secure;
    for(unsigned i=0;i<HMI_SECURE_CACHE;i++)if(s->cache[i].used && s->cache[i].ticket==ticket)
    {
        s->cache[i].state=dispatched?HMI_REPLY_DISPATCHED:HMI_REPLY_CANCELLED;s->cache[i].result=result;s->cache[i].verified=false;
        s->reply_entry=i;s->reply_pending=true;return;
    }
}
static bool Send(HmiDgus *h,uint16_t vp,const uint8_t *data,size_t bytes,HmiWrite write,void *context)
{
    uint8_t frame[DGUS_MAX_FRAME];size_t n=Dgus_Write(frame,sizeof(frame),h->parser.crc,vp,data,bytes);
    if(!n || !write(context,frame,n)){++h->tx_failures;return false;}return true;
}
void HmiDgus_SecureService(HmiDgus *h,uint32_t now,HmiWrite write,void *context)
{
    if(!h || !h->secure.enabled || !write)return;
    HmiSecure *s=&h->secure;s->now_ms=now;
    if(s->link_count_dirty) {
        uint8_t indicator[2];Word(indicator,s->link_count);
        if(Send(h,HMI_SECURE_VP_LINK_COUNT,indicator,2,write,context)) {
            s->link_count_written=s->link_count;s->link_count_dirty=false;
        }
    }
    if(s->reply_pending)
    {
        HmiCachedReply *r=&s->cache[s->reply_entry];uint8_t data[28];
        Packet(data,r->action,r->session,r->permit);Word(data+24,(uint16_t)r->state);Word(data+26,(uint16_t)r->result);
        if(Send(h,HMI_SECURE_VP_REPLY,data,sizeof(data),write,context))
        {
            s->reply_pending=false;
            if(!r->verified)
            {
                s->reply_ack_entry=s->reply_entry;s->reply_needs_verify=true;
                memcpy(s->reply_expected,data,sizeof(data));h->exposed=false;
            }
        }
    }
    if(s->unknown_pending)
    {
        HmiCachedReply *r=&s->unknown_reply;uint8_t data[28];
        Packet(data,r->action,r->session,r->permit);Word(data+24,(uint16_t)r->state);Word(data+26,(uint16_t)r->result);
        if(Send(h,HMI_SECURE_VP_REPLY,data,sizeof(data),write,context))s->unknown_pending=false;
    }
    if(!s->stop_written || (uint32_t)(now-s->stop_written_ms)>=HMI_SECURE_PROBE_MS)
    {
        uint8_t stop[24];const uint32_t zero[4]={0};Packet(stop,HMI_KEY_SOFT_STOP,zero,0);
        if(Send(h,HmiSecure_Slab(HMI_KEY_SOFT_STOP,false),stop,24,write,context))
        {s->stop_written=true;s->stop_written_ms=now;}
    }
    /* Official DGUSII Guide V2.921 System_Config 0080 (printed p52):
     * read first, enable only automatic upload (D0.4), preserve other settings,
     * D3=5A one-shot write; D2/D1 read-only and written 0. No CFG/LCD timing change. */
    if(!s->config_ready)
    {
        if(s->config_failed)return;
        if(s->config_have_read && !s->config_write_sent)
        {
            if(!Send(h,HMI_SECURE_VP_SYSTEM_CONFIG,s->config_write,4,write,context))return;
            s->config_write_sent=true;s->config_pending=false;
        }
        if(!s->config_pending || (uint32_t)(now-s->config_read_ms)>=HMI_SECURE_READ_TIMEOUT_MS)
        {
            uint8_t frame[16];size_t n=Dgus_Read(frame,sizeof(frame),h->parser.crc,HMI_SECURE_VP_SYSTEM_CONFIG,2);
            if(n && write(context,frame,n)){s->config_pending=true;s->config_read_ms=now;}
        }
        return;
    }
    if(s->local_navigation && (!s->observed_page_valid ||
       (uint32_t)(now-s->navigation_poll_ms)>=100U)) {
        uint8_t frame[16];size_t n=Dgus_Read(frame,sizeof(frame),h->parser.crc,HMI_SECURE_VP_PAGE_NOW,2);
        if(n && write(context,frame,n))s->navigation_poll_ms=now;
    }
    if(!s->entropy_ok)return;
    if(!s->guard_written)
    {
        uint8_t guard[24];Packet(guard,HMI_GUI_HELLO,s->session,0);
        if(!Send(h,HMI_SECURE_VP_GUARD,guard,24,write,context))return;
        s->guard_written=true;
    }
    if(s->probe_pending && (uint32_t)(now-s->last_probe_ms)>=HMI_GUI_LINK_TIMEOUT_MS)
    {HmiDgus_BeginRecovery(h);return;}
    if(!s->probe_pending && (!h->gui_connected || (uint32_t)(now-s->last_probe_ms)>=HMI_SECURE_PROBE_MS))
    {
        if(s->probe==UINT32_MAX){HmiDgus_BeginRecovery(h);return;}
        s->expected_probe=++s->probe;s->probe_pending=true;s->probe_written=false;s->probe_read_sent=false;s->last_probe_ms=now;
        s->probe_matched=s->guard_matched=false;
    }
    if(s->probe_pending && !s->probe_written)
    {
        uint8_t data[24];Packet(data,HMI_GUI_HEARTBEAT,s->session,s->expected_probe);
        if(!Send(h,HMI_SECURE_VP_PROBE,data,24,write,context))return;
        s->probe_written=true;
    }
    if(s->probe_pending && (!s->probe_read_sent || (uint32_t)(now-s->probe_read_ms)>=HMI_SECURE_READ_TIMEOUT_MS))
    {
        /* Reads may be repeated; only the one outstanding nonce/probe can refresh liveness. */
        uint8_t frame[16];size_t n=Dgus_Read(frame,sizeof(frame),h->parser.crc,HMI_SECURE_VP_PROBE,HMI_SECURE_WORDS);
        if(!n || !write(context,frame,n))return;
        n=Dgus_Read(frame,sizeof(frame),h->parser.crc,HMI_SECURE_VP_GUARD,HMI_SECURE_WORDS);
        if(n && write(context,frame,n)){s->probe_read_sent=true;s->probe_read_ms=now;}
    }
}
static bool Verify(HmiDgus *h,uint16_t vp,const uint8_t *data,uint8_t words,HmiWrite write,void *context)
{
    HmiSecure *s=&h->secure;
    if(s->read_confirmed){s->read_confirmed=false;return true;}
    if(s->read_pending && (uint32_t)(s->now_ms-s->read_sent_ms)<HMI_SECURE_READ_TIMEOUT_MS)return false;
    uint8_t frame[16];size_t n=Dgus_Read(frame,sizeof(frame),h->parser.crc,vp,words);
    if(n && write(context,frame,n))
    {
        s->read_pending=true;s->read_vp=vp;s->read_words=words;
        memcpy(s->read_expected,data,2U*words);s->read_sent_ms=s->now_ms;
    }
    return false;
}
bool HmiDgus_SecurePublish(HmiDgus *h,const char text[][64],const uint16_t status[32],HmiWrite write,void *context)
{
    HmiSecure *s=&h->secure;
    if(!s->enabled)return true;
    if(!s->entropy_ok || !h->gui_connected || !s->context_bytes)return false;
    if(s->reply_pending)return false;
    if(s->reply_needs_verify)
    {
        if(Verify(h,HMI_SECURE_VP_REPLY,s->reply_expected,14,write,context))
        {
            s->cache[s->reply_ack_entry].verified=true;s->reply_needs_verify=false;
        }
        return false; /* A new ordinary request requires the previous response to exist on screen. */
    }
    if(s->publication_ready){h->exposed=true;return true;}
    uint8_t data[84];
    /* Fresh identity and visible content share one read/write frame. A separate
     * commit block alone cannot disambiguate delayed same-label read replies. */
    for(unsigned i=0;i<4;i++)Dword(data+4*i,s->session[i]);
    Dword(data+16,s->permit);
    if(s->verify_cursor<GUI_TEXT_FIELDS)
    {
        HmiDgus_EncodeText(text[s->verify_cursor],data+20);
        if(Verify(h,(uint16_t)(GUI_SECURE_VP_TEXT-10U+s->verify_cursor*GUI_SECURE_TEXT_STRIDE),data,GUI_SECURE_BLOCK_WORDS,write,context))++s->verify_cursor;
        return false;
    }
    if(s->verify_cursor==GUI_TEXT_FIELDS)
    {
        for(unsigned i=0;i<32;i++)Word(data+20+2*i,status[i]);
        if(Verify(h,GUI_SECURE_VP_STATUS-10U,data,GUI_SECURE_BLOCK_WORDS,write,context))++s->verify_cursor;
        return false;
    }
    Packet(data,0x76,s->session,s->permit);
    if(!s->commit_written)
    {if(Send(h,HMI_SECURE_VP_COMMIT,data,24,write,context))s->commit_written=true;return false;}
    if(s->verify_cursor==GUI_TEXT_FIELDS+1)
    {if(Verify(h,HMI_SECURE_VP_COMMIT,data,HMI_SECURE_WORDS,write,context))++s->verify_cursor;return false;}
    if(!s->page_verified)
    {
        /* Official DGUSII V2.921: system variables are shared VP RAM; FE08 can
         * copy VP0014/0015 into a tagged destination, D4 can trigger a keying
         * control. This documented combination is an integration assumption,
         * not a claim of real-screen validation. Every native page needs the
         * unique E0 helper: SOURCE0014, TARGET574A, LEN4, no page switch.
         * Missing helper, unsupported system-VP copy, busy GUI or any loss keeps
         * ordinary permission closed. No untagged PIC_Now response is trusted. */
        s->picture=status[3]==GUI_NORMAL ? status[2] : (uint16_t)(status[3]+1U);
        if(s->local_navigation) {
            if(!s->observed_page_valid || s->navigation_changed)return false;
            s->picture=s->requested_picture;
            if(s->picture>=48U)return false;
        } else if(s->picture>8U)return false;
        if(!s->page_sent)
        {
            uint8_t page[4]={0x5a,0x01,0,0};Word(page+2,s->picture);
            if((!s->local_navigation || s->picture!=s->observed_page) &&
               !Send(h,HMI_SECURE_VP_PAGE_SET,page,4,write,context))return false;
            s->page_sent=true;
        }
        /* Initialize identity and poisoned result in one frame, then verify it
         * BEFORE the helper can overwrite the result. Old result bytes cannot
         * acquire a fresh identity even if this seed frame was lost. */
        for(unsigned i=0;i<4;i++)Dword(data+4*i,s->session[i]);
        Dword(data+16,s->permit);memset(data+20,0xff,4);
        if(!s->page_seed_written)
        {
            if(!Send(h,HMI_SECURE_VP_PAGE_PROOF,data,24,write,context))return false;
            s->page_seed_written=true;s->page_seed_started_ms=s->now_ms;
        }
        if(!s->page_seed_verified)
        {
            if((uint32_t)(s->now_ms-s->page_seed_started_ms)>=HMI_SECURE_PAGE_TIMEOUT_MS)
            {++h->bad_events;HmiDgus_Invalidate(h);return false;}
            if(Verify(h,HMI_SECURE_VP_PAGE_PROOF,data,HMI_SECURE_WORDS,write,context))
                s->page_seed_verified=true;
            return false;
        }
        if(!s->page_triggered)
        {
            const uint8_t trigger[]={0x5a,0xa5,0,4,0xff,HMI_SECURE_PAGE_HELPER_KEY,0,1};
            if(!Send(h,HMI_SECURE_VP_TOUCH_SIM,trigger,sizeof(trigger),write,context))return false;
            s->page_triggered=true;s->page_pending=true;s->page_sent_ms=s->now_ms;
            return false;
        }
        uint32_t elapsed=(uint32_t)(s->now_ms-s->page_sent_ms);
        if(elapsed>=HMI_SECURE_PAGE_TIMEOUT_MS)
        {++h->bad_events;HmiDgus_Invalidate(h);return false;}
        if(elapsed>=HMI_SECURE_PAGE_SETTLE_MS && (!s->page_proof_read_sent ||
           (uint32_t)(s->now_ms-s->page_proof_read_ms)>=HMI_SECURE_READ_TIMEOUT_MS))
        {
            uint8_t frame[16];size_t n=Dgus_Read(frame,sizeof(frame),h->parser.crc,HMI_SECURE_VP_PAGE_PROOF,HMI_SECURE_WORDS);
            if(n && write(context,frame,n))
            {s->page_proof_read_sent=true;s->page_proof_read_ms=s->now_ms;}
        }
        return false;
    }
    /* Inactive controls never grant authority. Do not spend a powered trial's
     * deadline publishing 64 irrelevant packets. Receive still checks allowed,
     * session and permit, so stale inactive slabs cannot become new requests. */
    while(s->slab_cursor<2U*HMI_SECURE_ACTIONS &&
          !(s->allowed & (1UL<<(s->slab_cursor/2U)))) {
        s->slab_cursor+=2U; s->slab_written=false;
    }
    if(s->slab_cursor<2U*HMI_SECURE_ACTIONS)
    {
        unsigned i=s->slab_cursor/2;bool press=(s->slab_cursor%2)!=0;
        Packet(data,(uint16_t)(actions[i]|(press?HMI_SECURE_PRESS:0)),s->session,s->permit);
        uint16_t vp=HmiSecure_Slab(actions[i],press);
        if(!s->slab_written)
        {
            if(!Send(h,vp,data,24,write,context))return false;
            s->slab_written=true;
        }
        if(Verify(h,vp,data,HMI_SECURE_WORDS,write,context))
        {++s->slab_cursor;s->slab_written=false;}
        return false;
    }
    s->publication_ready=true;h->exposed=true;return true;
}
