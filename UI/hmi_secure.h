#ifndef ARM_HMI_SECURE_H
#define ARM_HMI_SECURE_H
#include "robot_math_types.h"
#include "dgus_protocol.h"
#define HMI_SECURE_VERSION 0x0301U
#define HMI_SECURE_VP_LINK_COUNT 0x5900U /* Informational: changes only after a fresh matched round trip. */
#define HMI_SECURE_VP_PAGE_NOW 0x0014U
#define HMI_SECURE_VP_PAGE_SET 0x0084U
#define HMI_SECURE_VP_TOUCH_SIM 0x00D4U
#define HMI_SECURE_VP_PAGE_PROOF 0x5740U
#define HMI_SECURE_PAGE_HELPER_KEY 0xE0U
#define HMI_SECURE_PAGE_SETTLE_MS 40U
#define HMI_SECURE_PAGE_TIMEOUT_MS 200U
#define HMI_SECURE_VP_SYSTEM_CONFIG 0x0080U
#define HMI_SECURE_VP_REQUEST 0x5600U
#define HMI_SECURE_VP_PROBE 0x5700U
#define HMI_SECURE_VP_COMMIT 0x5710U
#define HMI_SECURE_VP_REPLY 0x5720U
#define HMI_SECURE_VP_GUARD 0x5730U
#define HMI_SECURE_WORDS 12U
#define HMI_SECURE_CONTEXT_BYTES 640U
#define HMI_SECURE_CACHE 8U
#define HMI_SECURE_PRESS 0x8000U
#define HMI_SECURE_QUERY 0x4000U
#define HMI_SECURE_ACTIONS 32U
#define HMI_SECURE_PROBE_MS 250U
#define HMI_SECURE_READ_TIMEOUT_MS 100U
/* Firmware supplies hardware entropy; deterministic sources are host fixtures only. */
typedef bool (*HmiEntropy)(void *context, uint32_t words[4]);
typedef enum { HMI_REPLY_UNKNOWN=0, HMI_REPLY_RECEIVED=1, HMI_REPLY_APPLIED, HMI_REPLY_QUEUED,
    HMI_REPLY_DISPATCHED, HMI_REPLY_REJECTED, HMI_REPLY_CANCELLED } HmiReplyState;
typedef struct {
    uint32_t session[4], permit, ticket;
    uint16_t action;
    HmiReplyState state;
    ArmResult result;
    bool used, verified;
} HmiCachedReply;
typedef struct {
    bool enabled, entropy_ok, probe_pending, probe_written;
    bool config_ready, config_failed, config_pending, config_have_read, config_write_sent;
    uint8_t config_original[4], config_write[4];
    uint32_t config_read_ms;
    HmiEntropy entropy;
    void *entropy_context;
    uint32_t session[4], permit, probe, expected_probe, last_probe_ms, now_ms, probe_read_ms;
    bool probe_read_sent, guard_written, probe_matched, guard_matched, stop_written;
    uint32_t stop_written_ms;
    uint8_t context[HMI_SECURE_CONTEXT_BYTES];
    size_t context_bytes;
    uint32_t allowed;
    uint16_t pressed_action;
    uint32_t pressed_permit;
    HmiCachedReply cache[HMI_SECURE_CACHE];
    HmiCachedReply unknown_reply;
    bool unknown_pending;
    unsigned victim, active_entry, reply_entry;
    bool have_active, reply_pending, reply_needs_verify;
    unsigned reply_ack_entry;
    uint8_t reply_expected[28];
    bool read_pending, read_confirmed;
    uint16_t read_vp;
    uint8_t read_words, read_expected[84];
    uint32_t read_sent_ms;
    unsigned verify_cursor, slab_cursor;
    bool slab_written;
    bool commit_written, publication_ready;
    bool page_sent, page_pending, page_verified;
    bool page_seed_written, page_seed_verified, page_triggered, page_proof_read_sent;
    uint16_t link_count, link_count_written;
    bool link_count_dirty;
    bool local_navigation, observed_page_valid, navigation_changed;
    uint16_t observed_page, requested_picture;
    uint32_t navigation_poll_ms;
    uint16_t picture;
    uint32_t page_sent_ms, page_proof_read_ms, page_seed_started_ms;
} HmiSecure;
struct HmiDgus;
void HmiSecure_Invalidate(struct HmiDgus *hmi);
void HmiSecure_Disconnect(struct HmiDgus *hmi);
bool HmiSecure_Receive(struct HmiDgus *hmi, const DgusFrame *frame);
unsigned HmiSecure_ActionIndex(uint16_t action);
uint16_t HmiSecure_Slab(uint16_t action, bool press);
#endif
