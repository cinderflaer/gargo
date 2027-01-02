#ifndef FIREBLOOD_GECKO_H
#define FIREBLOOD_GECKO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* API version */
#define FB_GECKO_ABI_VERSION 1u

/* Status / error codes (int32_t) */
#define FB_OK           0
#define FB_ERR_INVALID  (-1)
#define FB_ERR_NOT_FOUND (-2)
#define FB_ERR_NOMEM    (-3)
#define FB_ERR_BUSY     (-4)
#define FB_ERR_CORRUPT  (-5)
#define FB_ERR_OVERFLOW (-6)
#define FB_ERR_FULL     (-7)

/* Surface pixel formats */
#define FB_FMT_RGBA8 0u
#define FB_FMT_BGRA8 1u

/* Surface cache defaults */
#define FB_SURF_DEFAULT_BUDGET_BYTES     (256ull * 1024ull * 1024ull)
#define FB_SURF_DEFAULT_HOT_BUDGET_BYTES (64ull * 1024ull * 1024ull)
#define FB_SURF_DEFAULT_IDLE_MS          5000ull

/* Cache2 slab defaults */
#define FB_CACHE_DEFAULT_CAPACITY_BYTES  (1024ull * 1024ull * 1024ull)
#define FB_CACHE_DEFAULT_MAX_ENTRY_BYTES (50ull * 1024ull * 1024ull)
#define FB_CACHE_DEFAULT_MAX_INDEX_BYTES (4ull * 1024ull * 1024ull)

/* HTTP response head flags */
#define FB_HTTP_FLAG_HAS_CL      (1u << 0)
#define FB_HTTP_FLAG_CHUNKED     (1u << 1)
#define FB_HTTP_FLAG_KEEP_ALIVE  (1u << 2)
#define FB_HTTP_FLAG_CLOSE       (1u << 3)
#define FB_HTTP_FLAG_CL_CONFLICT (1u << 4)

/* ---------- 1. Compressed RGBA8/BGRA8 Surface Cache ---------- */

typedef struct FbSurfaceStats {
    uint64_t total_surfaces;
    uint64_t hot_surfaces;
    uint64_t cold_surfaces;
    uint64_t pinned_surfaces;
    uint64_t raw_bytes;
    uint64_t compressed_bytes;
    uint64_t evictions;
    uint64_t compressions;
    uint64_t thaws;
    uint64_t budget_bytes;
} FbSurfaceStats;

uint64_t fb_surf_pool_new(
    uint64_t budget_bytes,
    uint64_t hot_budget_bytes,
    uint64_t idle_ms);

void fb_surf_pool_destroy(uint64_t pool_id);

uint64_t fb_surf_create(
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    uint32_t format,
    const uint8_t *rgba_ptr,
    size_t rgba_len);

uint64_t fb_surf_create_in(
    uint64_t pool_id,
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    uint32_t format,
    const uint8_t *rgba_ptr,
    size_t rgba_len);

uint64_t fb_surf_create_no_evict(
    uint64_t pool_id,
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    uint32_t format,
    const uint8_t *rgba_ptr,
    size_t rgba_len);

int32_t fb_surf_compress(uint64_t handle, uint64_t *out_compressed_bytes);

const uint8_t *fb_surf_lock_pixels(uint64_t handle, uint64_t *out_len);

int32_t fb_surf_unlock(uint64_t handle);

uint64_t fb_surf_evict_idle(uint64_t now_ms, uint64_t idle_threshold_ms);

uint64_t fb_surf_evict_idle_in(
    uint64_t pool_id,
    uint64_t now_ms,
    uint64_t idle_threshold_ms);

int32_t fb_surf_destroy(uint64_t handle);

int32_t fb_surf_stats(FbSurfaceStats *out);

int32_t fb_surf_stats_in(uint64_t pool_id, FbSurfaceStats *out);

/* ---------- 2. Single-Mmap Ringbuffer HTTP Disk Cache ---------- */

typedef struct FbCacheStats {
    uint64_t capacity_bytes;
    uint64_t used_bytes;
    uint64_t live_entries;
    uint64_t index_bytes;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
    uint64_t corrupt_skipped;
} FbCacheStats;

uint64_t fb_cache_open(
    const char *path,
    uint64_t capacity_bytes,
    uint64_t max_entry_bytes,
    uint64_t max_index_bytes);

int32_t fb_cache_put(
    uint64_t handle,
    const uint8_t *key_ptr,
    size_t key_len,
    const uint8_t *meta_ptr,
    size_t meta_len,
    const uint8_t *body_ptr,
    size_t body_len);

int32_t fb_cache_get(
    uint64_t handle,
    const uint8_t *key_ptr,
    size_t key_len,
    uint8_t *out_buf,
    size_t out_cap,
    uint64_t *out_len,
    uint64_t *out_meta_len);

int32_t fb_cache_delete(
    uint64_t handle,
    const uint8_t *key_ptr,
    size_t key_len);

uint64_t fb_cache_prune(uint64_t handle, uint64_t target_used_bytes);

int32_t fb_cache_stats(uint64_t handle, FbCacheStats *out);

int32_t fb_cache_close(uint64_t handle);

/* ---------- 3. Zero-Allocation URL, HTTP & MIME Parsers ---------- */

typedef struct FbSpan {
    uint32_t off;
    uint32_t len;
} FbSpan;

typedef struct FbParsedUrl {
    FbSpan scheme;
    FbSpan userinfo;
    FbSpan host;
    FbSpan path;
    FbSpan query;
    FbSpan fragment;
    uint16_t port;
    uint8_t has_port;
    uint8_t is_ipv6;
} FbParsedUrl;

typedef struct FbHttpHeader {
    FbSpan name;
    FbSpan value;
} FbHttpHeader;

typedef struct FbHttpResponseHead {
    uint8_t version_major;
    uint8_t version_minor;
    uint16_t status_code;
    FbSpan reason;
    uint32_t header_count;
    uint32_t head_len;
    uint64_t content_length;
    uint32_t flags;
} FbHttpResponseHead;

typedef struct FbParsedMime {
    FbSpan type_part;
    FbSpan subtype;
    FbSpan charset;
    FbSpan boundary;
    uint32_t param_count;
} FbParsedMime;

int32_t fb_parse_url(const uint8_t *ptr, size_t len, FbParsedUrl *out);

int32_t fb_parse_http_response_head(
    const uint8_t *ptr,
    size_t len,
    FbHttpResponseHead *out_head,
    FbHttpHeader *out_headers,
    size_t max_headers);

int32_t fb_parse_mime(const uint8_t *ptr, size_t len, FbParsedMime *out);

/* ---------- 4. 16-Shard Wake-Epoch DNS Cache ---------- */

#define FB_DNS_MISS        0
#define FB_DNS_FRESH       1
#define FB_DNS_STALE_GRACE 2
#define FB_DNS_EXPIRED     3
#define FB_DNS_NEGATIVE    4

typedef struct FbDnsStats {
    uint64_t live_entries;
    uint64_t hits_fresh;
    uint64_t hits_grace;
    uint64_t hits_negative;
    uint64_t misses;
    uint64_t expired;
    uint64_t evictions;
    uint64_t epoch;
    uint64_t consecutive_stalls;
    uint64_t stall_alerts;
} FbDnsStats;

typedef struct FbDnsResult {
    int32_t status;
    uint8_t is_ipv6;
    uint8_t is_negative;
    uint8_t addr_len;
    uint8_t reserved;
    uint64_t addr_lo;
    uint64_t addr_hi;
    uint64_t ttl_remaining_ms;
    uint64_t epoch;
} FbDnsResult;

int32_t fb_dns_put(
    const uint8_t *host_ptr,
    size_t host_len,
    uint8_t is_ipv6,
    const uint8_t *addr_ptr,
    size_t addr_len,
    uint8_t is_negative,
    uint64_t now_ms,
    uint64_t ttl_ms,
    uint64_t grace_ms);

int32_t fb_dns_lookup(
    const uint8_t *host_ptr,
    size_t host_len,
    uint64_t now_ms,
    FbDnsResult *out);

uint64_t fb_dns_bump_epoch(void);

int32_t fb_dns_record_probe(uint64_t latency_ms, uint64_t threshold_ms);

int32_t fb_dns_stats(FbDnsStats *out);

void fb_dns_clear(void);

/* ---------- 5. 16-Shard RFC 6265 + Gecko v17 Cookie Store ---------- */

#define FB_COOKIE_FLAG_SECURE     (1u << 0)
#define FB_COOKIE_FLAG_HTTP_ONLY  (1u << 1)
#define FB_COOKIE_FLAG_HOST_ONLY  (1u << 2)
#define FB_COOKIE_SAMESITE_NONE   (0u << 3)
#define FB_COOKIE_SAMESITE_LAX    (1u << 3)
#define FB_COOKIE_SAMESITE_STRICT (2u << 3)

#define FB_REQ_FLAG_SECURE        (1u << 0)
#define FB_REQ_FLAG_HTTP          (1u << 1)
#define FB_REQ_FLAG_SAME_SITE     (1u << 2)
#define FB_REQ_FLAG_TOP_LEVEL_GET (1u << 3)

typedef struct FbCookieStats {
    uint64_t total_cookies;
    uint64_t shards_used;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
    uint64_t expired_purged;
    uint64_t header_bytes_emitted;
    uint64_t cap_entries;
} FbCookieStats;

uint64_t fb_cookie_open(uint64_t max_entries);

int32_t fb_cookie_set(
    uint64_t handle,
    const uint8_t *host_ptr,
    size_t host_len,
    const uint8_t *path_ptr,
    size_t path_len,
    const uint8_t *name_ptr,
    size_t name_len,
    const uint8_t *val_ptr,
    size_t val_len,
    const uint8_t *oa_ptr,
    size_t oa_len,
    uint64_t expiry_ms,
    uint32_t flags);

int32_t fb_cookie_match_header(
    uint64_t handle,
    const uint8_t *host_ptr,
    size_t host_len,
    const uint8_t *path_ptr,
    size_t path_len,
    const uint8_t *oa_ptr,
    size_t oa_len,
    uint64_t now_ms,
    uint32_t req_flags,
    uint8_t *out_buf,
    size_t out_cap,
    uint64_t *out_len);

int32_t fb_cookie_delete(
    uint64_t handle,
    const uint8_t *host_ptr,
    size_t host_len,
    const uint8_t *path_ptr,
    size_t path_len,
    const uint8_t *name_ptr,
    size_t name_len,
    const uint8_t *oa_ptr,
    size_t oa_len);

uint64_t fb_cookie_purge_expired(uint64_t handle, uint64_t now_ms);

int32_t fb_cookie_stats(uint64_t handle, FbCookieStats *out);

int32_t fb_cookie_close(uint64_t handle);

/* ---------- 6. Zero-Alloc URL Tracker / Classifier Filter ---------- */

#define FB_FILTER_NONE  0
#define FB_FILTER_BLOCK 1
#define FB_FILTER_ALLOW 2

#define FB_FILTER_RULE_ALLOW            (1u << 0)
#define FB_FILTER_RULE_THIRD_PARTY_ONLY (1u << 1)

#define FB_FILTER_REQ_THIRD_PARTY (1u << 0)
#define FB_FILTER_REQ_HTTPS       (1u << 1)

#define FB_RES_SCRIPT     (1u << 0)
#define FB_RES_IMAGE      (1u << 1)
#define FB_RES_STYLESHEET (1u << 2)
#define FB_RES_XHR        (1u << 3)
#define FB_RES_SUBFRAME   (1u << 4)
#define FB_RES_BEACON     (1u << 5)
#define FB_RES_MEDIA      (1u << 6)
#define FB_RES_FONT       (1u << 7)
#define FB_RES_OTHER      (1u << 8)
#define FB_RES_ALL        0xFFFFFFFFu

typedef struct FbFilterStats {
    uint64_t domain_block_rules;
    uint64_t domain_allow_rules;
    uint64_t pattern_block_rules;
    uint64_t pattern_allow_rules;
    uint64_t checks;
    uint64_t blocked;
    uint64_t allowed;
    uint64_t cap_rules;
} FbFilterStats;

uint64_t fb_filter_open(uint64_t max_rules);

int32_t fb_filter_add_domain(
    uint64_t handle,
    const uint8_t *domain_ptr,
    size_t domain_len,
    uint32_t resource_mask,
    uint32_t rule_flags);

int32_t fb_filter_add_pattern(
    uint64_t handle,
    const uint8_t *pat_ptr,
    size_t pat_len,
    uint32_t resource_mask,
    uint32_t rule_flags);

int32_t fb_filter_match(
    uint64_t handle,
    const uint8_t *host_ptr,
    size_t host_len,
    const uint8_t *url_ptr,
    size_t url_len,
    uint32_t resource_type,
    uint32_t req_flags);

int32_t fb_filter_clear(uint64_t handle);

int32_t fb_filter_stats(uint64_t handle, FbFilterStats *out);

int32_t fb_filter_close(uint64_t handle);

/* ---------- 7. RFC 7541 HTTP/2 HPACK Header Codec ---------- */

#define FB_ERR_HUFFMAN (-7)

#define FB_HPACK_FLAG_INDEX       (1u << 0)
#define FB_HPACK_FLAG_NEVER_INDEX (1u << 1)

typedef struct FbHpackHeader {
    FbSpan name;
    FbSpan value;
} FbHpackHeader;

typedef struct FbHpackStats {
    uint64_t dyn_entries;
    uint64_t dyn_bytes;
    uint64_t max_table_bytes;
    uint64_t blocks_decoded;
    uint64_t headers_decoded;
    uint64_t headers_encoded;
    uint64_t evictions;
    uint64_t decode_errors;
} FbHpackStats;

uint64_t fb_hpack_open(uint32_t max_table_bytes);

int32_t fb_hpack_set_max_size(uint64_t handle, uint32_t max_table_bytes);

int32_t fb_hpack_decode_block(
    uint64_t handle,
    const uint8_t *block_ptr,
    size_t block_len,
    uint8_t *out_text_ptr,
    size_t out_text_len,
    uint64_t *out_text_len_written,
    FbHpackHeader *out_headers_ptr,
    size_t max_headers,
    uint64_t *out_header_count);

int32_t fb_hpack_encode_header(
    uint64_t handle,
    const uint8_t *name_ptr,
    size_t name_len,
    const uint8_t *val_ptr,
    size_t val_len,
    uint32_t flags,
    uint8_t *out_buf_ptr,
    size_t out_cap,
    uint64_t *out_len);

int32_t fb_hpack_stats(uint64_t handle, FbHpackStats *out);

int32_t fb_hpack_close(uint64_t handle);

/* ---------- 8. Public Suffix List (PSL) / eTLD+1 & SameSite Engine ---------- */

#define FB_ETLD_RULE_EXACT     0u
#define FB_ETLD_RULE_WILDCARD  1u
#define FB_ETLD_RULE_EXCEPTION 2u

typedef struct FbEtldStats {
    uint64_t exact_rules;
    uint64_t wildcard_rules;
    uint64_t exception_rules;
    uint64_t lookups;
    uint64_t hits;
    uint64_t ip_rejected;
    uint64_t same_site_checks;
    uint64_t cap_rules;
} FbEtldStats;

uint64_t fb_etld_open(uint64_t max_rules);

int32_t fb_etld_add_rule(
    uint64_t handle,
    const uint8_t *rule_ptr,
    size_t rule_len,
    uint32_t kind);

int32_t fb_etld_base_domain(
    uint64_t handle,
    const uint8_t *host_ptr,
    size_t host_len,
    uint32_t additional_parts,
    FbSpan *out_span);

int32_t fb_etld_public_suffix(
    uint64_t handle,
    const uint8_t *host_ptr,
    size_t host_len,
    FbSpan *out_span);

int32_t fb_etld_same_site(
    uint64_t handle,
    const uint8_t *host_a_ptr,
    size_t host_a_len,
    const uint8_t *host_b_ptr,
    size_t host_b_len);

int32_t fb_etld_stats(uint64_t handle, FbEtldStats *out);

int32_t fb_etld_close(uint64_t handle);

/* ---------- 9. Blood Runtime Trap & Thread Hooks (--rt-prefix fb_gecko) ---------- */

int32_t fb_gecko_last_trap_code(void);
const char *fb_gecko_last_trap_msg(void);
int32_t fb_gecko_cdylib_last_trap(void);
int32_t fb_gecko_thread_enter(void);
void fb_gecko_thread_leave(void);

/* ---------- 9. Stateless RFC 4648 Base64 / Base64URL ---------- */

#define FB_B64_URL_SAFE    (1u << 0)
#define FB_B64_OMIT_PAD    (1u << 1)
#define FB_B64_PAD_REQUIRE (0u << 1)
#define FB_B64_PAD_IGNORE  (1u << 1)
#define FB_B64_PAD_REJECT  (2u << 1)
#define FB_B64_IGNORE_WS   (1u << 3)

int32_t fb_base64_encode(
    const uint8_t *src,
    uint64_t src_len,
    uint8_t *dst,
    uint64_t dst_cap,
    uint32_t flags,
    uint64_t *out_len);

int32_t fb_base64_decode(
    const uint8_t *src,
    uint64_t src_len,
    uint8_t *dst,
    uint64_t dst_cap,
    uint32_t flags,
    uint64_t *out_len);

/* ---------- 10. Stateless HTTP/2 RFC 7541 Huffman ---------- */

uint64_t fb_hpack_huffman_encoded_len(const uint8_t *src, uint64_t src_len);

int32_t fb_hpack_huffman_decode(
    const uint8_t *src,
    uint64_t src_len,
    uint8_t *dst,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_hpack_huffman_encode(
    const uint8_t *src,
    uint64_t src_len,
    uint8_t *dst,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- 9. UAX #9 Unicode Bidirectional Algorithm (Pure Blood) ---------- */

#define FB_BIDI_DIR_RTL      (-1)
#define FB_BIDI_DIR_NEUTRAL  0
#define FB_BIDI_DIR_LTR      1
#define FB_BIDI_ERR_INVALID  (-2)
#define FB_BIDI_AUTO_LEVEL   0xFFu

typedef struct FbBidiRun {
    uint64_t start;
    uint64_t end;
    uint8_t level;
    uint8_t is_rtl;
    uint16_t pad0;
    uint32_t pad1;
} FbBidiRun;

int32_t fb_bidi_text_needs_bidi(const uint8_t *utf8_ptr, uint64_t utf8_len);

int32_t fb_bidi_base_direction_utf8(const uint8_t *utf8_ptr, uint64_t utf8_len);

int32_t fb_bidi_base_direction_utf16(const uint16_t *utf16_ptr, uint64_t len_u16);

int32_t fb_bidi_resolve_utf8(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    uint8_t default_level,
    uint8_t *out_para_level,
    FbBidiRun *out_runs,
    uint64_t max_runs,
    uint64_t *out_run_count);

int32_t fb_bidi_reorder_visual(
    const uint8_t *levels_ptr,
    uint64_t len,
    int32_t *out_index_map);

/* ---------- 10. UAX #14 Unicode Line Breaking Algorithm (Pure Blood) ---------- */

typedef struct FbLineBreak {
    uint64_t byte_pos;
    uint8_t is_mandatory;
    uint8_t pad0;
    uint16_t pad1;
    uint32_t pad2;
} FbLineBreak;

uint8_t fb_linebreak_property(uint32_t codepoint);

int32_t fb_linebreak_text_has_non_ascii(const uint8_t *utf8_ptr, uint64_t utf8_len);

int32_t fb_linebreak_compute_utf8(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    FbLineBreak *out_breaks,
    uint64_t max_breaks,
    uint64_t *out_count);

int32_t fb_linebreak_compute_latin1(
    const uint8_t *src_ptr,
    uint64_t len,
    uint8_t *out_break_before,
    uint64_t out_cap);

/* ---------- 11. RFC 3492 Punycode + UTS #46 IDNA (Pure Blood) ---------- */

int32_t fb_idna_to_ascii(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_idna_to_unicode(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_punycode_encode(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_punycode_decode(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- 12. WHATWG MIME Sniffing + RFC 9110/9111 (Pure Blood) ---------- */

#define FB_CC_PUBLIC              (1u << 0)
#define FB_CC_PRIVATE             (1u << 1)
#define FB_CC_NO_CACHE            (1u << 2)
#define FB_CC_NO_STORE            (1u << 3)
#define FB_CC_NO_TRANSFORM        (1u << 4)
#define FB_CC_MUST_REVALIDATE     (1u << 5)
#define FB_CC_PROXY_REVALIDATE    (1u << 6)
#define FB_CC_IMMUTABLE           (1u << 7)
#define FB_CC_ONLY_IF_CACHED      (1u << 8)
#define FB_CC_HAS_MAX_AGE         (1u << 9)
#define FB_CC_HAS_S_MAXAGE        (1u << 10)
#define FB_CC_HAS_SWR             (1u << 11)
#define FB_CC_HAS_SIE             (1u << 12)
#define FB_CC_HAS_MIN_FRESH       (1u << 13)
#define FB_CC_HAS_MAX_STALE       (1u << 14)
#define FB_CC_HAS_MAX_STALE_LIMIT (1u << 15)

typedef struct FbCacheControl {
    uint32_t flags;
    uint32_t reserved;
    uint64_t max_age;
    uint64_t s_maxage;
    uint64_t stale_while_revalidate;
    uint64_t stale_if_error;
    uint64_t min_fresh;
    uint64_t max_stale;
    uint64_t pad;
} FbCacheControl;

int32_t fb_mime_parse_content_type(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint8_t *essence_dst,
    uint64_t essence_cap,
    uint64_t *out_essence_len,
    uint8_t *charset_dst,
    uint64_t charset_cap,
    uint64_t *out_charset_len);

int32_t fb_mime_sniff_bytes(
    const uint8_t *decl_ptr,
    uint64_t decl_len,
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint8_t no_sniff,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_http_parse_cache_control(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    FbCacheControl *out_cc);

/* ---------- 13. RFC 6797 HSTS Header Parser (Pure Blood) ---------- */

#define FB_HSTS_INCLUDE_SUBDOMAINS (1u << 0)
#define FB_HSTS_PRELOAD            (1u << 1)

typedef struct FbHstsDirective {
    uint64_t max_age;
    uint32_t flags;
    uint32_t reserved;
} FbHstsDirective;

int32_t fb_hsts_parse_header(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    FbHstsDirective *out_dir);

/* ---------- 14. WHATWG Encoding Standard (Pure Blood) ---------- */

#define FB_ENC_UTF8        0u
#define FB_ENC_WINDOWS1252 1u
#define FB_ENC_UTF16LE     2u
#define FB_ENC_UTF16BE     3u
#define FB_ENC_UNKNOWN     4u

int32_t fb_encoding_canonical_name(
    const uint8_t *label_ptr,
    uint64_t label_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_encoding_is_valid_utf8(
    const uint8_t *bytes_ptr,
    uint64_t bytes_len);

int32_t fb_encoding_sniff_bom(
    const uint8_t *bytes_ptr,
    uint64_t bytes_len,
    uint32_t *out_id,
    uint64_t *out_skip);

int32_t fb_encoding_decode_bytes(
    const uint8_t *label_ptr,
    uint64_t label_len,
    const uint8_t *bytes_ptr,
    uint64_t bytes_len,
    uint8_t honor_bom,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len,
    uint32_t *out_id);

/* ---------- 15. WHATWG Fetch CORS + Referrer-Policy + CORP (Pure Blood) ---------- */

#define FB_RP_EMPTY                          0
#define FB_RP_NO_REFERRER                    1
#define FB_RP_NO_REFERRER_WHEN_DOWNGRADE     2
#define FB_RP_SAME_ORIGIN                    3
#define FB_RP_ORIGIN                         4
#define FB_RP_STRICT_ORIGIN                  5
#define FB_RP_ORIGIN_WHEN_CROSS_ORIGIN       6
#define FB_RP_STRICT_ORIGIN_WHEN_CROSS_ORIGIN 7
#define FB_RP_UNSAFE_URL                     8

#define FB_CORP_UNSET        0
#define FB_CORP_SAME_ORIGIN  1
#define FB_CORP_SAME_SITE    2
#define FB_CORP_CROSS_ORIGIN 3

int32_t fb_cors_parse_referrer_policy(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len);

int32_t fb_cors_apply_referrer_policy(
    int32_t policy_code,
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *tgt_ptr,
    uint64_t tgt_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_cors_check_response(
    const uint8_t *req_origin_ptr,
    uint64_t req_origin_len,
    const uint8_t *allow_origin_ptr,
    uint64_t allow_origin_len,
    uint8_t credentials_include,
    uint8_t allow_credentials);

int32_t fb_cors_parse_corp(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len);

int32_t fb_cors_corp_allows(
    int32_t policy_code,
    const uint8_t *init_ptr,
    uint64_t init_len,
    const uint8_t *res_ptr,
    uint64_t res_len);

/* ---------- 16. W3C Content Security Policy L3 (Pure Blood) ---------- */

#define FB_CSP_FLAG_UPGRADE_INSECURE (1u << 0)
#define FB_CSP_FLAG_BLOCK_MIXED      (1u << 1)

typedef struct FbCspSummary {
    uint32_t policy_count;
    uint32_t directive_count;
    uint32_t flags;
    uint32_t reserved;
} FbCspSummary;

int32_t fb_csp_parse_summary(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    FbCspSummary *out_summary);

int32_t fb_csp_allows_url(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    const uint8_t *dir_ptr,
    uint64_t dir_len,
    const uint8_t *target_ptr,
    uint64_t target_len,
    const uint8_t *origin_ptr,
    uint64_t origin_len);

int32_t fb_csp_allows_eval(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    const uint8_t *dir_ptr,
    uint64_t dir_len);

/* ---------- 17. RFC 2397 Data URI (Pure Blood) ---------- */

#define FB_DATA_URI_FLAG_BASE64        (1u << 0)
#define FB_DATA_URI_FLAG_HAS_MEDIATYPE (1u << 1)

int32_t fb_data_uri_is_data(
    const uint8_t *uri_ptr,
    uint64_t uri_len);

int32_t fb_data_uri_parse(
    const uint8_t *uri_ptr,
    uint64_t uri_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len,
    uint32_t *out_flags);

/* ---------- 18. RFC 8259 Fast JSON Validator/Tokenizer (Pure Blood) ---------- */

int32_t fb_json_validate(
    const uint8_t *data_ptr,
    uint64_t data_len);

int32_t fb_json_tokenize_count(
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint64_t *out_count);

/* ---------- 19. W3C Subresource Integrity (Pure Blood) ---------- */

int32_t fb_sri_verify(
    const uint8_t *attr_ptr,
    uint64_t attr_len,
    const uint8_t *payload_ptr,
    uint64_t payload_len);

int32_t fb_sri_sha256(
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint8_t *out_ptr,
    uint64_t out_cap);

int32_t fb_sri_sha512(
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint8_t *out_ptr,
    uint64_t out_cap);

int32_t fb_csp_is_valid_base64(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_csp_is_valid_base64_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_csp_is_valid_tt_policy_name_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_csp_parse_hash_expr_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_alg_len,
    uint64_t *out_hash_off,
    uint64_t *out_hash_len);

int32_t fb_csp_is_invalid_directive_value_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_csp_parse_nonce_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_off,
    uint64_t *out_len);

int32_t fb_sri_parse_token(
    const uint8_t *tok_ptr,
    uint64_t tok_len,
    uint64_t *out_alg_len,
    uint64_t *out_hash_off,
    uint64_t *out_hash_len,
    uint32_t *out_alg_code);

/* ---------- 20. W3C Permissions Policy + RFC 8941 SFV (Pure Blood) ---------- */

int32_t fb_sfv_parse_dict_count(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint64_t *out_count);

int32_t fb_permissions_policy_allows(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    const uint8_t *feat_ptr,
    uint64_t feat_len,
    const uint8_t *target_ptr,
    uint64_t target_len,
    const uint8_t *doc_ptr,
    uint64_t doc_len);

/* ---------- 21. RFC 9110 HTTP-Date (Pure Blood) ---------- */

int32_t fb_http_date_parse(
    const uint8_t *str_ptr,
    uint64_t str_len,
    int64_t *out_epoch);

int32_t fb_http_date_format(
    int64_t epoch_secs,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- 22. RFC 6455 WebSocket Frame Codec (Pure Blood) ---------- */

#define FB_WS_ERR_NEED_MORE (-10)

typedef struct FbWsFrameHeader {
    uint64_t payload_len;
    uint64_t header_len;
    uint32_t mask_key;
    uint8_t opcode;
    uint8_t fin;
    uint8_t masked;
    uint8_t rsv;
} FbWsFrameHeader;

int32_t fb_ws_parse_header(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    FbWsFrameHeader *out_hdr);

int32_t fb_ws_mask_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint32_t mask_key_u32,
    uint64_t offset);

int32_t fb_ws_accept_key(
    const uint8_t *key_ptr,
    uint64_t key_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- 23. WHATWG Server-Sent Events (Pure Blood) ---------- */

int32_t fb_sse_count_events(
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint64_t *out_count);

int32_t fb_sse_first_data(
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- 24. W3C WebVTT Cue Validator (Pure Blood) ---------- */

int32_t fb_vtt_validate(
    const uint8_t *data_ptr,
    uint64_t data_len);

int32_t fb_vtt_count_cues(
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint64_t *out_count);

int32_t fb_vtt_parse_timestamp_ms(
    const uint8_t *str_ptr,
    uint64_t str_len,
    int64_t *out_ms);

/* ---------- 25. RFC 9112 Smuggling-Safe HTTP/1.1 (Pure Blood) ---------- */

#define FB_HTTP1_FLAG_HAS_CL  (1u << 0)
#define FB_HTTP1_FLAG_CHUNKED (1u << 1)

typedef struct FbHttp1Status {
    uint64_t head_end;
    uint64_t content_length;
    uint32_t header_count;
    uint32_t flags;
    uint16_t status_code;
    uint8_t minor_version;
    uint8_t reserved;
    uint32_t pad;
} FbHttp1Status;

int32_t fb_http1_parse_status(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    FbHttp1Status *out_status);

int32_t fb_http1_decode_chunked(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_http1_etag_matches(
    const uint8_t *left_ptr,
    uint64_t left_len,
    const uint8_t *right_ptr,
    uint64_t right_len,
    uint32_t weak);

/* ---------- 26. WHATWG Form-Data / URL-Encoded (Pure Blood) ---------- */

int32_t fb_form_urlencoded_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_form_multipart_count_parts(
    const uint8_t *body_ptr,
    uint64_t body_len,
    const uint8_t *boundary_ptr,
    uint64_t boundary_len,
    uint64_t *out_count);

/* ---------- 27. Mozilla qcms ICC v2/v4 Color Management (Pure Blood) ---------- */

#define FB_QCMS_FLAG_IS_SRGB  (1u << 0)
#define FB_QCMS_FLAG_HAS_DESC (1u << 1)

typedef struct FbQcmsProfileInfo {
    uint32_t rendering_intent;
    uint32_t flags;
    uint32_t desc_len;
    uint32_t reserved;
} FbQcmsProfileInfo;

int32_t fb_qcms_profile_from_icc(
    const uint8_t *icc_ptr,
    uint64_t icc_len,
    FbQcmsProfileInfo *out_info);

int32_t fb_qcms_transform_srgb_rgba(
    const uint8_t *icc_ptr,
    uint64_t icc_len,
    uint8_t *px_ptr,
    uint64_t px_len);

/* ---------- 28. ISOBMFF / MP4 / AVIF Demuxer (Pure Blood) ---------- */

#define FB_MP4_FLAG_HAS_FTYP (1u << 0)
#define FB_MP4_FLAG_HAS_MVHD (1u << 1)

typedef struct FbMp4Summary {
    uint64_t duration;
    uint32_t major_brand;
    uint32_t timescale;
    uint32_t track_count;
    uint32_t flags;
} FbMp4Summary;

typedef struct FbAvifDims {
    uint32_t width;
    uint32_t height;
    uint32_t ispe_count;
    uint32_t av1c_count;
} FbAvifDims;

int32_t fb_mp4_parse_summary(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbMp4Summary *out_summary);

int32_t fb_avif_parse_dimensions(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbAvifDims *out_dims);

/* ---------- 29. RFC 9204 QPACK + RFC 9000 QUIC Varint (Pure Blood) ---------- */

int32_t fb_qpack_huffman_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_qpack_huffman_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_quic_varint_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t strict,
    uint64_t *out_val,
    uint64_t *out_consumed);

/* ---------- 30. WebRender 4x4 Transform3D + 3D BSP Splitter (Pure Blood) ---------- */

int32_t fb_wr_transform3d_invert(
    const double *in_mat,
    double *out_mat);

int32_t fb_wr_bsp_sort_count(
    const double *quads_ptr,
    uint64_t quad_count,
    uint64_t *out_count);

/* ---------- 31. WebRender Etagere 2D Texture Atlas Allocator (Pure Blood) ---------- */

typedef struct FbAtlasSize {
    int32_t width;
    int32_t height;
} FbAtlasSize;

typedef struct FbAtlasRect {
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
} FbAtlasRect;

int32_t fb_etagere_pack_rects(
    int32_t atlas_w,
    int32_t atlas_h,
    const FbAtlasSize *sizes_ptr,
    uint64_t count,
    FbAtlasRect *out_rects_ptr,
    uint64_t *out_packed);

/* ---------- 32. WHATWG URL Standard (Pure Blood) ---------- */

int32_t fb_url_parse_href(
    const uint8_t *input_ptr,
    uint64_t input_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_url_resolve(
    const uint8_t *base_ptr,
    uint64_t base_len,
    const uint8_t *rel_ptr,
    uint64_t rel_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_url_extract_scheme(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_buf,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_url_is_absolute(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_is_valid_scheme(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_is_valid_ipv4(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_is_valid_ipv6(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_is_valid_dns_host(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_find_media_delimiter(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t start,
    uint8_t delim,
    uint64_t *out_pos);

int32_t fb_url_find_string_end(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t start,
    uint8_t delim,
    uint64_t *out_pos);

int32_t fb_url_filter_uri_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_start,
    uint64_t *out_end,
    uint8_t *out_needs_strip);

int32_t fb_url_is_loopback_hostname(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_is_loopback_ip(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* ---------- 33. Mozilla miniz_oxide RFC 1950/1951 DEFLATE/zlib (Pure Blood) ---------- */

int32_t fb_miniz_inflate_zlib(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_miniz_inflate_raw(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_miniz_deflate_zlib(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t level,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- 34. RFC 9651 / RFC 8941 Structured Field Values (Pure Blood) ---------- */

int32_t fb_sfv_parse_item_ok(
    const uint8_t *input_ptr,
    uint64_t input_len,
    uint32_t *out_ok);

int32_t fb_sfv_serialize_dict(
    const uint8_t *input_ptr,
    uint64_t input_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- 35. RFC 9292 Binary HTTP (Pure Blood) ---------- */

int32_t fb_bhttp_parse_req_method_len(
    const uint8_t *input_ptr,
    uint64_t input_len,
    uint64_t *out_method_len);

int32_t fb_bhttp_write_req_minimal(
    const uint8_t *method_ptr,
    uint64_t method_len,
    const uint8_t *authority_ptr,
    uint64_t authority_len,
    const uint8_t *path_ptr,
    uint64_t path_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- 36. Project Fluent FTL 1.0 Syntax (Pure Blood) ---------- */

int32_t fb_fluent_parse_msg_count(
    const uint8_t *input_ptr,
    uint64_t input_len,
    uint64_t *out_count);

int32_t fb_fluent_serialize_roundtrip(
    const uint8_t *input_ptr,
    uint64_t input_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- 37. Wave 10: XML, CSS Parser, Language ID, SemVer (Pure Blood) ---------- */

int32_t fb_xml_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_xml_count_elements(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_cssparser_tokenize_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_cssparser_serialize_ident(
    const uint8_t *ident_ptr,
    uint64_t ident_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_langid_canonicalize(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_semver_parse_ok(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_semver_matches(
    const uint8_t *req_ptr,
    uint64_t req_len,
    const uint8_t *ver_ptr,
    uint64_t ver_len);

/* ---------- 38. Wave 11: CSS Selectors, Font Types, CRC32 (Pure Blood) ---------- */

int32_t fb_selectors_parse_specificity(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_spec);

int32_t fb_selectors_bloom_hash(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_hash);

int32_t fb_font_fixed_mul(
    int32_t a_bits,
    int32_t b_bits);

int32_t fb_font_tag_from_bytes(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_tag_u32);

int32_t fb_crc32_hash(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_crc);

int32_t fb_crc32_update(
    uint32_t init_crc,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_crc);

uint32_t fb_crc32_combine(
    uint32_t crc1,
    uint32_t crc2,
    uint64_t len2);

/* ---------- 39. Wave 12: encoding_rs, regex_syntax, wasmparser, aho_corasick, toml_parser, unicode_width (Pure Blood) ---------- */

int32_t fb_enc_rs_label_exists(
    const uint8_t *label_ptr,
    uint64_t label_len);

int32_t fb_enc_rs_decode_to_utf8(
    const uint8_t *label_ptr,
    uint64_t label_len,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_regex_syntax_validate(
    const uint8_t *pat_ptr,
    uint64_t pat_len);

int32_t fb_wasm_validate_module(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_ac_contains_any(
    const uint8_t *pats_ptr,
    uint64_t pats_len,
    const uint8_t *hay_ptr,
    uint64_t hay_len);

int32_t fb_toml_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_unicode_str_width(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_width);

/* ---------- 40. Wave 13: skrifa, neqo_http3, h2, icu_calendar (Pure Blood) ---------- */

int32_t fb_skrifa_glyph_advance(
    const uint8_t *font_ptr,
    uint64_t font_len,
    float ppem,
    uint32_t codepoint,
    float *out_advance);

int32_t fb_h3_parse_priority(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_urgency,
    uint8_t *out_incremental);

int32_t fb_h2_parse_frame_head(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_length,
    uint8_t *out_kind,
    uint8_t *out_flags,
    uint32_t *out_stream_id);

int32_t fb_cal_iso_to_gregorian_ymd(
    int64_t rd_day,
    int32_t *out_year,
    uint8_t *out_month,
    uint8_t *out_day);

/* ---------- 41. Wave 14: quick_xml, jxl, neqo_transport, chrono (Pure Blood) ---------- */

int32_t fb_qxml_count_events(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_jxl_probe_dims(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_width,
    uint32_t *out_height);

int32_t fb_quic_parse_header_type(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t short_dcid_len,
    uint8_t *out_type,
    uint32_t *out_version);

int32_t fb_chrono_parse_rfc3339_epoch(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_epoch);

/* ---------- 42. Wave 17: ogg, wast, gimli, prio, time, brotli, hyper, object, expat (Pure Blood) ---------- */

int32_t fb_ogg_crc_update(
    uint32_t init_crc,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_crc);

int32_t fb_ogg_count_pages(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ogg_probe_first_page(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_serial,
    uint32_t *out_pageno,
    int64_t *out_granule,
    uint64_t *out_body_len);

int32_t fb_ogg_detect_codec(
    const uint8_t *bos_ptr,
    uint64_t bos_len,
    uint8_t *out_codec);

int32_t fb_wast_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_wast_compile(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_gimli_parse_unit_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t offset,
    uint8_t is_big_endian,
    uint16_t *out_version,
    uint8_t *out_addr_size,
    uint8_t *out_is_64);

int32_t fb_gimli_eh_frame_count_fdes(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t section_vaddr,
    uint8_t addr_size,
    uint8_t is_big_endian,
    uint64_t *out_count);

int32_t fb_prio_shard_and_verify_sum(
    uint64_t value,
    uint64_t bits,
    uint64_t seed);

int32_t fb_prio_aggregate_u64_pair(
    uint64_t v0,
    uint64_t s0,
    uint64_t v1,
    uint64_t s1,
    uint64_t bits,
    uint64_t *out_sum);

int32_t fb_time_parse_rfc3339(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_epoch);

int32_t fb_time_parse_rfc2822(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_epoch);

int32_t fb_time_format_http_date(
    int64_t epoch_secs,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_brotli_decompress_with_limit(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_output,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_brotli_decompress(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_hyper_parse_request_head(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_head_end,
    uint32_t *out_header_count,
    uint8_t *out_minor_ver);

int32_t fb_hyper_parse_response_head(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_head_end,
    uint16_t *out_status,
    uint32_t *out_header_count,
    uint8_t *out_minor_ver);

int32_t fb_hyper_decode_chunked(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_object_sniff_format(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_fmt);

int32_t fb_object_probe_counts(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_fmt,
    uint64_t *out_sections,
    uint64_t *out_symbols);

int32_t fb_object_has_section(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *name_ptr,
    uint64_t name_len);

int32_t fb_expat_validate_xml(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t namespaces);

int32_t fb_expat_validate_with_limits(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t namespaces,
    uint64_t max_depth,
    uint64_t max_amp,
    uint64_t threshold);

int32_t fb_expat_parse_counts(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t namespaces,
    uint64_t *out_elems,
    uint64_t *out_events);

int32_t fb_expat_root_local_name(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ---------- 43. Wave 18: wgpu_core, woff2, libpng, libwebp, libjpeg, sqlite_format, x509_der, libgif, dns_wire, nestegg_webm (Pure Blood) ---------- */

int32_t fb_wgpu_validate_wgsl_module(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_wgpu_validate_buffer_desc(
    uint64_t size,
    uint32_t usage,
    uint8_t mapped_at_creation);

uint32_t fb_wgpu_max_mip_levels(
    uint32_t width,
    uint32_t height);

int32_t fb_woff2_probe_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_flavor,
    uint16_t *out_num_tables,
    uint32_t *out_sfnt_size);

int32_t fb_woff2_decompress(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_woff2_verify_sfnt_checksum(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_png_probe(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_w,
    uint32_t *out_h,
    uint8_t *out_bit_depth,
    uint8_t *out_color_type);

int32_t fb_png_decode_rgba(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint32_t *out_w,
    uint32_t *out_h,
    uint64_t *out_len);

int32_t fb_png_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_webp_probe_info(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_w,
    uint32_t *out_h,
    uint8_t *out_flags);

int32_t fb_webp_decode_rgba(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint32_t *out_w,
    uint32_t *out_h,
    uint64_t *out_len);

int32_t fb_jpeg_probe_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_w,
    uint32_t *out_h,
    uint8_t *out_components,
    uint8_t *out_progressive);

int32_t fb_jpeg_decode_rgb(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint32_t *out_w,
    uint32_t *out_h,
    uint64_t *out_len);

int32_t fb_sqlite_parse_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_page_size,
    uint32_t *out_db_pages,
    uint32_t *out_schema_ver);

int32_t fb_sqlite_wal_frame_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_frames);

int32_t fb_sqlite_read_varint(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_val,
    uint64_t *out_consumed);

int32_t fb_x509_parse_der_summary(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_version,
    uint8_t *out_spki_alg,
    uint8_t *out_is_ca,
    uint64_t *out_ext_count);

int32_t fb_x509_parse_pem_summary(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_version,
    uint8_t *out_spki_alg,
    uint8_t *out_is_ca,
    uint64_t *out_ext_count);

int32_t fb_x509_matches_hostname(
    const uint8_t *der_ptr,
    uint64_t der_len,
    const uint8_t *host_ptr,
    uint64_t host_len);

int32_t fb_x509_match_dns_wildcard(
    const uint8_t *pat_ptr,
    uint64_t pat_len,
    const uint8_t *host_ptr,
    uint64_t host_len);

int32_t fb_gif_probe_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_w,
    uint32_t *out_h,
    uint64_t *out_frames,
    uint8_t *out_is_89a);

int32_t fb_gif_decode_first_frame_rgba(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint32_t *out_w,
    uint32_t *out_h,
    uint64_t *out_len);

int32_t fb_gif_frame_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_frames);

int32_t fb_dns_wire_validate_message(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dns_wire_parse_summary(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_rcode,
    uint16_t *out_questions,
    uint16_t *out_answers,
    uint16_t *out_additionals);

int32_t fb_dns_wire_build_doh_query(
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint16_t qtype,
    uint8_t edns_do,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_dns_wire_parse_first_a(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_ipv4);

int32_t fb_webm_demux_summary(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_packets,
    uint64_t *out_tracks,
    uint64_t *out_cues,
    uint64_t *out_packets);

int32_t fb_webm_packet_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_packets,
    uint64_t *out_packets);

int32_t fb_webm_probe_vint(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t strip_marker,
    uint64_t *out_val,
    uint64_t *out_len);

/* ---------- 44. Wave 19: tls13_record, cookie_jar, zstd, public_suffix, bidi_uax9, ico_bmp, pdf_core, unicode_segmenter, http_cache, srtp_rtp (Pure Blood) ---------- */

int32_t fb_tls13_parse_record_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_content_type,
    uint64_t *out_payload_len,
    uint64_t *out_next_off);

int32_t fb_tls13_hash_transcript_sha256(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap);

int32_t fb_tls13_hkdf_expand_label_sha256(
    const uint8_t *secret_ptr,
    uint64_t secret_len,
    const uint8_t *label_ptr,
    uint64_t label_len,
    const uint8_t *ctx_ptr,
    uint64_t ctx_len,
    uint64_t out_len,
    uint8_t *out_ptr,
    uint64_t out_cap);

int32_t fb_cookie_jar_parse_date(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_epoch);

int32_t fb_cookie_jar_validate_set_cookie(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    const uint8_t *host_ptr,
    uint64_t host_len,
    uint8_t is_secure,
    int64_t now_secs);

int32_t fb_cookie_jar_has_ctl(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_cookie_path_matches(
    const uint8_t *cp_ptr,
    uint64_t cp_len,
    const uint8_t *p_ptr,
    uint64_t p_len);

int32_t fb_cookie_is_subdomain(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_cookie_is_scheme_supported(
    const uint8_t *s_ptr,
    uint64_t s_len,
    uint8_t allow_file);

int32_t fb_cookie_parse_max_age(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_val);

int32_t fb_cookie_parse_samesite(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_cookie_validate_name(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t block_unicode,
    uint8_t block_valueless);

int32_t fb_cookie_validate_value(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t block_unicode,
    uint8_t block_equal);

int32_t fb_cookie_prefix_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_cookie_samesite_scheme_equal(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_zstd_decompress_with_limit(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_output,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_zstd_decompress(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_psl_public_suffix(
    const uint8_t *host_ptr,
    uint64_t host_len,
    uint8_t include_private,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_psl_registrable_domain(
    const uint8_t *host_ptr,
    uint64_t host_len,
    uint8_t include_private,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_psl_is_public_suffix(
    const uint8_t *host_ptr,
    uint64_t host_len,
    uint8_t include_private);

int32_t fb_psl_same_site(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint8_t include_private);

uint8_t fb_bidi_uax9_class_of(
    uint32_t codepoint);

uint32_t fb_bidi_uax9_mirror_of(
    uint32_t codepoint);

int32_t fb_bidi_uax9_base_level(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    uint8_t *out_level);

int32_t fb_ico_entry_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ico_probe_dir(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_is_cursor,
    uint64_t *out_count);

int32_t fb_ico_decode_best_rgba(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t preferred_size,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint32_t *out_w,
    uint32_t *out_h,
    uint64_t *out_len);

int32_t fb_bmp_decode_rgba(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint32_t *out_w,
    uint32_t *out_h,
    uint64_t *out_len);

int32_t fb_pdf_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_pdf_page_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_pages);

int32_t fb_pdf_probe_summary(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_major,
    uint8_t *out_minor,
    uint64_t *out_pages,
    uint8_t *out_xref_stream);

int32_t fb_seg_grapheme_count(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    uint64_t *out_count);

int32_t fb_seg_word_count(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    uint64_t *out_count);

int32_t fb_seg_line_break_count(
    const uint8_t *utf8_ptr,
    uint64_t utf8_len,
    uint64_t *out_count);

int32_t fb_http_cache_parse_cc_flags(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint32_t *out_flags,
    int64_t *out_max_age);

int32_t fb_http_cache_etag_match(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint8_t weak);

int32_t fb_http_cache_if_none_match(
    const uint8_t *inm_ptr,
    uint64_t inm_len,
    const uint8_t *etag_ptr,
    uint64_t etag_len);

int32_t fb_http_cache_freshness_lifetime(
    const uint8_t *cc_ptr,
    uint64_t cc_len,
    int64_t date_secs,
    uint16_t status,
    uint8_t is_shared,
    int64_t *out_lifetime);

typedef struct FbCacheControlFull {
    uint32_t flags;
    uint32_t max_age;
    uint32_t max_stale;
    uint32_t min_fresh;
    uint32_t stale_while_revalidate;
} FbCacheControlFull;

#define FB_CCF_NO_CACHE      (1u)
#define FB_CCF_NO_STORE      (2u)
#define FB_CCF_PUBLIC        (4u)
#define FB_CCF_PRIVATE       (8u)
#define FB_CCF_IMMUTABLE     (16u)
#define FB_CCF_MAX_AGE_SET   (32u)
#define FB_CCF_MAX_STALE_SET (64u)
#define FB_CCF_MIN_FRESH_SET (128u)
#define FB_CCF_SWR_SET       (256u)

int32_t fb_http_cache_parse_cc_full(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    FbCacheControlFull *out_cc);

int32_t fb_http_tao_allows(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    const uint8_t *origin_ptr,
    uint64_t origin_len);

int32_t fb_http_clear_site_data_mask(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint8_t allow_cache,
    uint32_t *out_flags);

int32_t fb_http_is_valid_token(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_reasonable_header_value(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_find_token(
    const uint8_t *input_ptr,
    uint64_t input_len,
    const uint8_t *token_ptr,
    uint64_t token_len,
    const uint8_t *seps_ptr,
    uint64_t seps_len,
    uint64_t *out_off);

int32_t fb_http_parse_version(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_ver);

int32_t fb_http_split_header_line(
    const uint8_t *line_ptr,
    uint64_t line_len,
    uint64_t *out_name_len,
    uint64_t *out_val_off,
    uint64_t *out_val_len);

int32_t fb_http_parse_int64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_val,
    uint64_t *out_consumed);

int32_t fb_http_trim_ws_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_start,
    uint64_t *out_end);

int32_t fb_http_parse_content_length(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_val);

int32_t fb_http_parse_chunk_size(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t strict,
    uint32_t *out_size);

int32_t fb_http_chunk_line_valid(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t strict);

int32_t fb_http_parse_method(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_no_cors_safelisted_header(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_revalidation_header(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_forbidden_system_req_header(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_contains_forbidden_method(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_disposition_token_is_inline_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_parse_xfo_header(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_cors_unsafe_header_value(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_allowed_non_cors_language(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_override_method_header(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_parse_single_range(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t allow_ws,
    uint8_t *out_has_start,
    uint64_t *out_start,
    uint8_t *out_has_end,
    uint64_t *out_end);

int32_t fb_http_is_allowed_non_cors_ctype(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_srtp_parse_rtp_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_pt,
    uint16_t *out_seq,
    uint32_t *out_ts,
    uint32_t *out_ssrc);

int32_t fb_srtp_rtcp_packet_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_srtp_estimate_index(
    uint16_t s_l,
    uint32_t roc,
    uint16_t seq,
    uint32_t *out_roc,
    uint64_t *out_idx);

/* ---------- 45. Wave 20 (104 modules / 309 symbols): idna_uts46, cbor_webauthn, sctp_wire, stun_turn, zip_jar, dtls_record, socks_proxy, indexeddb_key, flac_wav_audio (Pure Blood) ---------- */

int32_t fb_idna_uts46_to_ascii(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_idna_uts46_to_unicode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_idna_uts46_is_ascii_ldh(
    uint8_t b);

int32_t fb_cbor_validate_strict(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_webauthn_parse_auth_data(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_flags,
    uint32_t *out_sign_count);

int32_t fb_webauthn_verify_rp_id(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *rp_ptr,
    uint64_t rp_len);

int32_t fb_sctp_crc32c(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_crc);

int32_t fb_sctp_validate_packet(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_sctp_parse_chunk_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_chunks);

int32_t fb_stun_parse_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_method,
    uint8_t *out_class,
    uint64_t *out_attrs);

int32_t fb_stun_fingerprint(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_fp);

int32_t fb_stun_verify_fingerprint(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_zip_probe_eocd(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_entries,
    uint8_t *out_is_omni,
    uint8_t *out_is_zip64);

int32_t fb_zip_entry_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_entries);

int32_t fb_zip_validate_entry_name(
    const uint8_t *name_ptr,
    uint64_t name_len);

int32_t fb_zip_extract_entry(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_dtls12_parse_record_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_content_type,
    uint16_t *out_epoch,
    uint64_t *out_seq,
    uint64_t *out_frag_len);

uint64_t fb_dtls13_reconstruct_seq(
    uint64_t expected,
    uint64_t truncated,
    uint8_t is_16bit);

int32_t fb_dtls_hvr_verify_cookie(
    const uint8_t *secret_ptr,
    uint64_t secret_len,
    const uint8_t *addr_ptr,
    uint64_t addr_len,
    const uint8_t *rand_ptr,
    uint64_t rand_len,
    const uint8_t *cookie_ptr,
    uint64_t cookie_len);

int32_t fb_socks5_build_greeting(
    uint8_t allow_user_pass,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_socks5_build_connect(
    const uint8_t *host_ptr,
    uint64_t host_len,
    uint16_t port,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_socks_should_bypass_proxy(
    const uint8_t *np_ptr,
    uint64_t np_len,
    const uint8_t *host_ptr,
    uint64_t host_len,
    uint16_t port);

int32_t fb_socks_is_onion(
    const uint8_t *host_ptr,
    uint64_t host_len);

int32_t fb_idb_encode_number_key(
    double val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_idb_validate_encoded_key(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_idb_compare_encoded_bytes(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_flac_probe_and_validate(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_sample_rate,
    uint8_t *out_channels,
    uint8_t *out_bps);

int32_t fb_wav_probe_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_sample_rate,
    uint16_t *out_channels,
    uint16_t *out_bps);

int32_t fb_flac_crc8(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_crc);

/* ============================================================================
 * Section 46: Wave 21 — URLPattern, Multipart MIME, HPACK H2, SVG Path,
 * MIME Sniff, RSS/Atom, JWT/JWS, Web Crypto KDF, DOM Sanitizer, CSS Color 4,
 * HTTP Auth, Accept Negotiation, CSS Media Queries (39 exports, 348 total)
 * ============================================================================ */

/* url_pattern (WHATWG URLPattern API) */
int32_t fb_urlpat_validate(
    const uint8_t *pat_ptr,
    uint64_t pat_len);

int32_t fb_urlpat_test(
    const uint8_t *pat_ptr,
    uint64_t pat_len,
    const uint8_t *url_ptr,
    uint64_t url_len,
    uint8_t ignore_case);

int32_t fb_urlpat_component_match(
    const uint8_t *pat_ptr,
    uint64_t pat_len,
    const uint8_t *val_ptr,
    uint64_t val_len);

/* multipart_mime (RFC 2046 / RFC 6266 / RFC 7578) */
int32_t fb_mime_part_count(
    const uint8_t *body_ptr,
    uint64_t body_len,
    const uint8_t *bnd_ptr,
    uint64_t bnd_len,
    uint64_t *out_count);

int32_t fb_mime_sanitize_filename(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mime_parse_disposition(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mime_is_valid_percent_escaped(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mime_contains_trailing_past_null(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mime_is_7bit_non_ascii(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mime_validate_rfc5987_utf8(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_lang_off,
    uint64_t *out_lang_len,
    uint64_t *out_val_off);

/* hpack_h2 (RFC 7541 HPACK / Huffman) */
int32_t fb_hpack_h2_huffman_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_hpack_h2_huffman_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

uint64_t fb_hpack_h2_static_count(void);

/* svg_path (SVG 2 Path Grammar & Arc-Length) */
int32_t fb_svg_path_validate(
    const uint8_t *d_ptr,
    uint64_t d_len);

int32_t fb_svg_path_seg_count(
    const uint8_t *d_ptr,
    uint64_t d_len,
    uint64_t *out_segs);

int32_t fb_svg_path_total_length(
    const uint8_t *d_ptr,
    uint64_t d_len,
    double tol,
    double *out_len);

/* mime_sniff (WHATWG MIME Sniffing Standard) */
int32_t fb_mime_sniff_unknown(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t apache_bug,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mime_sniff_image(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mime_sniff_is_binary(uint8_t b);

/* rss_atom (RSS 2.0 / Atom 1.0 Feed Parser) */
int32_t fb_feed_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_feed_parse_item_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_items);

int32_t fb_feed_sanitize_url(
    const uint8_t *url_ptr,
    uint64_t url_len);

/* jwt_jws (RFC 7515/7517/7519/7638) */
int32_t fb_jwt_parse_alg_ok(
    const uint8_t *alg_ptr,
    uint64_t alg_len);

int32_t fb_jwt_verify_hs256(
    const uint8_t *tok_ptr,
    uint64_t tok_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    int64_t now_secs,
    uint8_t require_exp);

int32_t fb_jwk_thumbprint_sha256(
    const uint8_t *jwk_ptr,
    uint64_t jwk_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* web_crypto_kdf (PBKDF2 / HKDF / TOTP SHA-256) */
int32_t fb_kdf_pbkdf2_sha256(
    const uint8_t *pw_ptr,
    uint64_t pw_len,
    const uint8_t *salt_ptr,
    uint64_t salt_len,
    uint32_t iterations,
    uint8_t *out_ptr,
    uint64_t out_len);

int32_t fb_kdf_hkdf_sha256(
    const uint8_t *salt_ptr,
    uint64_t salt_len,
    const uint8_t *ikm_ptr,
    uint64_t ikm_len,
    const uint8_t *info_ptr,
    uint64_t info_len,
    uint8_t *out_ptr,
    uint64_t out_len);

int32_t fb_kdf_totp_sha256(
    const uint8_t *secret_ptr,
    uint64_t secret_len,
    uint64_t unix_time,
    uint64_t step_secs,
    uint32_t digits,
    uint32_t *out_code);

/* dom_sanitizer (HTML / URL / Control-Char Sanitizer) */
int32_t fb_dom_sanitize_html(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_dom_sanitize_url(
    const uint8_t *url_ptr,
    uint64_t url_len);

int32_t fb_dom_sanitizer_strip_ctl(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* css_color4 (W3C CSS Color 4/5 + color-mix()) */
int32_t fb_color4_parse_rgba8(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_rgba);

int32_t fb_color4_contrast_ratio(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    double *out_ratio);

int32_t fb_color4_named_rgba8(
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint32_t *out_rgba);

/* http_auth (RFC 7615/7616/7617/6750) */
int32_t fb_http_auth_challenge_count(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint64_t *out_count);

int32_t fb_http_auth_encode_basic(
    const uint8_t *user_ptr,
    uint64_t user_len,
    const uint8_t *pass_ptr,
    uint64_t pass_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_http_auth_digest_sha256(
    const uint8_t *user_ptr,
    uint64_t user_len,
    const uint8_t *pass_ptr,
    uint64_t pass_len,
    const uint8_t *realm_ptr,
    uint64_t realm_len,
    const uint8_t *nonce_ptr,
    uint64_t nonce_len,
    const uint8_t *uri_ptr,
    uint64_t uri_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* accept_negotiation (RFC 9110 Accept / q-value / 103 Early Hints) */
int32_t fb_accept_parse_qvalue(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_milli_q);

int32_t fb_accept_negotiate_encoding(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_accept_early_hints_count(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint64_t *out_count);

/* css_media_queries (W3C Media Queries Level 4/5) */
int32_t fb_mq_eval_default(
    const uint8_t *q_ptr,
    uint64_t q_len);

int32_t fb_mq_eval_viewport(
    const uint8_t *q_ptr,
    uint64_t q_len,
    double width_px,
    double height_px,
    double dppx,
    uint8_t dark_mode);

int32_t fb_mq_length_to_px(
    double val,
    const uint8_t *unit_ptr,
    uint64_t unit_len,
    double root_font_px,
    double *out_px);

/* ============================================================================
 * Section 47: Wave 22 — CSS Calc, Grid Track, Flexbox, HTML5 Entities,
 * Transform3D, Easing, Gradient, SourceMap VLQ, HLS/DASH, URL Classifier,
 * Web Manifest (33 exports, 381 total)
 * ============================================================================ */

/* css_calc_expr (W3C CSS Values & Units 4) */
int32_t fb_calc_eval_length_px(
    const uint8_t *expr_ptr,
    uint64_t expr_len,
    double *out_px);

int32_t fb_calc_eval_number(
    const uint8_t *expr_ptr,
    uint64_t expr_len,
    double *out_val);

int32_t fb_calc_eval_angle_deg(
    const uint8_t *expr_ptr,
    uint64_t expr_len,
    double *out_deg);

/* css_grid_track (W3C CSS Grid Level 1/2) */
int32_t fb_grid_validate_tracks(
    const uint8_t *expr_ptr,
    uint64_t expr_len);

int32_t fb_grid_resolve_count(
    const uint8_t *expr_ptr,
    uint64_t expr_len,
    double container_size,
    double gap,
    uint64_t *out_count);

int32_t fb_grid_validate_area_row(
    const uint8_t *row_ptr,
    uint64_t row_len);

/* css_flexbox (W3C CSS Flexbox Level 1) */
int32_t fb_flex_layout_single_grow(
    double container_w,
    double item_w,
    double grow1,
    double grow2,
    double *out_w1,
    double *out_w2);

int32_t fb_flex_layout_gap_last_x(
    double container_w,
    double item_w,
    double gap,
    uint64_t count,
    double *out_last_x);

int32_t fb_flex_layout_wrap_height(
    double container_w,
    double item_w,
    double item_h,
    uint64_t count,
    double *out_bottom);

/* html5_entities (WHATWG HTML5 named character references) */
int32_t fb_ent_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t in_attr,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_ent_lookup_cp1(
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint32_t *out_cp1);

int32_t fb_ent_has_entity(
    const uint8_t *name_ptr,
    uint64_t name_len);

/* css_transform3d (W3C CSS Transforms 1/2) */
int32_t fb_xform_validate(
    const uint8_t *expr_ptr,
    uint64_t expr_len);

int32_t fb_xform_parse_det(
    const uint8_t *expr_ptr,
    uint64_t expr_len,
    double *out_det);

int32_t fb_xform_parse_point(
    const uint8_t *expr_ptr,
    uint64_t expr_len,
    double x,
    double y,
    double z,
    double *out_x,
    double *out_y,
    double *out_z);

/* css_easing (W3C CSS Easing 1/2 & Web Animations) */
int32_t fb_css_easing_validate(
    const uint8_t *spec_ptr,
    uint64_t spec_len);

int32_t fb_css_easing_eval(
    const uint8_t *spec_ptr,
    uint64_t spec_len,
    double progress,
    uint8_t before_flag,
    double *out_val);

int32_t fb_css_easing_cubic_bezier(
    double x1,
    double y1,
    double x2,
    double y2,
    double progress,
    double *out_val);

/* css_gradient (W3C CSS Images 3/4) */
int32_t fb_grad_validate(
    const uint8_t *spec_ptr,
    uint64_t spec_len);

int32_t fb_grad_stop_count(
    const uint8_t *spec_ptr,
    uint64_t spec_len,
    uint64_t *out_count);

int32_t fb_grad_sample_rgba8(
    const uint8_t *spec_ptr,
    uint64_t spec_len,
    double box_w,
    double box_h,
    double x,
    double y,
    uint32_t *out_rgba);

/* sourcemap_vlq (ECMA-426 Source Map v3) */
int32_t fb_smap_validate(
    const uint8_t *json_ptr,
    uint64_t json_len);

int32_t fb_smap_mapping_count(
    const uint8_t *json_ptr,
    uint64_t json_len,
    uint64_t *out_count);

int32_t fb_smap_vlq_decode_one(
    const uint8_t *s_ptr,
    uint64_t s_len,
    int64_t *out_val,
    uint64_t *out_next);

/* hls_dash_manifest (RFC 8216 HLS & MPEG-DASH MPD) */
int32_t fb_manifest_hls_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_manifest_dash_validate(
    const uint8_t *xml_ptr,
    uint64_t xml_len);

int32_t fb_manifest_iso8601_duration(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    double *out_secs);

/* url_classifier (Safe Browsing v4 & Tracking Protection) */
int32_t fb_url_classifier_canonicalize(
    const uint8_t *url_ptr,
    uint64_t url_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_url_classifier_expr_count(
    const uint8_t *url_ptr,
    uint64_t url_len,
    uint64_t *out_count);

int32_t fb_url_classifier_tracker_rule_valid(
    const uint8_t *rule_ptr,
    uint64_t rule_len);

/* web_manifest (W3C Web App Manifest) */
int32_t fb_wman_validate(
    const uint8_t *json_ptr,
    uint64_t json_len,
    const uint8_t *doc_ptr,
    uint64_t doc_len);

int32_t fb_wman_icon_count(
    const uint8_t *json_ptr,
    uint64_t json_len,
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    uint64_t *out_count);

int32_t fb_wman_in_scope(
    const uint8_t *json_ptr,
    uint64_t json_len,
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    const uint8_t *target_ptr,
    uint64_t target_len);

/* ============================================================================
 * Section 48: Wave 23 — CSS Font Face, Container Queries, moz::pkix Chain,
 * Web Push ECE, Counter Styles, PEM/PKCS#8, Intl PluralRules, CSS Box Model
 * (24 exports, 405 total — 400+ Symbol Milestone!)
 * ============================================================================ */

/* css_font_face (W3C CSS Fonts Level 4) */
int32_t fb_css_font_face_unicode_range_covers(
    const uint8_t *range_ptr,
    uint64_t range_len,
    uint32_t cp);

int32_t fb_css_font_face_validate_rule(
    const uint8_t *css_ptr,
    uint64_t css_len);

int32_t fb_css_font_face_parse_count(
    const uint8_t *css_ptr,
    uint64_t css_len,
    uint64_t *out_count);

/* css_container_queries (W3C @container & CSS Cascade 5 @layer) */
int32_t fb_cq_validate(
    const uint8_t *prelude_ptr,
    uint64_t prelude_len);

int32_t fb_cq_eval_inline(
    const uint8_t *prelude_ptr,
    uint64_t prelude_len,
    double inline_px,
    double block_px);

int32_t fb_cq_layer_compare(
    uint64_t rank_a,
    uint64_t rank_b,
    uint8_t important);

/* mozpkix_chain (RFC 5280 / moz::pkix / RFC 6960 OCSP) */
int32_t fb_pkix_ocsp_status(
    const uint8_t *der_ptr,
    uint64_t der_len,
    uint8_t *out_resp_status,
    uint8_t *out_cert_status);

int32_t fb_pkix_dns_in_subtree(
    const uint8_t *host_ptr,
    uint64_t host_len,
    const uint8_t *pat_ptr,
    uint64_t pat_len);

int32_t fb_pkix_pem_anchor_count(
    const uint8_t *pem_ptr,
    uint64_t pem_len,
    uint64_t *out_count);

/* web_push_ece (RFC 8188 aes128gcm / RFC 8291 Web Push) */
int32_t fb_ece_header_valid(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_ece_encrypt(
    const uint8_t *salt_ptr,
    uint64_t salt_len,
    const uint8_t *ikm_ptr,
    uint64_t ikm_len,
    uint32_t rs,
    const uint8_t *keyid_ptr,
    uint64_t keyid_len,
    const uint8_t *pt_ptr,
    uint64_t pt_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_ece_decrypt(
    const uint8_t *ikm_ptr,
    uint64_t ikm_len,
    const uint8_t *body_ptr,
    uint64_t body_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* css_counter_styles (W3C CSS Counter Styles Level 3) */
int32_t fb_cstyle_format(
    const uint8_t *name_ptr,
    uint64_t name_len,
    int64_t value,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_cstyle_format_marker(
    const uint8_t *name_ptr,
    uint64_t name_len,
    int64_t value,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_cstyle_validate(
    const uint8_t *name_ptr,
    uint64_t name_len,
    const uint8_t *body_ptr,
    uint64_t body_len);

/* pem_pkcs8 (RFC 7468 / 5958 / 5915 / 8017 / 5280) */
int32_t fb_pem_block_count(
    const uint8_t *text_ptr,
    uint64_t text_len,
    uint64_t *out_count);

int32_t fb_pem_pkcs8_validate(
    const uint8_t *der_ptr,
    uint64_t der_len);

int32_t fb_pem_spki_validate(
    const uint8_t *der_ptr,
    uint64_t der_len);

/* intl_plural_rules (CLDR 46 / ECMA-402 PluralRules & NumberFormat) */
int32_t fb_intl_plural_select_i64(
    const uint8_t *loc_ptr,
    uint64_t loc_len,
    uint8_t ordinal,
    int64_t n);

int32_t fb_intl_plural_select_str(
    const uint8_t *loc_ptr,
    uint64_t loc_len,
    uint8_t ordinal,
    const uint8_t *num_ptr,
    uint64_t num_len);

int32_t fb_intl_plural_format_number(
    const uint8_t *loc_ptr,
    uint64_t loc_len,
    double value,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* css_box_model (CSS Box 3 / Backgrounds 3 / Images 3) */
double fb_box_collapse_margins(
    double m1,
    double m2);

int32_t fb_box_validate_shadow(
    const uint8_t *val_ptr,
    uint64_t val_len);

int32_t fb_box_validate_radius(
    const uint8_t *val_ptr,
    uint64_t val_len);

/* ============================================================================
 * Section 49: Wave 24 — CSS Filter Ops, Blend/Compositing, Intl DateTimeFmt,
 * HTML5 Tree Rules, Structured Clone, JS Lexer, Fetch Security, ARIA A11y,
 * WOFF 1.0, Net IP/CIDR, JS RegExp, CSS Keyframes, CSS Custom Props
 * (39 exports, 444 total)
 * ============================================================================ */

/* css_filter_ops (W3C Filter Effects 1) */
int32_t fb_cfilter_validate(
    const uint8_t *raw_ptr,
    uint64_t raw_len);

int32_t fb_cfilter_op_count(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    uint64_t *out_count);

int32_t fb_cfilter_apply_rgba8(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint64_t w,
    uint64_t h);

/* css_blend_compositing (W3C Compositing & Blending 1) */
int32_t fb_blend_mode_valid(
    const uint8_t *raw_ptr,
    uint64_t raw_len);

int32_t fb_blend_op_valid(
    const uint8_t *raw_ptr,
    uint64_t raw_len);

int32_t fb_blend_pixel_rgba8(
    uint32_t dst_rgba,
    uint32_t src_rgba,
    const uint8_t *mode_ptr,
    uint64_t mode_len,
    double alpha,
    uint32_t *out_rgba);

/* intl_datetime_fmt (POSIX TZ DST & ECMA-402 DateTimeFormat / RelativeTime) */
int32_t fb_dtfmt_tz_valid(
    const uint8_t *spec_ptr,
    uint64_t spec_len);

int32_t fb_dtfmt_tz_offset_secs(
    const uint8_t *spec_ptr,
    uint64_t spec_len,
    int64_t unix_secs,
    int32_t *out_offset);

int32_t fb_dtfmt_relative(
    int64_t value,
    uint8_t unit_code,
    const uint8_t *loc_ptr,
    uint64_t loc_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* html5_tree_rules (WHATWG §13.2.4/13.2.6) */
int32_t fb_h5tree_is_void(
    const uint8_t *tag_ptr,
    uint64_t tag_len);

int32_t fb_h5tree_adjust_svg_tag(
    const uint8_t *tag_ptr,
    uint64_t tag_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_h5tree_repair_html(
    const uint8_t *html_ptr,
    uint64_t html_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* structured_clone (HTML Structured Clone binary codec) */
int32_t fb_sclone_roundtrip_i32(
    int32_t val,
    int32_t *out_val);

int32_t fb_sclone_roundtrip_f64(
    double val,
    double *out_val);

int32_t fb_sclone_validate(
    const uint8_t *buf_ptr,
    uint64_t buf_len);

/* js_lexer (ECMAScript 2025 Lexical Scanner) */
int32_t fb_jslex_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_jslex_token_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_jslex_is_keyword(
    const uint8_t *s_ptr,
    uint64_t s_len);

/* fetch_security (Fetch Guard, Referrer-Policy, COOP/COEP/CORP) */
int32_t fb_fetch_referrer_policy_parse(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len);

int32_t fb_fetch_is_forbidden_req_header(
    const uint8_t *name_ptr,
    uint64_t name_len,
    const uint8_t *val_ptr,
    uint64_t val_len);

int32_t fb_fetch_cross_origin_isolated(
    const uint8_t *coop_ptr,
    uint64_t coop_len,
    const uint8_t *coep_ptr,
    uint64_t coep_len);

/* aria_a11y (WAI-ARIA 1.2 / HTML-AAM 1.0 / AccName 1.2) */
int32_t fb_aria_resolve_role(
    const uint8_t *role_attr_ptr,
    uint64_t role_attr_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_aria_is_abstract_role(
    const uint8_t *role_ptr,
    uint64_t role_len);

int32_t fb_aria_name_from_content(
    const uint8_t *role_ptr,
    uint64_t role_len);

/* woff1 (W3C WOFF 1.0 -> SFNT) */
int32_t fb_woff1_validate_header(
    const uint8_t *buf_ptr,
    uint64_t buf_len);

int32_t fb_woff1_decompress_sfnt(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    uint8_t verify,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_woff1_extract_meta(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* net_ip_cidr (RFC 5952, PNA, SSRF, Secure Contexts) */
int32_t fb_net_ip_is_trustworthy(
    const uint8_t *scheme_ptr,
    uint64_t scheme_len,
    const uint8_t *host_ptr,
    uint64_t host_len);

int32_t fb_net_ip_is_ssrf_blocked(
    const uint8_t *ip_ptr,
    uint64_t ip_len);

int32_t fb_net_ip_canonical_ipv6(
    const uint8_t *ip_ptr,
    uint64_t ip_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* js_regexp_parser (ES2025 RegExp & Static ReDoS Analyzer) */
int32_t fb_jsre_validate(
    const uint8_t *pat_ptr,
    uint64_t pat_len,
    const uint8_t *flags_ptr,
    uint64_t flags_len);

int32_t fb_jsre_is_redos_exp(
    const uint8_t *pat_ptr,
    uint64_t pat_len,
    const uint8_t *flags_ptr,
    uint64_t flags_len);

int32_t fb_jsre_flags_valid(
    const uint8_t *flags_ptr,
    uint64_t flags_len);

/* css_keyframes_anim (CSS Animations 1/2) */
int32_t fb_kf_validate(
    const uint8_t *css_ptr,
    uint64_t css_len);

int32_t fb_kf_validate_shorthand(
    const uint8_t *raw_ptr,
    uint64_t raw_len);

int32_t fb_kf_parse_time_ms(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    double *out_ms);

/* css_custom_props (CSS Custom Properties var() & @property) */
int32_t fb_cprop_validate_property_rule(
    const uint8_t *css_ptr,
    uint64_t css_len);

int32_t fb_cprop_is_valid_length(
    const uint8_t *raw_ptr,
    uint64_t raw_len);

int32_t fb_cprop_is_valid_color(
    const uint8_t *raw_ptr,
    uint64_t raw_len);

/* ============================================================================
 * Section 50: Wave 25 — Post-Quantum Trifecta (ML-KEM-768, ML-DSA-65,
 * X25519MLKEM768), ECC (X25519/Ed25519/P-256/P-384), RSA-2048/4096, SHA3/BLAKE2,
 * Live X.509 Sig Verify, CSS Text Wrap, MP3/ID3, AV1 OBU (36 exports, 480 total)
 * ============================================================================ */

/* ed25519_x25519 (RFC 7748 & RFC 8032) */
int32_t fb_x25519_base(
    const uint8_t *sk_ptr,
    uint64_t sk_len,
    uint8_t *out32_ptr);

int32_t fb_x25519_dh(
    const uint8_t *sk_ptr,
    uint64_t sk_len,
    const uint8_t *peer_ptr,
    uint64_t peer_len,
    uint8_t *out32_ptr);

int32_t fb_ed25519_verify(
    const uint8_t *pk_ptr,
    uint64_t pk_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *sig_ptr,
    uint64_t sig_len);

/* css_text_wrap (CSS Text 3/4) */
int32_t fb_twrap_collapse_ws(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t mode_code,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_twrap_line_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_w,
    uint8_t balance,
    uint64_t *out_count);

int32_t fb_twrap_truncate_ellipsis(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_w,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ecdsa_p256 (NIST P-256 / RFC 6979) */
int32_t fb_p256_ecdh(
    const uint8_t *priv_ptr,
    uint64_t priv_len,
    const uint8_t *peer_ptr,
    uint64_t peer_len,
    uint8_t *out32_ptr);

int32_t fb_p256_verify_der(
    const uint8_t *pub_ptr,
    uint64_t pub_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *der_ptr,
    uint64_t der_len);

int32_t fb_p256_is_valid_point(
    const uint8_t *sec1_ptr,
    uint64_t sec1_len);

/* sha3_blake2 (FIPS 202 SHA3/SHAKE & RFC 7693 BLAKE2b) */
int32_t fb_sha3_256(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out32_ptr);

int32_t fb_sha3_shake256(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_len);

int32_t fb_blake2b(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    uint8_t *out_ptr,
    uint64_t out_len);

/* media_mp3_id3 (MPEG-1/2/2.5 & ID3v1/v2) */
int32_t fb_mp3_parse_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_bitrate_kbps,
    uint32_t *out_sample_rate,
    uint64_t *out_frame_len);

int32_t fb_mp3_has_id3v2(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mp3_has_id3v1(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* mlkem_768 (NIST FIPS 203 ML-KEM-768) */
int32_t fb_mlkem768_keygen(
    const uint8_t *d_ptr,
    uint64_t d_len,
    const uint8_t *z_ptr,
    uint64_t z_len,
    uint8_t *ek_out,
    uint8_t *dk_out);

int32_t fb_mlkem768_encaps(
    const uint8_t *ek_ptr,
    uint64_t ek_len,
    const uint8_t *m_ptr,
    uint64_t m_len,
    uint8_t *ct_out,
    uint8_t *ss_out);

int32_t fb_mlkem768_decaps(
    const uint8_t *dk_ptr,
    uint64_t dk_len,
    const uint8_t *ct_ptr,
    uint64_t ct_len,
    uint8_t *ss_out);

/* rsa_verify (RFC 8017 PKCS1-v1_5 & RSASSA-PSS) */
int32_t fb_rsa_verify_pkcs1_sha256(
    const uint8_t *n_ptr,
    uint64_t n_len,
    const uint8_t *e_ptr,
    uint64_t e_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *sig_ptr,
    uint64_t sig_len);

int32_t fb_rsa_verify_pkcs1_sha384(
    const uint8_t *n_ptr,
    uint64_t n_len,
    const uint8_t *e_ptr,
    uint64_t e_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *sig_ptr,
    uint64_t sig_len);

int32_t fb_rsa_verify_pss_sha256(
    const uint8_t *n_ptr,
    uint64_t n_len,
    const uint8_t *e_ptr,
    uint64_t e_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *sig_ptr,
    uint64_t sig_len,
    uint64_t salt_len);

/* ecdsa_p384 (NIST P-384 / RFC 6979) */
int32_t fb_p384_ecdh(
    const uint8_t *priv_ptr,
    uint64_t priv_len,
    const uint8_t *peer_ptr,
    uint64_t peer_len,
    uint8_t *out48_ptr);

int32_t fb_p384_verify_sha384(
    const uint8_t *pub_ptr,
    uint64_t pub_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *sig96_ptr,
    uint64_t sig96_len);

int32_t fb_p384_is_valid_point(
    const uint8_t *sec1_ptr,
    uint64_t sec1_len);

/* mldsa_65 (NIST FIPS 204 ML-DSA-65) */
int32_t fb_mldsa65_keygen(
    const uint8_t *xi_ptr,
    uint64_t xi_len,
    uint8_t *pk_out,
    uint8_t *sk_out);

int32_t fb_mldsa65_sign(
    const uint8_t *sk_ptr,
    uint64_t sk_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *rnd_ptr,
    uint64_t rnd_len,
    uint8_t *sig_out);

int32_t fb_mldsa65_verify(
    const uint8_t *pk_ptr,
    uint64_t pk_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *sig_ptr,
    uint64_t sig_len);

/* pq_hybrid_tls (IETF X25519MLKEM768 0x11EC) */
int32_t fb_pq_tls_client_keygen(
    const uint8_t *d_ptr,
    const uint8_t *z_ptr,
    const uint8_t *xsk_ptr,
    uint8_t *share_out,
    uint8_t *dk_out);

int32_t fb_pq_tls_server_encaps(
    const uint8_t *cshare_ptr,
    uint64_t cshare_len,
    const uint8_t *m_ptr,
    const uint8_t *xsk_ptr,
    uint8_t *sshare_out,
    uint8_t *ss64_out);

int32_t fb_pq_tls_client_decaps(
    const uint8_t *dk_ptr,
    const uint8_t *xsk_ptr,
    const uint8_t *sshare_ptr,
    uint64_t sshare_len,
    uint8_t *ss64_out);

/* media_av1_obu (AOMedia AV1 OBU / SeqHdr / av1C) */
int32_t fb_av1_parse_seq_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_profile,
    uint32_t *out_w,
    uint32_t *out_h,
    uint8_t *out_bitdepth);

int32_t fb_av1_parse_av1c(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_profile,
    uint8_t *out_level,
    uint8_t *out_bitdepth);

int32_t fb_av1_obu_header_valid(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* x509_sig_verify (Live X.509 RSA/ECDSA-P256/Ed25519 Signature Verifier) */
int32_t fb_x509sig_verify_cert(
    const uint8_t *cert_ptr,
    uint64_t cert_len,
    const uint8_t *issuer_ptr,
    uint64_t issuer_len);

int32_t fb_x509sig_verify_self_signed(
    const uint8_t *cert_ptr,
    uint64_t cert_len);

int32_t fb_x509sig_parse_parts_ok(
    const uint8_t *cert_ptr,
    uint64_t cert_len);

/* ============================================================================
 * Section 51: Wave 26 — SLH-DSA-128f (FIPS 205), H.264/AVC, Plane Split BSP,
 * Euclid 2D/3D, Lyon Bezier Geometry (20 exports, 500 TOTAL GRAND MILESTONE!)
 * ============================================================================ */

/* slhdsa_128f (NIST FIPS 205 SLH-DSA-SHA2-128f) */
int32_t fb_slhdsa128f_keygen(
    const uint8_t *sk_seed_ptr,
    const uint8_t *sk_prf_ptr,
    const uint8_t *pk_seed_ptr,
    uint8_t *pk_out32,
    uint8_t *sk_out64);

int32_t fb_slhdsa128f_sign(
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *sk_ptr,
    uint64_t sk_len,
    uint8_t *sig_out17088);

int32_t fb_slhdsa128f_verify(
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *sig_ptr,
    uint64_t sig_len,
    const uint8_t *pk_ptr,
    uint64_t pk_len);

uint64_t fb_slhdsa128f_sig_len(void);

/* media_h264_avc (ITU-T H.264/AVC Annex-B, AVCC, SPS/PPS, avcC) */
int32_t fb_h264_has_idr_annexb(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_h264_parse_sps(
    const uint8_t *nal_ptr,
    uint64_t nal_len,
    uint8_t *out_profile,
    uint8_t *out_level,
    uint32_t *out_w,
    uint32_t *out_h);

int32_t fb_h264_parse_avcc(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_profile,
    uint8_t *out_level,
    uint8_t *out_len_size);

int32_t fb_h264_codec_string(
    uint8_t profile_idc,
    uint8_t constraint_flags,
    uint8_t level_idc,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* plane_split (WebRender 3D BSP Polygon Splitter) */
double fb_psplit_rect_area(
    double x,
    double y,
    double w,
    double h,
    double z);

uint64_t fb_psplit_bsp_two_rects_count(
    double z1,
    double z2);

int32_t fb_psplit_plane_dist(
    double nx,
    double ny,
    double nz,
    double offset,
    double px,
    double py,
    double pz,
    double *out_dist);

double fb_psplit_vec3_dot(
    double ax,
    double ay,
    double az,
    double bx,
    double by,
    double bz);

/* euclid_geom (WebRender 2D/3D Geometry & Transforms) */
double fb_euclid_vec2_dot(
    double ax,
    double ay,
    double bx,
    double by);

double fb_euclid_vec3_len(
    double x,
    double y,
    double z);

double fb_euclid_t2d_det(
    double sx,
    double sy,
    double angle_rad);

int32_t fb_euclid_t3d_project(
    double persp_d,
    double px,
    double py,
    double pz,
    double *out_x,
    double *out_y);

/* lyon_geom (2D Line / Quadratic / Cubic Bezier Geometry) */
double fb_lyon_line_len(
    double x0,
    double y0,
    double x1,
    double y1);

int32_t fb_lyon_line_intersects(
    double ax0,
    double ay0,
    double ax1,
    double ay1,
    double bx0,
    double by0,
    double bx1,
    double by1);

uint64_t fb_lyon_quad_flatten_count(
    double x0,
    double y0,
    double cx,
    double cy,
    double x1,
    double y1,
    double tol);

double fb_lyon_cubic_bbox_width(
    double x0,
    double y0,
    double c1x,
    double c1y,
    double c2x,
    double c2y,
    double x1,
    double y1);

/* ============================================================================
 * Section 52: Wave 27 — clap_builder, indexmap, sql_parser, memchr_two_way,
 * opentype_shaper, uuid_rfc9562, bincode_wire, canvas2d_raster
 * (32 exports, 174 modules / 532 fb_* T symbols)
 * ============================================================================ */

/* clap_builder (CLI parser & formatter) */
uint64_t fb_clap_help_len(
    const uint8_t *name_ptr,
    uint64_t name_len,
    const uint8_t *about_ptr,
    uint64_t about_len,
    const uint8_t *ver_ptr,
    uint64_t ver_len);

int32_t fb_clap_format_version(
    const uint8_t *name_ptr,
    uint64_t name_len,
    const uint8_t *ver_ptr,
    uint64_t ver_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_clap_validate_flag(
    const uint8_t *flag_ptr,
    uint64_t flag_len);

uint64_t fb_clap_parse_kv_len(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *val_ptr,
    uint64_t val_len);

/* indexmap (Robin-Hood insertion-order IndexMap) */
uint64_t fb_idxmap_hash_str(
    const uint8_t *ptr,
    uint64_t len);

uint64_t fb_idxmap_mix_u64(
    uint64_t x);

uint64_t fb_idxmap_table_cap_for(
    uint64_t want);

uint64_t fb_idxmap_probe_dist(
    uint64_t slot,
    uint64_t hash,
    uint64_t mask);

/* sql_parser (SQLite/ANSI SQL lexer, AST & bind-param extractor) */
int32_t fb_sql_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_sql_stmt_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_sql_token_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_sql_bind_param_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

/* memchr_two_way (SWAR memchr + Crochemore-Perrin Two-Way memmem) */
int32_t fb_memchr_find(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    uint8_t needle,
    uint64_t *out_idx);

int32_t fb_memchr_rfind(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    uint8_t needle,
    uint64_t *out_idx);

int32_t fb_memchr_count(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    uint8_t needle,
    uint64_t *out_count);

int32_t fb_memmem_find(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *nee_ptr,
    uint64_t nee_len,
    uint64_t *out_idx);

/* opentype_shaper (cmap/GSUB/GPOS/kern/hmtx text shaper) */
int32_t fb_ot_validate_sfnt(
    const uint8_t *sfnt_ptr,
    uint64_t sfnt_len,
    uint16_t *out_num_glyphs);

int32_t fb_ot_cmap_lookup(
    const uint8_t *sfnt_ptr,
    uint64_t sfnt_len,
    uint32_t codepoint,
    uint16_t *out_gid);

int32_t fb_ot_kern_pair(
    const uint8_t *sfnt_ptr,
    uint64_t sfnt_len,
    uint16_t left_gid,
    uint16_t right_gid,
    int32_t *out_adj);

int32_t fb_ot_shape_glyph_count(
    const uint8_t *sfnt_ptr,
    uint64_t sfnt_len,
    const uint8_t *text_ptr,
    uint64_t text_len,
    uint64_t *out_count);

/* uuid_rfc9562 (RFC 9562 UUID v1-v8 & Crockford Base32 ULID) */
int32_t fb_uuid_validate(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_version);

int32_t fb_uuid_v4_from_bytes(
    const uint8_t *rand_ptr,
    uint64_t rand_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_uuid_v7_from_ms(
    uint64_t unix_ms,
    uint16_t rand_a,
    const uint8_t *rand_b_ptr,
    uint64_t rand_b_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_uuid_ulid_encode(
    const uint8_t *bytes_ptr,
    uint64_t bytes_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* bincode_wire (bincode v1 LE & v2 varint IPC codec) */
int32_t fb_bincode_v2_encode_u64(
    uint64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_bincode_v2_decode_u64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_val);

int32_t fb_bincode_v1_encode_u64(
    uint64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_bincode_v1_decode_u64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_val);

/* canvas2d_raster (AA Canvas2D rasterizer, stroker & blend compositor) */
int32_t fb_c2d_valid_dims(
    uint64_t width,
    uint64_t height);

int32_t fb_c2d_fill_rect_pixel_alpha(
    uint64_t w,
    uint64_t h,
    double rx,
    double ry,
    double rw,
    double rh,
    uint64_t px,
    uint64_t py,
    uint8_t *out_alpha);

int32_t fb_c2d_evenodd_hole_alpha(
    uint64_t size,
    double outer_pad,
    double inner_pad,
    uint8_t *out_alpha);

uint64_t fb_c2d_arc_flatten_count(
    double cx,
    double cy,
    double radius,
    double tol);

/* ============================================================================
 * Section 53: Wave 28 — protobuf_wire, tar_archive, js_ast_parser,
 * js_eval_vm, wasm_interp, svg_dom_raster
 * (24 exports, 180 modules / 556 fb_* T symbols)
 * ============================================================================ */

/* protobuf_wire (Protobuf v2/v3 & SafeBrowsing v4) */
int32_t fb_pb_validate_threat_entry_set(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint64_t fb_pb_zigzag_encode_i64(
    int64_t x);

int64_t fb_pb_zigzag_decode_i64(
    uint64_t u);

int32_t fb_pb_validate_raw_hashes(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* tar_archive (USTAR/PAX/GNU TAR + gzip/zstd) */
int32_t fb_tar_detect_format(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_tar_is_gzip(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_tar_crc32_ieee(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_tar_validate_safe_path(
    const uint8_t *path_ptr,
    uint64_t path_len);

/* js_ast_parser (ES2025 recursive-descent + Pratt AST parser) */
int32_t fb_jsast_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_jsast_node_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_jsast_count_returns(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_jsast_count_functions(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

/* js_eval_vm (fuel-metered ES2025 interpreter) */
int32_t fb_jsvm_eval_ok(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_jsvm_eval_num(
    const uint8_t *src_ptr,
    uint64_t src_len,
    double *out_num);

int32_t fb_jsvm_eval_bool(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_bool);

int32_t fb_jsvm_eval_typeof(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* wasm_interp (fuel-metered WebAssembly 1.0 MVP stack VM) */
int32_t fb_wasm_interp_validate_decode(
    const uint8_t *wasm_ptr,
    uint64_t wasm_len);

int32_t fb_wasm_interp_eval_i32_0(
    const uint8_t *wasm_ptr,
    uint64_t wasm_len,
    const uint8_t *fn_ptr,
    uint64_t fn_len,
    uint64_t max_steps,
    int32_t *out_val);

int32_t fb_wasm_interp_eval_i32_1(
    const uint8_t *wasm_ptr,
    uint64_t wasm_len,
    const uint8_t *fn_ptr,
    uint64_t fn_len,
    int32_t arg0,
    uint64_t max_steps,
    int32_t *out_val);

int32_t fb_wasm_interp_eval_i32_2(
    const uint8_t *wasm_ptr,
    uint64_t wasm_len,
    const uint8_t *fn_ptr,
    uint64_t fn_len,
    int32_t arg0,
    int32_t arg1,
    uint64_t max_steps,
    int32_t *out_val);

/* svg_dom_raster (anti-aliased SVG 1.1/2.0 DOM rasterizer) */
int32_t fb_svg_valid_dims(
    uint64_t width,
    uint64_t height);

int32_t fb_svg_render_covered_count(
    const uint8_t *svg_ptr,
    uint64_t svg_len,
    uint64_t target_w,
    uint64_t target_h,
    uint64_t *out_count);

int32_t fb_svg_render_aa_count(
    const uint8_t *svg_ptr,
    uint64_t svg_len,
    uint64_t target_w,
    uint64_t target_h,
    uint64_t *out_count);

int32_t fb_svg_render_pixel_rgba(
    const uint8_t *svg_ptr,
    uint64_t svg_len,
    uint64_t target_w,
    uint64_t target_h,
    uint64_t px,
    uint64_t py,
    uint32_t *out_rgba);

/* ============================================================================
 * Section 54: Wave 29 — js_dom_bridge, js_web_apis, wasm_wasi_p1,
 * yaml_parser, markdown_gfm (20 exports, 185 modules / 576 fb_* T symbols)
 * ============================================================================ */

/* js_dom_bridge (DOM + CSS selectors + event closures) */
int32_t fb_jsdom_eval_ok(
    const uint8_t *script_ptr,
    uint64_t script_len,
    uint64_t max_steps);

int32_t fb_jsdom_query_count(
    const uint8_t *script_ptr,
    uint64_t script_len,
    const uint8_t *sel_ptr,
    uint64_t sel_len,
    uint64_t max_steps,
    uint64_t *out_count);

int32_t fb_jsdom_has_id(
    const uint8_t *script_ptr,
    uint64_t script_len,
    const uint8_t *id_ptr,
    uint64_t id_len,
    uint64_t max_steps);

int32_t fb_jsdom_dispatch_click_count(
    const uint8_t *script_ptr,
    uint64_t script_len,
    const uint8_t *id_ptr,
    uint64_t id_len,
    uint64_t max_steps,
    uint64_t *out_count);

/* js_web_apis (WHATWG Core Web APIs & HTML event loop) */
int32_t fb_webapi_btoa(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_webapi_atob(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_webapi_encode_uri(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_webapi_drain_ticks(
    const uint8_t *script_ptr,
    uint64_t script_len,
    uint64_t max_steps,
    uint64_t max_ticks,
    uint64_t *out_ticks);

/* wasm_wasi_p1 (sandboxed WASI Preview 1 host) */
int32_t fb_wasi_run_start(
    const uint8_t *wasm_ptr,
    uint64_t wasm_len,
    uint64_t max_steps,
    uint32_t *out_exit_code);

int32_t fb_wasi_run_stdout_len(
    const uint8_t *wasm_ptr,
    uint64_t wasm_len,
    uint64_t max_steps,
    uint64_t *out_len);

int32_t fb_wasi_run_stdout(
    const uint8_t *wasm_ptr,
    uint64_t wasm_len,
    uint64_t max_steps,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_wasi_run_stderr_len(
    const uint8_t *wasm_ptr,
    uint64_t wasm_len,
    uint64_t max_steps,
    uint64_t *out_len);

/* yaml_parser (YAML 1.2 Core Schema + billion-laughs guard) */
int32_t fb_yaml_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_yaml_node_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_yaml_doc_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_yaml_to_json(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* markdown_gfm (CommonMark + GFM safe HTML renderer) */
int32_t fb_md_is_safe_url(
    const uint8_t *url_ptr,
    uint64_t url_len);

int32_t fb_md_to_html_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);

int32_t fb_md_to_html(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_md_sanitize_url(
    const uint8_t *url_ptr,
    uint64_t url_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ============================================================================
 * Section 55: Wave 30 — csv_tsv, diff_myers, libpref_parser, ini_parser,
 * pac_proxy_match, happy_eyeballs
 * (24 exports, 191 modules / 600 fb_* T symbols GRAND MILESTONE!)
 * ============================================================================ */

/* csv_tsv (RFC 4180 CSV/TSV & formula-injection sanitizer) */
int32_t fb_csv_validate_strict(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_csv_row_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_rows);

int32_t fb_tsv_row_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_rows);

int32_t fb_csv_sanitize_formula(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* diff_myers (Myers O(ND), unified patch & 3-way merge) */
int32_t fb_diff_edit_distance(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint64_t max_d,
    uint64_t *out_d);

int32_t fb_diff_token_distance(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint64_t max_d,
    uint64_t *out_d);

int32_t fb_diff_unified_len(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint64_t context,
    uint64_t max_d,
    uint64_t *out_len);

int32_t fb_diff_merge3_clean(
    const uint8_t *base_ptr,
    uint64_t base_len,
    const uint8_t *ours_ptr,
    uint64_t ours_len,
    const uint8_t *theirs_ptr,
    uint64_t theirs_len,
    uint64_t max_d);

/* libpref_parser (Mozilla prefs.js / user.js / all.js parser) */
int32_t fb_libpref_parse_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t is_user,
    uint64_t *out_entries,
    uint64_t *out_errors);

int32_t fb_libpref_validate_default(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_libpref_validate_user(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_libpref_error_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t is_user,
    uint64_t *out_errors);

/* ini_parser (Mozilla nsINIParser & profiles.ini) */
int32_t fb_ini_parse_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_sections,
    uint64_t *out_entries);

int32_t fb_ini_validate_strict(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_ini_section_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_sections);

int32_t fb_ini_profile_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_profiles);

/* pac_proxy_match (Mozilla PAC built-ins & directive parser) */
int32_t fb_pac_sh_exp_match(
    const uint8_t *text_ptr,
    uint64_t text_len,
    const uint8_t *pat_ptr,
    uint64_t pat_len);

int32_t fb_pac_is_in_net(
    const uint8_t *ip_ptr,
    uint64_t ip_len,
    const uint8_t *pat_ptr,
    uint64_t pat_len,
    const uint8_t *mask_ptr,
    uint64_t mask_len);

int32_t fb_pac_parse_count(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    uint64_t *out_count);

uint64_t fb_pac_dns_domain_levels(
    const uint8_t *host_ptr,
    uint64_t host_len);

/* happy_eyeballs (/etc/hosts, resolv.conf, RFC 6724 & RFC 8305) */
int32_t fb_he_hosts_lookup_count(
    const uint8_t *hosts_ptr,
    uint64_t hosts_len,
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint64_t *out_count);

int32_t fb_he_resolv_nameserver_count(
    const uint8_t *conf_ptr,
    uint64_t conf_len,
    uint64_t *out_count);

int32_t fb_he_rfc6724_precedence(
    const uint8_t *ip_ptr,
    uint64_t ip_len,
    uint32_t *out_prec);

int32_t fb_he_rfc6724_label(
    const uint8_t *ip_ptr,
    uint64_t ip_len,
    uint32_t *out_label);

/* =========================================================================
 * Section 56: Wave 31 (11 modules, 44 exports -> 202 modules / 644 fb_* T)
 *   noise_protocol, argon2_scrypt, hpke_rfc9180, ech_config, robots_txt,
 *   intl_collator, ohttp_e2e, xchacha_gcm_siv, http_fetch_pipeline,
 *   webidl_parser, xpidl_parser
 * ========================================================================= */

/* noise_protocol */
int32_t fb_noise_protocol_name_len(
    uint32_t pattern_id,
    uint32_t cipher_id,
    uint64_t *out_len);

int32_t fb_noise_keypair_pubkey(
    const uint8_t *secret_ptr,
    uint64_t secret_len,
    uint8_t *out_pk_ptr,
    uint64_t out_pk_cap);

int32_t fb_noise_cipher_encrypt(
    uint32_t cipher_id,
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *ad_ptr,
    uint64_t ad_len,
    const uint8_t *pt_ptr,
    uint64_t pt_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_noise_cipher_decrypt(
    uint32_t cipher_id,
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *ad_ptr,
    uint64_t ad_len,
    const uint8_t *ct_ptr,
    uint64_t ct_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* argon2_scrypt */
int32_t fb_kdf_argon2_hash(
    uint32_t alg,
    const uint8_t *pw_ptr,
    uint64_t pw_len,
    const uint8_t *salt_ptr,
    uint64_t salt_len,
    uint32_t m_kib,
    uint32_t t_cost,
    uint32_t lanes,
    uint8_t *out_ptr,
    uint64_t out_len);

int32_t fb_kdf_argon2_verify_phc(
    const uint8_t *pw_ptr,
    uint64_t pw_len,
    const uint8_t *phc_ptr,
    uint64_t phc_len);

int32_t fb_kdf_scrypt_derive(
    const uint8_t *pw_ptr,
    uint64_t pw_len,
    const uint8_t *salt_ptr,
    uint64_t salt_len,
    uint32_t n,
    uint32_t r,
    uint32_t p,
    uint8_t *out_ptr,
    uint64_t out_len);

int32_t fb_kdf_argon2_h_prime(
    const uint8_t *in_ptr,
    uint64_t in_len,
    uint8_t *out_ptr,
    uint64_t out_len);

/* hpke_rfc9180 */
int32_t fb_hpke_aead_key_len(
    uint16_t aead_id,
    uint64_t *out_len);

int32_t fb_hpke_derive_x25519_pub(
    const uint8_t *ikm_ptr,
    uint64_t ikm_len,
    uint8_t *out_pk_ptr,
    uint64_t out_pk_cap);

int32_t fb_hpke_seal_base(
    uint16_t aead_id,
    const uint8_t *pkr_ptr,
    uint64_t pkr_len,
    const uint8_t *info_ptr,
    uint64_t info_len,
    const uint8_t *aad_ptr,
    uint64_t aad_len,
    const uint8_t *pt_ptr,
    uint64_t pt_len,
    const uint8_t *ikme_ptr,
    uint64_t ikme_len,
    uint8_t *out_enc_ptr,
    uint64_t out_enc_cap,
    uint8_t *out_ct_ptr,
    uint64_t out_ct_cap,
    uint64_t *out_ct_len);

int32_t fb_hpke_open_base(
    uint16_t aead_id,
    const uint8_t *enc_ptr,
    uint64_t enc_len,
    const uint8_t *skr_ptr,
    uint64_t skr_len,
    const uint8_t *info_ptr,
    uint64_t info_len,
    const uint8_t *aad_ptr,
    uint64_t aad_len,
    const uint8_t *ct_ptr,
    uint64_t ct_len,
    uint8_t *out_pt_ptr,
    uint64_t out_pt_cap,
    uint64_t *out_pt_len);

/* ech_config */
int32_t fb_ech_validate_config_list(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ech_is_valid_public_name(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint64_t fb_ech_compute_inner_padding(
    uint64_t encoded_len,
    uint64_t sni_len,
    uint64_t max_name_len);

int32_t fb_ech_validate_outer_exts(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

/* robots_txt */
int32_t fb_robots_is_allowed(
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    const uint8_t *ua_ptr,
    uint64_t ua_len,
    const uint8_t *path_ptr,
    uint64_t path_len);

int32_t fb_robots_group_count(
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    uint64_t *out_groups,
    uint64_t *out_sitemaps);

int32_t fb_robots_check_priority(
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    const uint8_t *ua_ptr,
    uint64_t ua_len,
    const uint8_t *path_ptr,
    uint64_t path_len,
    int32_t *out_allowed,
    uint64_t *out_prio);

int32_t fb_robots_is_truncated(
    const uint8_t *doc_ptr,
    uint64_t doc_len);

/* intl_collator */
int32_t fb_intl_collator_compare(
    const uint8_t *locale_ptr,
    uint64_t locale_len,
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint32_t sensitivity,
    int32_t numeric,
    int32_t ignore_punct,
    int32_t *out_ord);

int32_t fb_intl_collator_compare_default(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    int32_t *out_ord);

int32_t fb_intl_collator_compare_numeric(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    int32_t *out_ord);

int32_t fb_intl_collator_is_ignorable_punct(uint32_t cp);

/* ohttp_e2e */
int32_t fb_ohttp_validate_key_config(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_key_id);

int32_t fb_ohttp_validate_key_config_list(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ohttp_encap_req_len(
    const uint8_t *cfg_ptr,
    uint64_t cfg_len,
    const uint8_t *bhttp_ptr,
    uint64_t bhttp_len,
    const uint8_t *ikm_ptr,
    uint64_t ikm_len,
    uint64_t *out_len);

int32_t fb_ohttp_roundtrip_check(
    const uint8_t *cfg_ptr,
    uint64_t cfg_len,
    const uint8_t *skr_ptr,
    uint64_t skr_len,
    const uint8_t *bhttp_ptr,
    uint64_t bhttp_len,
    const uint8_t *ikm_ptr,
    uint64_t ikm_len);

/* xchacha_gcm_siv */
int32_t fb_xchacha_poly1305_seal(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *nonce_ptr,
    uint64_t nonce_len,
    const uint8_t *aad_ptr,
    uint64_t aad_len,
    const uint8_t *pt_ptr,
    uint64_t pt_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_xchacha_poly1305_open(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *nonce_ptr,
    uint64_t nonce_len,
    const uint8_t *aad_ptr,
    uint64_t aad_len,
    const uint8_t *ct_ptr,
    uint64_t ct_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_gcmsiv_seal(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *nonce_ptr,
    uint64_t nonce_len,
    const uint8_t *aad_ptr,
    uint64_t aad_len,
    const uint8_t *pt_ptr,
    uint64_t pt_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_gcmsiv_open(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *nonce_ptr,
    uint64_t nonce_len,
    const uint8_t *aad_ptr,
    uint64_t aad_len,
    const uint8_t *ct_ptr,
    uint64_t ct_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* http_fetch_pipeline */
int32_t fb_fetch_prepare_get_wire_len(
    const uint8_t *url_ptr,
    uint64_t url_len,
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    uint64_t *out_len);

int32_t fb_fetch_process_resp_status(
    const uint8_t *url_ptr,
    uint64_t url_len,
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    int64_t now_unix,
    uint16_t *out_status);

int32_t fb_fetch_roundtrip_cache_hit(
    const uint8_t *url_ptr,
    uint64_t url_len,
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    int64_t now_unix);

int32_t fb_fetch_corp_allows(
    const uint8_t *url_ptr,
    uint64_t url_len,
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    int64_t now_unix);

/* webidl_parser */
int32_t fb_webidl_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_webidl_parse_counts(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_ifaces,
    uint64_t *out_dicts,
    uint64_t *out_enums,
    uint64_t *out_members);

int32_t fb_webidl_token_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_tokens);

int32_t fb_webidl_typedef_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_typedefs);

/* xpidl_parser */
int32_t fb_xpidl_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_xpidl_parse_counts(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_ifaces,
    uint64_t *out_typedefs,
    uint64_t *out_cenums);

int32_t fb_xpidl_token_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_tokens);

int32_t fb_xpidl_first_iface_members(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_attrs,
    uint64_t *out_methods,
    uint64_t *out_consts);

/* =========================================================================
 * Section 57: Wave 32 (8 modules, 32 exports -> 210 modules / 676 fb_* T)
 *   media_vp9_ivf, media_opus_hdr, media_aac_adts, icc_profile,
 *   exif_meta, wayland_wire, dbus_wire, xkb_keymap
 * ========================================================================= */

/* media_vp9_ivf */
int32_t fb_vp9_parse_ivf(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_w,
    uint16_t *out_h,
    uint32_t *out_frames);

int32_t fb_vp9_parse_frame_hdr(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_w,
    uint32_t *out_h,
    uint8_t *out_profile,
    uint8_t *out_bit_depth);

int32_t fb_vp9_split_superframe(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_vp9_parse_vpcc(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* media_opus_hdr */
int32_t fb_opus_parse_head(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_channels,
    uint16_t *out_pre_skip,
    uint32_t *out_sample_rate);

int32_t fb_opus_parse_tags(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_comment_count);

int32_t fb_opus_parse_packet(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_frames,
    uint32_t *out_samples_48k);

uint32_t fb_opus_toc_samples_48k(uint8_t cfg);

/* media_aac_adts */
int32_t fb_aac_parse_adts_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_sample_rate,
    uint8_t *out_channels,
    uint16_t *out_frame_len);

int32_t fb_aac_scan_adts_stream(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_frames,
    uint64_t *out_duration_ms);

int32_t fb_aac_parse_asc(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_aac_extract_esds_asc(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* icc_profile */
int32_t fb_icc_parse_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ver_major,
    uint8_t *out_ver_minor,
    uint64_t *out_tag_count);

int32_t fb_icc_has_matrix_trc(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_icc_transform_rgb_to_srgb(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t *out_r,
    uint8_t *out_g,
    uint8_t *out_b);

double fb_icc_srgb_oetf(double linear);

/* exif_meta */
int32_t fb_exif_parse_jpeg(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_orient);

int32_t fb_exif_parse_tiff(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_orient);

int32_t fb_exif_strip_jpeg(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_exif_apply_orientation_rgba8(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t w,
    uint64_t h,
    uint8_t orient,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_w,
    uint64_t *out_h);

/* wayland_wire */
int32_t fb_wl_fixed_from_double(double val);

double fb_wl_fixed_to_double(int32_t val);

int32_t fb_wl_decode_msg_hdr(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_obj_id,
    uint16_t *out_opcode,
    uint64_t *out_size);

int32_t fb_wl_split_messages(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count,
    uint64_t *out_consumed);

/* dbus_wire */
int32_t fb_dbus_validate_signature(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dbus_validate_object_path(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dbus_decode_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_msg_type,
    uint32_t *out_serial);

int32_t fb_dbus_build_hello(
    uint32_t serial,
    uint8_t big_endian,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* xkb_keymap */
int32_t fb_xkb_evdev_to_dom_code(
    uint32_t evdev,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_xkb_keysym_to_dom_key(
    uint32_t keysym,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_xkb_translate_evdev(
    uint32_t evdev,
    uint32_t layout_id,
    uint32_t mods_bits,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_xkb_compose_keysym(
    uint32_t dead_id,
    uint32_t sym,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* =========================================================================
 * Section 58: Wave 33 (8 modules, 32 exports -> 218 modules / 708 fb_* T)
 *   media_pssh_cenc, fluent_langneg, media_h265_hevc, xmldecl,
 *   webrtc_rtp_rtcp, cobs_wire, canonical_json, bit_set
 * ========================================================================= */

/* media_pssh_cenc */
int32_t fb_pssh_classify_system_id(
    const uint8_t *sid_ptr,
    uint64_t sid_len);

int32_t fb_pssh_parse_cenc_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_pssh_parse_cenc_keys(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_key_count);

int32_t fb_pssh_encode_cenc_box(
    const uint8_t *sid_ptr,
    uint64_t sid_len,
    const uint8_t *keys_ptr,
    uint64_t key_count,
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* fluent_langneg */
int32_t fb_langneg_parse_accepted(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_langneg_parse_accepted_weighted(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_langneg_negotiate(
    const uint8_t *req_ptr,
    uint64_t req_len,
    const uint8_t *avail_ptr,
    uint64_t avail_len,
    const uint8_t *def_ptr,
    uint64_t def_len,
    int32_t strategy,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_langneg_matches(
    const uint8_t *avail_ptr,
    uint64_t avail_len,
    const uint8_t *req_ptr,
    uint64_t req_len,
    int32_t avail_as_range,
    int32_t req_as_range);

/* media_h265_hevc */
int32_t fb_hevc_parse_nal_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_nal_type,
    uint8_t *out_layer_id,
    uint8_t *out_temporal_id);

int32_t fb_hevc_is_irap(uint8_t nal_type);

int32_t fb_hevc_parse_hvcc_codec_str(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_hevc_parse_sps(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_width,
    uint32_t *out_height,
    uint8_t *out_bit_depth);

/* xmldecl */
int32_t fb_xmldecl_parse(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_xmldecl_parse_bogo_label(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_xmldecl_canonical_label(
    const uint8_t *lbl_ptr,
    uint64_t lbl_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_xmldecl_parse_strict(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t *out_version,
    int32_t *out_standalone,
    uint64_t *out_end_offset,
    uint8_t *out_enc_ptr,
    uint64_t out_enc_cap,
    uint64_t *out_enc_len);

/* webrtc_rtp_rtcp */
int32_t fb_rtp_classify_demux(
    const uint8_t *pkt_ptr,
    uint64_t pkt_len);

int32_t fb_rtp_parse_header(
    const uint8_t *pkt_ptr,
    uint64_t pkt_len,
    uint8_t *out_pt,
    uint16_t *out_seq,
    uint32_t *out_ts,
    uint32_t *out_ssrc);

int32_t fb_rtcp_parse_count(
    const uint8_t *pkt_ptr,
    uint64_t pkt_len,
    uint64_t *out_count);

int32_t fb_rtcp_build_pli(
    uint32_t sender_ssrc,
    uint32_t media_ssrc,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* cobs_wire */
uint64_t fb_cobs_max_encoded_len(uint64_t source_len);

int32_t fb_cobs_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_cobs_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_cobs_encode_with_sentinel(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t sentinel,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* canonical_json */
int32_t fb_cjson_canonicalize(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_cjson_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_cjson_normalize_number(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_cjson_canonical_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);

/* bit_set */
int32_t fb_bitset_count_bytes(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_bitset_union_bytes(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_bitset_intersect_bytes(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_bitset_is_subset_bytes(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

/* ============================================================================
 * Section 59: Wave 34 — fluent_bundle, minidump_hdr, data_encoding,
 * elf_parser, rustc_demangle, glob_match, oxilangtag, macho_pe_hdr
 * (32 exports -> 226 modules / 740 fb_* T symbols)
 * ============================================================================ */

/* fluent_bundle */
int32_t fb_ftl_bundle_msg_count(
    const uint8_t *locale_ptr,
    uint64_t locale_len,
    const uint8_t *ftl_ptr,
    uint64_t ftl_len,
    uint64_t *out_count);

int32_t fb_ftl_bundle_term_count(
    const uint8_t *locale_ptr,
    uint64_t locale_len,
    const uint8_t *ftl_ptr,
    uint64_t ftl_len,
    uint64_t *out_count);

int32_t fb_ftl_bundle_has_message(
    const uint8_t *locale_ptr,
    uint64_t locale_len,
    const uint8_t *ftl_ptr,
    uint64_t ftl_len,
    const uint8_t *id_ptr,
    uint64_t id_len);

int32_t fb_ftl_bundle_format_message(
    const uint8_t *locale_ptr,
    uint64_t locale_len,
    const uint8_t *ftl_ptr,
    uint64_t ftl_len,
    const uint8_t *id_ptr,
    uint64_t id_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* minidump_hdr */
int32_t fb_mdmp_parse_counts(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_streams,
    uint32_t *out_modules,
    uint32_t *out_threads);

int32_t fb_mdmp_parse_sysinfo(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_arch,
    uint8_t *out_cpus);

int32_t fb_mdmp_parse_exception(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_tid,
    uint32_t *out_code,
    uint64_t *out_addr);

int32_t fb_mdmp_first_module_name(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* data_encoding */
int32_t fb_denc_base32_nopad_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_denc_base32_nopad_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_denc_base64url_nopad_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_denc_base64url_nopad_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* elf_parser */
int32_t fb_elf_parse_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_machine,
    uint8_t *out_is64,
    uint64_t *out_entry);

int32_t fb_elf_find_section_range(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint64_t *out_offset,
    uint64_t *out_size);

int32_t fb_elf_extract_build_id(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_elf_dt_needed_joined(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* rustc_demangle */
int32_t fb_rdem_classify(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_rdem_demangle(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_rdem_demangle_with_hash(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t show_hash,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_rdem_try_demangle(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* glob_match */
int32_t fb_glob_is_valid(
    const uint8_t *pat_ptr,
    uint64_t pat_len);

int32_t fb_glob_matches(
    const uint8_t *pat_ptr,
    uint64_t pat_len,
    const uint8_t *text_ptr,
    uint64_t text_len);

int32_t fb_glob_matches_ci(
    const uint8_t *pat_ptr,
    uint64_t pat_len,
    const uint8_t *text_ptr,
    uint64_t text_len);

int32_t fb_glob_escape(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* oxilangtag */
int32_t fb_oxilang_validate(
    const uint8_t *tag_ptr,
    uint64_t tag_len);

int32_t fb_oxilang_normalize(
    const uint8_t *tag_ptr,
    uint64_t tag_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_oxilang_primary(
    const uint8_t *tag_ptr,
    uint64_t tag_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_oxilang_region(
    const uint8_t *tag_ptr,
    uint64_t tag_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* macho_pe_hdr */
int32_t fb_macho_parse_uuid(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_macho_fat_arch_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_count);

int32_t fb_pe_parse_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_machine,
    uint8_t *out_is64,
    uint16_t *out_sections);

int32_t fb_pe_extract_rsds_debug_id(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* =========================================================================
 * Section 60: Wave 35 (10 modules, 40 exports -> 236 modules / 780 fb_* T)
 *   ron_parser, ixdtf_temporal, uri_template, jexl_parser, shlex_posix,
 *   origin_trial_token, jexl_eval, webauthn_fido2, apple_plist, ieee754_f16
 * ========================================================================= */

/* ron_parser */
int32_t fb_ron_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_ron_top_kind(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_kind);

int32_t fb_ron_field_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ron_parse_int(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_val);

/* ixdtf_temporal */
int32_t fb_ixdtf_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_ixdtf_parse_date(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t *out_year,
    uint8_t *out_month,
    uint8_t *out_day);

int32_t fb_ixdtf_parse_time(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_hour,
    uint8_t *out_min,
    uint8_t *out_sec,
    uint32_t *out_ns);

int32_t fb_ixdtf_parse_duration(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_years,
    uint64_t *out_days,
    uint64_t *out_secs,
    uint32_t *out_ns);

/* uri_template */
int32_t fb_uritpl_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_uritpl_expand_1(
    const uint8_t *tpl_ptr,
    uint64_t tpl_len,
    const uint8_t *k_ptr,
    uint64_t k_len,
    const uint8_t *v_ptr,
    uint64_t v_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_uritpl_expand_2(
    const uint8_t *tpl_ptr,
    uint64_t tpl_len,
    const uint8_t *k1_ptr,
    uint64_t k1_len,
    const uint8_t *v1_ptr,
    uint64_t v1_len,
    const uint8_t *k2_ptr,
    uint64_t k2_len,
    const uint8_t *v2_ptr,
    uint64_t v2_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_uritpl_expand_empty(
    const uint8_t *tpl_ptr,
    uint64_t tpl_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* jexl_parser */
int32_t fb_jexl_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_jexl_top_kind(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_kind);

int32_t fb_jexl_is_binary(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_jexl_is_transform(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* shlex_posix */
int32_t fb_shlex_split_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_shlex_split_get(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t idx,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_shlex_quote(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_shlex_join_2(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* origin_trial_token */
int32_t fb_ott_parse_header(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    uint8_t *out_ver,
    uint32_t *out_payload_len);

int32_t fb_ott_verify_b64(
    const uint8_t *b64_ptr,
    uint64_t b64_len,
    const uint8_t *pk_ptr,
    uint64_t pk_len,
    uint64_t *out_expiry);

int32_t fb_ott_origin_matches_b64(
    const uint8_t *b64_ptr,
    uint64_t b64_len,
    const uint8_t *cand_ptr,
    uint64_t cand_len);

int32_t fb_ott_is_expired_b64(
    const uint8_t *b64_ptr,
    uint64_t b64_len,
    uint64_t now_secs);

/* jexl_eval */
int32_t fb_jexl_eval_bool(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_val);

int32_t fb_jexl_eval_number(
    const uint8_t *src_ptr,
    uint64_t src_len,
    double *out_val);

int32_t fb_jexl_eval_str(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_jexl_eval_kv_bool(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *val_ptr,
    uint64_t val_len,
    uint8_t *out_bool);

/* webauthn_fido2 */
int32_t fb_webauthn_parse_client_data(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    uint8_t *out_is_create,
    uint8_t *out_cross_origin);

int32_t fb_webauthn_client_data_origin(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_webauthn_client_data_challenge(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_webauthn_build_signed_data(
    const uint8_t *auth_ptr,
    uint64_t auth_len,
    const uint8_t *cdj_ptr,
    uint64_t cdj_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* apple_plist */
int32_t fb_plist_validate_auto(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_plist_is_bplist(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_plist_get_str(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_plist_dict_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);

/* ieee754_f16 */
uint16_t fb_f16_from_f32_bits(uint32_t x);
uint32_t fb_f16_to_f32_bits(uint16_t h);
uint16_t fb_f16_from_f64_bits(uint64_t x);
uint16_t fb_f16_to_bf16_from_f32_bits(uint32_t x);

/* =========================================================================
 * Section 61: Wave 36 (9 modules, 36 exports -> 245 modules / 811 fb_* T)
 *   cose_sign1, codespan_diag, icu4x_calendrical, ct_sct_verify, ocsp_der,
 *   mime_guess, ansi_vt_parser, icu4x_litemap, icu4x_tinystr
 * ========================================================================= */

/* cose_sign1 */
int32_t fb_cose1_parse_alg(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_alg);

int32_t fb_cose1_is_tagged(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_cose1_es256_raw_to_der(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_cose1_es256_der_to_raw(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* codespan_diag */
int32_t fb_cspan_byte_to_line_col(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t byte_idx,
    uint64_t *out_line,
    uint64_t *out_col);

int32_t fb_cspan_line_index(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t byte_idx,
    uint64_t *out_line);

int32_t fb_cspan_render_error(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    uint64_t start,
    uint64_t end,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_cspan_render_warning(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    uint64_t start,
    uint64_t end,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* icu4x_calendrical */
int64_t fb_cal_gregorian_to_fixed(int32_t year, uint8_t month, uint8_t day);

int32_t fb_cal_fixed_to_gregorian(
    int64_t rd,
    int32_t *out_year,
    uint8_t *out_month,
    uint8_t *out_day);

int32_t fb_cal_iso_week(
    int32_t year,
    uint8_t month,
    uint8_t day,
    int32_t *out_iso_year,
    uint8_t *out_week,
    uint8_t *out_weekday);

int64_t fb_cal_julian_to_fixed(int32_t year, uint8_t month, uint8_t day);

/* ct_sct_verify */
int32_t fb_ct_decode_sct(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_version,
    uint64_t *out_timestamp_ms);

int32_t fb_ct_decode_sct_list_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

uint64_t fb_ct_required_sct_count(uint64_t cert_lifetime_days);

int32_t fb_ct_log_id_from_spki(
    const uint8_t *spki_ptr,
    uint64_t spki_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ocsp_der */
int32_t fb_ocsp_decode_response_status(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_status);

int32_t fb_ocsp_decode_response_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ocsp_decode_request_has_nonce(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_ocsp_parse_generalized_time(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_unix);

/* mime_guess */
int32_t fb_mguess_from_ext(
    const uint8_t *ext_ptr,
    uint64_t ext_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mguess_from_path(
    const uint8_t *path_ptr,
    uint64_t path_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mguess_path_extension(
    const uint8_t *path_ptr,
    uint64_t path_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mguess_ext_count_for_mime(
    const uint8_t *mime_ptr,
    uint64_t mime_len,
    uint64_t *out_count);

/* ansi_vt_parser */
int32_t fb_ansi_strip(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_ansi_strip_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);

int32_t fb_ansi_span_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ansi_is_plain_sgr(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* icu4x_litemap */
int32_t fb_lmap_bsearch_u64(
    const uint64_t *keys_ptr,
    uint64_t count,
    uint64_t target,
    uint64_t *out_idx);

int32_t fb_lmap_validate_sorted_u64(
    const uint64_t *keys_ptr,
    uint64_t count);

int32_t fb_lmap_lookup_u64(
    const uint64_t *keys_ptr,
    const uint64_t *vals_ptr,
    uint64_t count,
    uint64_t target,
    uint64_t *out_val);

int32_t fb_lmap_from_sorted_count(
    const uint64_t *keys_ptr,
    uint64_t count,
    uint64_t *out_len);

/* icu4x_tinystr */
int32_t fb_tstr8_validate(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_tstr8_to_lower(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_tstr8_to_upper(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_tstr8_parse_u64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_val);

/* =========================================================================
 * Section 62: Wave 37 (9 modules, 36 exports -> 254 modules / 842 fb_* API + 5 shims = 847 T)
 *   crlite_cascade, chardetng, breakpad_symbols, ryu_dtoa, media_mpeg_ts,
 *   utf8_path, media_ass_ssa, humantime_dur, media_ttml_imsc
 * ========================================================================= */

/* crlite_cascade */
int32_t fb_crlite_murmurhash3_x86_32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t seed,
    uint32_t *out_hash);

int32_t fb_crlite_cascade_has(
    const uint8_t *cascade_ptr,
    uint64_t cascade_len,
    const uint8_t *entry_ptr,
    uint64_t entry_len);

int32_t fb_crlite_crl_revoked_count(
    const uint8_t *der_ptr,
    uint64_t der_len,
    uint64_t *out_count);

int32_t fb_crlite_crl_is_revoked(
    const uint8_t *der_ptr,
    uint64_t der_len,
    const uint8_t *serial_ptr,
    uint64_t serial_len);

/* chardetng */
int32_t fb_chdet_detect(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *tld_ptr,
    uint64_t tld_len,
    uint8_t allow_utf8,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_chdet_classify_tld(
    const uint8_t *tld_ptr,
    uint64_t tld_len);

int32_t fb_chdet_is_utf8(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *tld_ptr,
    uint64_t tld_len);

int32_t fb_chdet_feed_guess(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *tld_ptr,
    uint64_t tld_len,
    uint8_t allow_utf8,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* breakpad_symbols */
int32_t fb_bpsym_func_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_bpsym_module_id(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_bpsym_lookup_name(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t rel_addr,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_bpsym_lookup_line(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t rel_addr,
    uint32_t *out_line,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ryu_dtoa */
int32_t fb_ryu_format_f64(
    double val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_ryu_format_f64_ecma(
    double val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_ryu_format_f32(
    float val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_ryu_format_f64_raw(
    double val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* media_mpeg_ts */
int32_t fb_mpts_crc32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_crc);

int32_t fb_mpts_find_sync(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_offset);

int32_t fb_mpts_demux_pes_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t target_pid,
    uint64_t *out_count);

int32_t fb_mpts_demux_pmt_stream_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

/* utf8_path */
int32_t fb_upath_normalize(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_upath_join(
    const uint8_t *base_ptr,
    uint64_t base_len,
    const uint8_t *other_ptr,
    uint64_t other_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_upath_extension(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_upath_relative_from(
    const uint8_t *target_ptr,
    uint64_t target_len,
    const uint8_t *base_ptr,
    uint64_t base_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* media_ass_ssa */
int32_t fb_ass_strip_tags(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_ass_parse_color(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_rgba);

int32_t fb_ass_cue_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ass_to_webvtt(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* humantime_dur */
int32_t fb_htime_parse_duration(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_secs,
    uint32_t *out_nanos);

int32_t fb_htime_format_duration(
    uint64_t secs,
    uint32_t nanos,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_htime_parse_rfc3339(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_secs,
    uint32_t *out_nanos);

int32_t fb_htime_format_rfc3339_nanos(
    uint64_t secs,
    uint32_t nanos,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* media_ttml_imsc */
int32_t fb_ttml_cue_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ttml_parse_time_ms(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t frame_rate,
    uint32_t tick_rate,
    uint64_t *out_ms);

int32_t fb_ttml_decode_entities(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_ttml_to_webvtt(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ---------- 63. Wave 38: heck_case, petgraph_algo, strsim_metrics, eisel_lemire_atof, textwrap_knuth, dns_svcb_https, leb128_fmt, roxmltree_dom (Pure Blood) ---------- */

/* heck_case */
int32_t fb_heck_to_snake_case(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_heck_to_kebab_case(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_heck_to_upper_camel_case(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_heck_to_shouty_snake_case(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* petgraph_algo */
int32_t fb_pgraph_is_cyclic(
    uint64_t node_count,
    const uint32_t *from_ptr,
    const uint32_t *to_ptr,
    uint64_t edge_count,
    uint32_t *out_cyclic);

int32_t fb_pgraph_toposort(
    uint64_t node_count,
    const uint32_t *from_ptr,
    const uint32_t *to_ptr,
    uint64_t edge_count,
    uint32_t *out_order,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_pgraph_scc_count(
    uint64_t node_count,
    const uint32_t *from_ptr,
    const uint32_t *to_ptr,
    uint64_t edge_count,
    uint64_t *out_count);

int32_t fb_pgraph_dijkstra_dist(
    uint64_t node_count,
    const uint32_t *from_ptr,
    const uint32_t *to_ptr,
    const uint64_t *weight_ptr,
    uint64_t edge_count,
    uint32_t src,
    uint32_t dst,
    uint64_t *out_dist);

/* strsim_metrics */
int32_t fb_strsim_levenshtein(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint64_t *out_dist);

int32_t fb_strsim_damerau_levenshtein(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint64_t *out_dist);

int32_t fb_strsim_jaro_winkler(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    double *out_score);

int32_t fb_strsim_sorensen_dice(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    double *out_score);

/* eisel_lemire_atof */
int32_t fb_atof_parse_f64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    double *out_val);

int32_t fb_atof_parse_f64_bits(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_bits);

int32_t fb_atof_parse_f32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    float *out_val);

int32_t fb_atof_parse_f32_bits(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_bits);

/* textwrap_knuth */
int32_t fb_twrapk_fill_optimal(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t width,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_twrapk_fill_first_fit(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t width,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_twrapk_dedent(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_twrapk_display_width(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_width);

/* dns_svcb_https */
int32_t fb_svcb_validate(
    const uint8_t *rdata_ptr,
    uint64_t rdata_len,
    uint16_t *out_priority);

int32_t fb_svcb_is_alias_mode(
    const uint8_t *rdata_ptr,
    uint64_t rdata_len,
    uint32_t *out_alias);

int32_t fb_svcb_has_alpn(
    const uint8_t *rdata_ptr,
    uint64_t rdata_len,
    const uint8_t *proto_ptr,
    uint64_t proto_len,
    uint32_t *out_has);

int32_t fb_svcb_roundtrip(
    const uint8_t *rdata_ptr,
    uint64_t rdata_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* leb128_fmt */
int32_t fb_leb_decode_u64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t canonical,
    uint64_t *out_val,
    uint64_t *out_consumed);

int32_t fb_leb_encode_u64(
    uint64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_leb_decode_s64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t canonical,
    int64_t *out_val,
    uint64_t *out_consumed);

int32_t fb_leb_encode_s64(
    int64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* roxmltree_dom */
int32_t fb_roxml_validate(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_node_count);

int32_t fb_roxml_root_local_name(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_roxml_root_namespace(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_roxml_find_element_text(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *local_ptr,
    uint64_t local_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ---------- 64. Wave 39: media_vorbis_hdr, snappy_codec, dns_dnssec_rrsig, xxhash_codec, net_trr_doh, unicase_eq, media_theora_hdr, net_http_range, net_http_link (Pure Blood) ---------- */

/* media_vorbis_hdr */
int32_t fb_vorbis_parse_ident(
    const uint8_t *pkt_ptr,
    uint64_t pkt_len,
    uint8_t *out_channels,
    uint32_t *out_sample_rate);

int32_t fb_vorbis_comment_count(
    const uint8_t *pkt_ptr,
    uint64_t pkt_len,
    uint64_t *out_count);

int32_t fb_vorbis_parse_setup(
    const uint8_t *pkt_ptr,
    uint64_t pkt_len,
    uint16_t *out_codebooks);

int32_t fb_vorbis_extract_ogg_rate(
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint32_t *out_sample_rate);

/* snappy_codec */
int32_t fb_snappy_crc32c(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_crc);

int32_t fb_snappy_compress(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_snappy_decompress(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_uncompressed,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_snappy_frame_compress(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* dns_dnssec_rrsig */
int32_t fb_dnssec_key_tag(
    const uint8_t *rdata_ptr,
    uint64_t rdata_len,
    uint16_t *out_tag);

int32_t fb_dnssec_parse_dnskey(
    const uint8_t *rdata_ptr,
    uint64_t rdata_len,
    uint16_t *out_flags,
    uint8_t *out_alg);

int32_t fb_dnssec_verify_ds(
    const uint8_t *owner_ptr,
    uint64_t owner_len,
    const uint8_t *ds_ptr,
    uint64_t ds_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    uint32_t *out_match);

int32_t fb_dnssec_rrsig_time_ok(
    const uint8_t *rrsig_ptr,
    uint64_t rrsig_len,
    uint32_t now_epoch);

/* xxhash_codec */
int32_t fb_xxh_32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t seed,
    uint32_t *out_hash);

int32_t fb_xxh_64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t seed,
    uint64_t *out_hash);

int32_t fb_xxh_3_64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

int32_t fb_xxh_3_64_seed(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t seed,
    uint64_t *out_hash);

/* net_trr_doh */
int32_t fb_doh_validate_content_type(
    const uint8_t *ct_ptr,
    uint64_t ct_len);

int32_t fb_doh_build_get_uri(
    const uint8_t *ep_ptr,
    uint64_t ep_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_doh_pad_edns0(
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    uint64_t block_size,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_doh_parse_json_status(
    const uint8_t *json_ptr,
    uint64_t json_len,
    uint32_t *out_status,
    uint64_t *out_answers);

/* unicase_eq */
int32_t fb_ucase_eq_ascii(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_ucase_eq_unicode(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_ucase_hash_unicode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

int32_t fb_ucase_fold_str(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* media_theora_hdr */
int32_t fb_theora_parse_ident(
    const uint8_t *pkt_ptr,
    uint64_t pkt_len,
    uint32_t *out_pic_w,
    uint32_t *out_pic_h);

int32_t fb_theora_comment_count(
    const uint8_t *pkt_ptr,
    uint64_t pkt_len,
    uint64_t *out_count);

int32_t fb_theora_granule_frame(
    int64_t granule,
    uint8_t kfgshift,
    uint8_t vrev,
    uint64_t *out_frame);

int32_t fb_theora_extract_ogg_dims(
    const uint8_t *data_ptr,
    uint64_t data_len,
    uint32_t *out_pic_w,
    uint32_t *out_pic_h);

/* net_http_range */
int32_t fb_hrange_parse_count(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint64_t *out_count);

int32_t fb_hrange_resolve_first(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint64_t total_len,
    uint64_t *out_start,
    uint64_t *out_end);

int32_t fb_hrange_parse_content_range(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint64_t *out_start,
    uint64_t *out_end,
    uint64_t *out_total);

int32_t fb_hrange_eval_if_range(
    const uint8_t *if_range_ptr,
    uint64_t if_range_len,
    const uint8_t *etag_ptr,
    uint64_t etag_len);

/* net_http_link */
int32_t fb_hlink_count(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint64_t *out_count);

int32_t fb_hlink_first_target(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_hlink_has_rel(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    const uint8_t *rel_ptr,
    uint64_t rel_len);

int32_t fb_hlink_decode_ext_value(
    const uint8_t *raw_ptr,
    uint64_t raw_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* =========================================================================
 * Section 65: Wave 40 (8 modules, 32 exports -> 279 modules / 947 fb_* T)
 *   net_http_alt_svc, wgpu_range_alloc, sec_coop_coep_corp, range_map,
 *   seahash64, toml_writer, stylo_uluru, sec_referrer_policy
 * ========================================================================= */

/* net_http_alt_svc */
int32_t fb_altsvc_is_clear(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_altsvc_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_altsvc_select_h3_port(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_port,
    uint64_t *out_max_age);

int32_t fb_altsvc_roundtrip(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* wgpu_range_alloc */
int32_t fb_ralloc_alloc_once(
    uint64_t pool_len,
    uint64_t req_len,
    uint64_t align,
    uint64_t *out_start,
    uint64_t *out_end);

int32_t fb_ralloc_two_step_largest(
    uint64_t pool_len,
    uint64_t a_len,
    uint64_t b_len,
    uint8_t free_first,
    uint64_t *out_largest);

int32_t fb_ralloc_validate_pair(
    uint64_t pool_len,
    uint64_t a_len,
    uint64_t b_len);

int32_t fb_ralloc_grow_check(
    uint64_t initial_end,
    uint64_t used_len,
    uint64_t new_end);

/* sec_coop_coep_corp */
int32_t fb_iso_coop_code(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_iso_coep_code(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_iso_corp_code(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_iso_is_cross_origin_isolated(
    const uint8_t *coop_ptr,
    uint64_t coop_len,
    const uint8_t *coep_ptr,
    uint64_t coep_len);

/* range_map */
int32_t fb_rmap_insert_count(
    const uint64_t *starts_ptr,
    const uint64_t *ends_ptr,
    const int64_t *vals_ptr,
    uint64_t count,
    uint64_t *out_merged_len);

int32_t fb_rmap_covered_len(
    const uint64_t *starts_ptr,
    const uint64_t *ends_ptr,
    uint64_t count,
    uint64_t *out_total);

int32_t fb_rmap_gap_count(
    const uint64_t *starts_ptr,
    const uint64_t *ends_ptr,
    uint64_t count,
    uint64_t outer_start,
    uint64_t outer_end,
    uint64_t *out_gaps);

int32_t fb_rmap_lookup_key(
    const uint64_t *starts_ptr,
    const uint64_t *ends_ptr,
    const int64_t *vals_ptr,
    uint64_t count,
    uint64_t key,
    int64_t *out_val);

/* seahash64 */
int32_t fb_seahash_hash(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

int32_t fb_seahash_hash_seeded(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t k1,
    uint64_t k2,
    uint64_t k3,
    uint64_t k4,
    uint64_t *out_hash);

uint64_t fb_seahash_diffuse(uint64_t x);

int32_t fb_seahash_stream_hash(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t chunk_len,
    uint64_t *out_hash);

/* toml_writer */
int32_t fb_tomlw_kv_str(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *val_ptr,
    uint64_t val_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_tomlw_kv_i64(
    const uint8_t *key_ptr,
    uint64_t key_len,
    int64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_tomlw_kv_bool(
    const uint8_t *key_ptr,
    uint64_t key_len,
    uint8_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_tomlw_table_header(
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* stylo_uluru */
int32_t fb_uluru_kv_simulate(
    uint64_t cap,
    const uint64_t *keys_ptr,
    const int64_t *vals_ptr,
    uint64_t count,
    uint64_t query_key,
    int64_t *out_val);

int32_t fb_uluru_kv_eviction_count(
    uint64_t cap,
    const uint64_t *keys_ptr,
    uint64_t count,
    uint64_t *out_evicted);

int32_t fb_uluru_kv_front_key(
    uint64_t cap,
    const uint64_t *keys_ptr,
    const int64_t *vals_ptr,
    uint64_t count,
    uint64_t *out_key,
    int64_t *out_val);

int32_t fb_uluru_kv_validate_seq(
    uint64_t cap,
    const uint64_t *keys_ptr,
    uint64_t count);

/* sec_referrer_policy */
int32_t fb_refpol_parse_code(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_refpol_name(
    int32_t code,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_refpol_strip_url(
    const uint8_t *url_ptr,
    uint64_t url_len,
    uint8_t origin_only,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_refpol_determine(
    int32_t code,
    const uint8_t *req_ptr,
    uint64_t req_len,
    const uint8_t *doc_ptr,
    uint64_t doc_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* =========================================================================
 * Section 66: Wave 41 (9 modules, 36 exports -> 288 modules / 983 fb_* T)
 *   utf8_iter, scroll_binio, mozilla_app_units, mozilla_debugid,
 *   mozilla_audio_mixer, mozilla_bitreader, mozilla_dogear_merge,
 *   mozilla_dissimilar, mozilla_clubcard
 * ========================================================================= */

/* utf8_iter */
int32_t fb_u8iter_validate_offset(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_offset);

int32_t fb_u8iter_count_errors(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_u8iter_decode_lossy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_u8iter_utf16_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);

/* scroll_binio */
int32_t fb_scroll_pread_u32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t offset,
    uint8_t big_endian,
    uint32_t *out_val);

int32_t fb_scroll_pread_u64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t offset,
    uint8_t big_endian,
    uint64_t *out_val);

int32_t fb_scroll_pread_f64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t offset,
    uint8_t big_endian,
    double *out_val);

int32_t fb_scroll_pread_cstr(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t offset,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_app_units */
int32_t fb_au_from_f64_px(
    double px);

int32_t fb_au_round_px(
    int32_t au_raw);

int32_t fb_au_add_clamped(
    int32_t a_raw,
    int32_t b_raw);

int32_t fb_au_from_pt(
    double pt);

/* mozilla_debugid */
int32_t fb_dbgid_from_breakpad(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_age,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_dbgid_from_elf_build_id(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_dbgid_normalize_code_id(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_dbgid_from_uuid_to_breakpad(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_audio_mixer */
int32_t fb_amix_channel_count(
    int32_t layout_code);

float fb_amix_i16_to_f32(
    int16_t s);

int16_t fb_amix_f32_to_i16(
    float s);

int32_t fb_amix_mix_f32(
    const float *src_ptr,
    uint64_t src_len,
    int32_t src_layout,
    int32_t dst_layout,
    float gain,
    uint8_t soft_clip,
    float *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* mozilla_bitreader */
int32_t fb_bitr_read_u64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t bit_off,
    uint8_t bits,
    uint64_t *out_val);

int32_t fb_bitr_read_i32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t bit_off,
    uint8_t bits,
    int32_t *out_val);

int32_t fb_bitr_read_ue_golomb(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t bit_off,
    uint64_t *out_val);

int32_t fb_bitr_read_se_golomb(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t bit_off,
    int64_t *out_val);

/* mozilla_dogear_merge */
int32_t fb_dogear_validate_root_and_child(
    const uint8_t *title_ptr,
    uint64_t title_len,
    const uint8_t *url_ptr,
    uint64_t url_len);

int32_t fb_dogear_merge_disjoint_count(
    const uint8_t *local_title_ptr,
    uint64_t local_title_len,
    const uint8_t *remote_title_ptr,
    uint64_t remote_title_len,
    uint64_t *out_node_count);

int32_t fb_dogear_merge_conflict_winner(
    uint64_t local_ts,
    uint64_t remote_ts,
    uint8_t *out_remote_won);

int32_t fb_dogear_self_parent_rejected(void);

/* mozilla_dissimilar */
int32_t fb_diff_chunk_count(
    const uint8_t *old_ptr,
    uint64_t old_len,
    const uint8_t *new_ptr,
    uint64_t new_len,
    uint64_t *out_count);

int32_t fb_diff_line_count(
    const uint8_t *old_ptr,
    uint64_t old_len,
    const uint8_t *new_ptr,
    uint64_t new_len,
    uint64_t *out_count);

int32_t fb_diff_unified(
    const uint8_t *old_ptr,
    uint64_t old_len,
    const uint8_t *new_ptr,
    uint64_t new_len,
    uint64_t ctx_lines,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_diff_bytes_equal(
    const uint8_t *old_ptr,
    uint64_t old_len,
    const uint8_t *new_ptr,
    uint64_t new_len);

/* mozilla_clubcard */
int32_t fb_ccard_decode_issuer_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ccard_decode_coverage_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_ccard_query_status(
    const uint8_t *cc_ptr,
    uint64_t cc_len,
    const uint8_t *issuer_ptr,
    const uint8_t *serial_ptr,
    uint64_t serial_len,
    const uint8_t *log_id_ptr,
    uint64_t timestamp);

int32_t fb_ccard_roundtrip_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);

/* ============================================================================
 * Section 67 — Wave 42 Pure-Blood Exports (7 modules / 28 symbols)
 * mozilla_hawk_auth, mozilla_procfs, mozilla_flatbuffers, mozilla_siphash,
 * mozilla_postcard, mozilla_qlog, mozilla_pe_unwind.
 * Reaches 295 Pure-Blood C-ABI modules / 1,011 fb_* T symbols!
 * ============================================================================ */

/* mozilla_hawk_auth */
int32_t fb_hawk_parse_has_id(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    uint64_t *out_ts);

int32_t fb_hawk_content_type_essence(
    const uint8_t *ct_ptr,
    uint64_t ct_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_hawk_compute_payload_hash(
    const uint8_t *ct_ptr,
    uint64_t ct_len,
    const uint8_t *body_ptr,
    uint64_t body_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_hawk_verify_basic(
    const uint8_t *hdr_ptr,
    uint64_t hdr_len,
    const uint8_t *method_ptr,
    uint64_t method_len,
    const uint8_t *host_ptr,
    uint64_t host_len,
    uint16_t port,
    const uint8_t *res_ptr,
    uint64_t res_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    uint64_t now_ts,
    uint64_t skew_secs);

/* mozilla_procfs */
int32_t fb_procfs_parse_maps_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_procfs_parse_status_rss(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_pid,
    uint64_t *out_threads,
    uint64_t *out_vm_rss_kib,
    uint64_t *out_vm_size_kib);

int32_t fb_procfs_parse_meminfo(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_total_kib,
    uint64_t *out_avail_kib,
    uint64_t *out_free_kib);

int32_t fb_procfs_parse_stat_pid(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_pid,
    int64_t *out_threads,
    uint64_t *out_vsize);

/* mozilla_flatbuffers */
int32_t fb_flatbuf_verify_root(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    const uint8_t *fid_ptr,
    uint64_t fid_len,
    uint64_t *out_root_pos);

int32_t fb_flatbuf_get_u32(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    uint64_t table_pos,
    uint16_t slot,
    uint32_t def,
    uint32_t *out_val);

int32_t fb_flatbuf_get_i32(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    uint64_t table_pos,
    uint16_t slot,
    int32_t def,
    int32_t *out_val);

int32_t fb_flatbuf_get_string(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    uint64_t table_pos,
    uint16_t slot,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_siphash */
int32_t fb_siphash13_64(
    uint64_t k0,
    uint64_t k1,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

int32_t fb_siphash24_64(
    uint64_t k0,
    uint64_t k1,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

int32_t fb_siphash13_128(
    uint64_t k0,
    uint64_t k1,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_h1,
    uint64_t *out_h2);

int32_t fb_siphash24_128(
    uint64_t k0,
    uint64_t k1,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_h1,
    uint64_t *out_h2);

/* mozilla_postcard */
uint64_t fb_pcard_zigzag_i64(int64_t n);
int64_t fb_pcard_unzigzag_i64(uint64_t v);

int32_t fb_pcard_decode_u64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_val,
    uint64_t *out_consumed);

int32_t fb_pcard_decode_i64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_val,
    uint64_t *out_consumed);

/* mozilla_qlog */
int32_t fb_qlog_validate_json_object(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_qlog_parse_seq_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_qlog_escape_json_str(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_qlog_emit_header(
    const uint8_t *title_ptr,
    uint64_t title_len,
    uint8_t is_server,
    double ref_time,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_pe_unwind */
int32_t fb_peunw_table_count(
    const uint8_t *pdata_ptr,
    uint64_t pdata_len,
    uint64_t *out_count);

int32_t fb_peunw_lookup_rva(
    const uint8_t *pdata_ptr,
    uint64_t pdata_len,
    uint32_t rva,
    uint32_t *out_begin,
    uint32_t *out_end,
    uint32_t *out_unwind_rva);

int32_t fb_peunw_parse_info(
    const uint8_t *xdata_ptr,
    uint64_t xdata_len,
    uint8_t *out_version,
    uint8_t *out_flags,
    uint64_t *out_ops_count);

int32_t fb_peunw_prolog_delta(
    const uint8_t *xdata_ptr,
    uint64_t xdata_len,
    uint8_t prolog_off,
    uint64_t *out_delta);

/* ============================================================================
 * Section 68 — Wave 43 Pure-Blood Exports (7 modules / 28 symbols)
 * mozilla_phf, mozilla_svg_fmt, mozilla_slab, mozilla_smallbitvec,
 * mozilla_hashlink, mozilla_framehop_unwind, mozilla_fluent_pseudo.
 * SMASHES 300+ Pure-Blood C-ABI modules -> 302 modules / 1,039 fb_* T symbols!
 * ============================================================================ */

/* mozilla_phf */
uint32_t fb_phf_displace(uint32_t f1, uint32_t f2, uint32_t d1, uint32_t d2);

int32_t fb_phf_hash_bytes(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t phf_key,
    uint32_t *out_g,
    uint32_t *out_f1,
    uint32_t *out_f2);

int32_t fb_phf_get_index(
    uint32_t g,
    uint32_t f1,
    uint32_t f2,
    uint32_t d1,
    uint32_t d2,
    uint64_t table_len,
    uint32_t *out_idx);

int32_t fb_phf_build_verify_count(
    const uint8_t *csv_ptr,
    uint64_t csv_len,
    uint64_t *out_hits);

/* mozilla_svg_fmt */
int32_t fb_svgfmt_color_hex(
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_svgfmt_color_rgba(
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t a,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_svgfmt_rect_doc(
    float w,
    float h,
    float x,
    float y,
    float rw,
    float rh,
    float radius,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_svgfmt_text_doc(
    const uint8_t *text_ptr,
    uint64_t text_len,
    float x,
    float y,
    float font_size,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_slab */
int32_t fb_slab_smoke_roundtrip(int64_t val, int64_t *out_got);
int32_t fb_slab_reuse_lifo_check(uint64_t *out_reused_key);
int32_t fb_slab_genslab_aba_check(void);
int32_t fb_slab_batch_sum(uint64_t count, int64_t *out_sum);

/* mozilla_smallbitvec */
int32_t fb_sbv_from_bytes_popcount(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_ones);

int32_t fb_sbv_next_set_bit(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t from_bit,
    uint64_t *out_idx);

int32_t fb_sbv_is_inline_for_len(uint64_t bit_len);

int32_t fb_sbv_and_popcount(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    uint64_t *out_ones);

/* mozilla_hashlink */
int32_t fb_hashlink_lru_evict_check(uint64_t *out_evicted_key);
int32_t fb_hashlink_order_check(uint64_t *out_front_key);
int32_t fb_hashlink_invariants_ok(uint64_t ops);

int32_t fb_hashlink_batch_hit_count(
    uint64_t cap,
    const uint64_t *keys_ptr,
    uint64_t keys_len,
    uint64_t *out_hits);

/* mozilla_framehop_unwind */
int32_t fb_fhop_parse_cie_version(
    const uint8_t *eh_ptr,
    uint64_t eh_len,
    uint64_t offset,
    uint8_t *out_version);

int32_t fb_fhop_parse_cie_align(
    const uint8_t *eh_ptr,
    uint64_t eh_len,
    uint64_t offset,
    uint64_t *out_code_align,
    int64_t *out_data_align);

int32_t fb_fhop_parse_fde_range(
    const uint8_t *eh_ptr,
    uint64_t eh_len,
    uint64_t offset,
    uint64_t section_base,
    uint64_t *out_start,
    uint64_t *out_range);

int32_t fb_fhop_parse_cie_ra_reg(
    const uint8_t *eh_ptr,
    uint64_t eh_len,
    uint64_t offset,
    uint64_t *out_ra_reg);

/* mozilla_fluent_pseudo */
int32_t fb_fpseudo_transform(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t flipped,
    uint8_t elongate,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_fpseudo_transform_bidi(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t elongate,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_fpseudo_transform_dom(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t flipped,
    uint8_t elongate,
    uint8_t with_markers,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_fpseudo_transform_ftl(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t flipped,
    uint8_t elongate,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ============================================================================
 * Section 69 — Wave 44 Pure-Blood Exports (8 modules / 32 symbols)
 * mozilla_arraydeque, mozilla_foldhash, mozilla_bumpalo, mozilla_subtle,
 * mozilla_dtoa_short, mozilla_enumset, mozilla_gpu_allocator, mozilla_fnv.
 * Reaches 310 Pure-Blood C-ABI modules / 1,071 fb_* T symbols!
 * ============================================================================ */

/* mozilla_arraydeque */
int32_t fb_mozilla_adeq_fifo_roundtrip_sum(
    const int64_t *vals_ptr,
    uint64_t vals_len,
    int64_t *out_sum);

int32_t fb_mozilla_adeq_wrapping_tail(
    uint64_t cap,
    const int64_t *vals_ptr,
    uint64_t vals_len,
    int64_t *out_front,
    int64_t *out_back);

int32_t fb_mozilla_adeq_full_reject_check(uint64_t cap);
int32_t fb_mozilla_adeq_lifo_order_check(uint64_t count);

/* mozilla_foldhash */
int32_t fb_mozilla_fold_fast_bytes(
    uint64_t seed,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

int32_t fb_mozilla_fold_quality_bytes(
    uint64_t seed,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

int32_t fb_mozilla_fold_multiply(
    uint64_t x,
    uint64_t y,
    uint64_t *out_hash);

int32_t fb_mozilla_fold_fast_u64(
    uint64_t seed,
    uint64_t x,
    uint64_t *out_hash);

/* mozilla_bumpalo */
int32_t fb_mozilla_bump_alloc_roundtrip(
    uint64_t chunk_size,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_alloc_bytes);

int32_t fb_mozilla_bump_align_check(
    uint64_t align,
    uint64_t req_len,
    uint64_t *out_offset);

int32_t fb_mozilla_bump_rewind_check(
    uint64_t chunk_size,
    uint64_t first_len,
    uint64_t second_len,
    uint64_t *out_after_rewind);

int32_t fb_mozilla_bump_limit_reject_check(uint64_t limit, uint64_t req_len);

/* mozilla_subtle */
int32_t fb_mozilla_subtle_ct_eq_u64(uint64_t a, uint64_t b);
uint64_t fb_mozilla_subtle_ct_select_u64(uint64_t a, uint64_t b, uint8_t pick_b);

int32_t fb_mozilla_subtle_ct_eq_slices(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_mozilla_subtle_ct_lookup_u8(
    const uint8_t *tbl_ptr,
    uint64_t tbl_len,
    uint64_t idx,
    uint8_t *out_val);

/* mozilla_dtoa_short */
int32_t fb_mozilla_dtoa_format_f32(
    float v,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_dtoa_format_f64(
    double v,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_dtoa_calc_f64(
    double v,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_dtoa_svg_coord(
    double v,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_enumset */
uint64_t fb_mozilla_eset_len64(uint64_t bits);
uint64_t fb_mozilla_eset_union64(uint64_t a, uint64_t b);
uint64_t fb_mozilla_eset_complement64(uint64_t bits, uint64_t variant_count);

int32_t fb_mozilla_eset_first_bit64(
    uint64_t bits,
    uint64_t *out_bit);

/* mozilla_gpu_allocator */
int32_t fb_mozilla_gpualloc_same_page(
    uint64_t off_a,
    uint64_t size_a,
    uint64_t off_b,
    uint64_t page_size);

int32_t fb_mozilla_gpualloc_conflict(uint8_t t0, uint8_t t1);

int32_t fb_mozilla_gpualloc_granularity_offset(
    uint64_t cap,
    uint64_t gran,
    uint64_t lin_sz,
    uint64_t nonlin_sz,
    uint64_t *out_offset);

int32_t fb_mozilla_gpualloc_coalesce_check(uint64_t cap, uint64_t gran);

/* mozilla_fnv */
int32_t fb_mozilla_fnv_hash64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

int32_t fb_mozilla_fnv_hash32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_hash);

int32_t fb_mozilla_fnv_hash64_seeded(
    uint64_t seed,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

int32_t fb_mozilla_fnv_map_roundtrip(
    uint64_t count,
    int64_t *out_sum);

/* ============================================================================
 * Section 70 — Wave 45 Pure-Blood Exports (8 modules / 32 symbols)
 * mozilla_similar, mozilla_thin_vec, mozilla_rkv, mozilla_iana_time_zone,
 * mozilla_bytes, mozilla_ordered_float, mozilla_arrayvec, mozilla_rustc_hash.
 * Reaches 318 Pure-Blood C-ABI modules / 1,103 fb_* T symbols!
 * ============================================================================ */

/* mozilla_similar */
int32_t fb_mozilla_similar_line_ratio(
    const uint8_t *old_ptr,
    uint64_t old_len,
    const uint8_t *new_ptr,
    uint64_t new_len,
    double *out_ratio);

int32_t fb_mozilla_similar_unified_diff(
    const uint8_t *old_ptr,
    uint64_t old_len,
    const uint8_t *new_ptr,
    uint64_t new_len,
    uint64_t context_radius,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_similar_word_op_count(
    const uint8_t *old_ptr,
    uint64_t old_len,
    const uint8_t *new_ptr,
    uint64_t new_len,
    uint64_t *out_count);

int32_t fb_mozilla_similar_u64_op_count(
    uint32_t alg_id,
    const uint64_t *old_ptr,
    uint64_t old_len,
    const uint64_t *new_ptr,
    uint64_t new_len,
    uint64_t *out_count);

/* mozilla_thin_vec */
int32_t fb_mozilla_thin_header_encode_le(
    uint32_t length,
    uint32_t capacity,
    uint8_t is_auto,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_thin_header_decode_le(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_length,
    uint32_t *out_capacity,
    uint8_t *out_is_auto);

int32_t fb_mozilla_thin_header_encode_be(
    uint32_t length,
    uint32_t capacity,
    uint8_t is_auto,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_thin_vec_roundtrip_sum(
    const int64_t *vals_ptr,
    uint64_t vals_len,
    int64_t *out_sum);

/* mozilla_rkv */
int32_t fb_mozilla_rkv_encode_u64(
    uint64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_rkv_decode_u64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_val);

int32_t fb_mozilla_rkv_encode_str(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_rkv_safemode_roundtrip(
    const uint8_t *store_ptr,
    uint64_t store_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *val_ptr,
    uint64_t val_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_iana_time_zone */
int32_t fb_mozilla_tz_canonicalize(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_tz_is_valid(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_tz_windows_to_iana(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_tz_extract_zoneinfo(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_bytes */
int32_t fb_mozilla_bytes_read_u64_be(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_val);

int32_t fb_mozilla_bytes_read_u64_le(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_val);

int32_t fb_mozilla_bytes_write_u64_be(
    uint64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_bytes_split_roundtrip(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t split_at,
    uint64_t *out_prefix_len,
    uint64_t *out_tail_len);

/* mozilla_ordered_float */
int32_t fb_mozilla_ofloat_total_cmp_f64(double a, double b);
int32_t fb_mozilla_ofloat_total_cmp_f32(float a, float b);
uint64_t fb_mozilla_ofloat_sortable_u64(double v);
uint64_t fb_mozilla_ofloat_hash_f64(double v);

/* mozilla_arrayvec */
int32_t fb_mozilla_arrayvec_push_sum(
    uint64_t cap,
    const int64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_accepted,
    int64_t *out_sum);

int32_t fb_mozilla_arrayvec_utf8_len(
    uint32_t ch,
    uint64_t *out_len);

int32_t fb_mozilla_arraystr_truncate_valid(
    uint64_t cap,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t cut_at,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_arraystr_push_fit(
    uint64_t cap,
    const uint8_t *src_ptr,
    uint64_t src_len);

/* mozilla_rustc_hash */
int32_t fb_mozilla_fx_hash_bytes(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_hash);

uint64_t fb_mozilla_fx_hash_u64(uint64_t v);
uint64_t fb_mozilla_fx_v1_hash_u64(uint64_t seed, uint64_t v);

int32_t fb_mozilla_fx_map_roundtrip(
    uint64_t count,
    int64_t *out_sum);

/* ============================================================================
 * Section 71 — Wave 46 Pure-Blood Exports (8 modules / 32 symbols)
 * mozilla_smallvec, mozilla_bitflags, mozilla_percent_encoding, mozilla_itoa,
 * mozilla_utf16_iter, mozilla_form_urlencoded, mozilla_fallible_collections,
 * mozilla_strck.
 * Reaches 326 Pure-Blood C-ABI modules / 1,135 fb_* T symbols!
 * ============================================================================ */

/* mozilla_smallvec */
int32_t fb_mozilla_smallvec8_push_sum(
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint8_t *out_spilled,
    uint64_t *out_sum);

int32_t fb_mozilla_smallvec8_unspill_check(
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t keep_len,
    uint8_t *out_spilled_after);

int32_t fb_mozilla_smallvec8_dedup_len(
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_len);

int32_t fb_mozilla_smallvec32_roundtrip_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_spilled,
    uint64_t *out_len);

/* mozilla_bitflags */
uint64_t fb_mozilla_bf_union(uint64_t a, uint64_t b);
uint64_t fb_mozilla_bf_difference(uint64_t a, uint64_t b);
int32_t fb_mozilla_bf_contains(uint64_t bits, uint64_t other);

int32_t fb_mozilla_bf_format_rwx(
    uint64_t bits,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_percent_encoding */
int32_t fb_mozilla_pct_encode_component(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_pct_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_pct_encode_path(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_pct_should_encode_query(uint8_t b);

/* mozilla_itoa */
int32_t fb_mozilla_itoa_u64(
    uint64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_itoa_i64(
    int64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_itoa_hex_lower_u64(
    uint64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_itoa_hex_upper_u64(
    uint64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_utf16_iter */
int32_t fb_mozilla_utf16_len_of_utf8(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);

int32_t fb_mozilla_utf16_le_to_utf8_lossy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_utf16_be_to_utf8_lossy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_utf16_is_valid_le(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* mozilla_form_urlencoded */
int32_t fb_mozilla_form_parse_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_mozilla_form_byte_serialize(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_form_get_first(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_form_append_pair(
    const uint8_t *prefix_ptr,
    uint64_t prefix_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *val_ptr,
    uint64_t val_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_fallible_collections */
int32_t fb_mozilla_fallible_budget_charge(
    uint64_t limit,
    uint64_t used,
    uint64_t req,
    uint64_t *out_next);

int32_t fb_mozilla_fallible_tryvec_push_sum(
    uint64_t max_elems,
    uint64_t max_bytes,
    const int64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_accepted,
    int64_t *out_sum);

int32_t fb_mozilla_fallible_trystring_fit(
    uint64_t max_bytes,
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_fallible_trymap_roundtrip(
    uint64_t max_bytes,
    uint64_t count,
    uint64_t *out_accepted,
    int64_t *out_sum);

/* mozilla_strck */
int32_t fb_mozilla_strck_is_http_token(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_strck_is_dns_label(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_strck_is_uri_scheme(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_strck_sanitize_dns_label(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ============================================================================
 * Section 72 — Wave 47 Pure-Blood Exports (8 modules / 32 symbols)
 * mozilla_linked_hash_map, mozilla_zerovec, mozilla_byteorder, mozilla_ringbuf,
 * mozilla_writeable, mozilla_cubeb_core, mozilla_crossbeam_deque,
 * mozilla_adler2.
 * Reaches 334 Pure-Blood C-ABI modules / 1,167 fb_* T symbols!
 * ============================================================================ */

/* mozilla_linked_hash_map */
int32_t fb_mozilla_lhm_insert_order(
    const uint64_t *keys_ptr,
    uint64_t keys_len,
    uint64_t *out_front,
    uint64_t *out_back);

int32_t fb_mozilla_lhm_refresh_front_back(
    const uint64_t *keys_ptr,
    uint64_t keys_len,
    uint64_t refresh_key,
    uint64_t *out_front,
    uint64_t *out_back);

int32_t fb_mozilla_lhm_lru_evict_count(
    uint64_t cap,
    const uint64_t *keys_ptr,
    uint64_t keys_len,
    uint64_t *out_evicted,
    uint64_t *out_last_evicted);

int32_t fb_mozilla_lhm_str_contains(
    const uint8_t *k1_ptr,
    uint64_t k1_len,
    const uint8_t *k2_ptr,
    uint64_t k2_len);

/* mozilla_zerovec */
int32_t fb_mozilla_zv_u32_validate(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_mozilla_zv_u32_bsearch(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t needle,
    uint64_t *out_idx);

int32_t fb_mozilla_zv_u64_bsearch(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t needle,
    uint64_t *out_idx);

int32_t fb_mozilla_vzv16_validate(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

/* mozilla_byteorder */
int32_t fb_mozilla_bo_read_u32_be(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_val);

int32_t fb_mozilla_bo_read_u32_le(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_val);

int32_t fb_mozilla_bo_read_i24_be(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t *out_val);

int32_t fb_mozilla_bo_read_u64_be(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_val);

/* mozilla_ringbuf */
int32_t fb_mozilla_rb_u8_roundtrip_len(
    uint64_t cap,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_written,
    uint64_t *out_read);

int32_t fb_mozilla_rb_u8_overwrite_last(
    uint64_t cap,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_evicted,
    uint8_t *out_front);

int32_t fb_mozilla_rb_u8_transfer_len(
    uint64_t src_cap,
    uint64_t dst_cap,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_n,
    uint64_t *out_moved);

int32_t fb_mozilla_rb_f32_push_pop_sum(
    uint64_t cap,
    const float *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_count,
    float *out_sum);

/* mozilla_writeable */
uint64_t fb_mozilla_wr_lh_add_capacity(
    uint64_t lo_a,
    uint64_t hi_a,
    uint64_t lo_b,
    uint64_t hi_b);

int32_t fb_mozilla_wr_eq_utf8_two_chunks(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    const uint8_t *t_ptr,
    uint64_t t_len);

int32_t fb_mozilla_wr_cmp_utf8_two_chunks(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    const uint8_t *t_ptr,
    uint64_t t_len,
    int32_t *out_ord);

int32_t fb_mozilla_wr_parts_is_utf8_boundary(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t idx);

/* mozilla_cubeb_core */
uint32_t fb_mozilla_cubeb_layout_channel_count(uint32_t layout);
uint32_t fb_mozilla_cubeb_layout_for_channels(uint32_t channels);

int32_t fb_mozilla_cubeb_validate_params(
    uint32_t fmt_code,
    uint32_t rate,
    uint32_t channels,
    uint32_t layout,
    uint32_t prefs);

int32_t fb_mozilla_cubeb_frames_to_us(
    uint64_t frames,
    uint32_t rate,
    uint64_t *out_us);

/* mozilla_crossbeam_deque */
int32_t fb_mozilla_cbdq_lifo_order(
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_first,
    uint64_t *out_last);

int32_t fb_mozilla_cbdq_fifo_steal_order(
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_first_stolen,
    uint64_t *out_last_popped);

int32_t fb_mozilla_cbdq_steal_batch_len(
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_stolen,
    uint64_t *out_remaining);

int32_t fb_mozilla_cbdq_injector_batch_pop(
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_popped,
    uint64_t *out_batched);

/* mozilla_adler2 */
int32_t fb_mozilla_adler32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_checksum);

uint32_t fb_mozilla_adler32_raw(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_mozilla_adler32_combine(
    uint32_t adler1,
    uint32_t adler2,
    uint64_t len2);

uint32_t fb_mozilla_adler32_roll(
    uint32_t adler,
    uint64_t window_len,
    uint8_t out_byte,
    uint8_t in_byte);

/* ============================================================================
 * Section 73 — Wave 48 Pure-Blood Exports (8 modules / 33 symbols)
 * mozilla_zeroize, mozilla_crossbeam_channel, mozilla_rand_chacha,
 * mozilla_simdutf8, mozilla_fastrand, mozilla_tempfile, mozilla_sha1 (5),
 * mozilla_md5.
 * Reaches 342 Pure-Blood C-ABI modules / EXACT 1,200 fb_* T symbols!
 * ============================================================================ */

/* mozilla_zeroize */
int32_t fb_mozilla_zeroize_is_all_zero_ct(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_zeroize_ct_eq(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_mozilla_zeroize_wipe_check(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_wiped);

int32_t fb_mozilla_zeroize_key32_wipe(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_zeroed);

/* mozilla_crossbeam_channel */
int32_t fb_mozilla_cbc_bounded_roundtrip(
    uint64_t cap,
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_sent,
    uint64_t *out_recv);

int32_t fb_mozilla_cbc_disconnect_drain(
    uint64_t cap,
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_drained);

int32_t fb_mozilla_cbc_unbounded_sum(
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_count,
    uint64_t *out_sum);

int32_t fb_mozilla_cbc_recv_disconnected_check(uint64_t cap);

/* mozilla_rand_chacha */
int32_t fb_mozilla_chacha20_u64(
    uint64_t seed_u64,
    uint64_t word_pos,
    uint64_t *out_val);

int32_t fb_mozilla_chacha12_u64(
    uint64_t seed_u64,
    uint64_t word_pos,
    uint64_t *out_val);

int32_t fb_mozilla_chacha8_u64(
    uint64_t seed_u64,
    uint64_t word_pos,
    uint64_t *out_val);

int32_t fb_mozilla_chacha20_fill_bytes(
    const uint8_t *seed_ptr,
    uint64_t seed_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_simdutf8 */
int32_t fb_mozilla_simdutf8_is_ascii(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_simdutf8_is_valid(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_simdutf8_validate_compat(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_valid_up_to,
    uint64_t *out_err_len);

int32_t fb_mozilla_simdutf8_count_codepoints(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

/* mozilla_fastrand */
int32_t fb_mozilla_fastrand_u64(
    uint64_t seed,
    uint64_t *out_val);

int32_t fb_mozilla_fastrand_range_u64(
    uint64_t seed,
    uint64_t lo,
    uint64_t hi,
    uint64_t *out_val);

int32_t fb_mozilla_fastrand_fill_bytes(
    uint64_t seed,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_fastrand_alphanumeric(
    uint64_t seed,
    uint8_t *out_byte);

/* mozilla_tempfile */
int32_t fb_mozilla_tempfile_is_safe_name(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_tempfile_generate_name(
    const uint8_t *prefix_ptr,
    uint64_t prefix_len,
    uint64_t rand_len,
    uint64_t seed,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_tempfile_stage_path(
    const uint8_t *dir_ptr,
    uint64_t dir_len,
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint64_t seed,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_tempfile_registry_alloc_count(
    uint64_t count,
    uint64_t seed,
    uint64_t *out_allocated);

/* mozilla_sha1 */
int32_t fb_mozilla_sha1_digest(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_sha1_hex(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_hmac_sha1(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_hmac_sha1_verify_ct(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *tag_ptr,
    uint64_t tag_len);

int32_t fb_mozilla_sha1_websocket_accept(
    const uint8_t *key_ptr,
    uint64_t key_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_md5 */
int32_t fb_mozilla_md5_digest(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_md5_hex(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_hmac_md5(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_md5_http_digest_ha1(
    const uint8_t *user_ptr,
    uint64_t user_len,
    const uint8_t *realm_ptr,
    uint64_t realm_len,
    const uint8_t *pass_ptr,
    uint64_t pass_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ============================================================================
 * Section 74 — Wave 49 Pure-Blood Exports (8 modules / 32 symbols)
 * mozilla_sha2, mozilla_minimal_lexical, mozilla_num_integer,
 * mozilla_chunky_vec, mozilla_base16, mozilla_circular, mozilla_parking_lot,
 * mozilla_serde_path_to_error.
 * Reaches 350 Pure-Blood C-ABI modules / EXACT 1,232 fb_* T symbols!
 * ============================================================================ */

/* mozilla_sha2 */
int32_t fb_mozilla_sha256_digest(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_sha512_digest(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_hmac_sha256(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_hmac_sha256_verify_ct(
    const uint8_t *key_ptr,
    uint64_t key_len,
    const uint8_t *msg_ptr,
    uint64_t msg_len,
    const uint8_t *tag_ptr,
    uint64_t tag_len);

/* mozilla_minimal_lexical */
int32_t fb_mozilla_ml_parse_f64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    double *out_val);

int32_t fb_mozilla_ml_parse_f32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    float *out_val);

int32_t fb_mozilla_ml_parse_hex_f64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    double *out_val);

int32_t fb_mozilla_ml_format_hex_f64(
    double val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_num_integer */
uint64_t fb_mozilla_num_gcd_u64(uint64_t a, uint64_t b);

int32_t fb_mozilla_num_lcm_u64(
    uint64_t a,
    uint64_t b,
    uint64_t *out_val);

uint64_t fb_mozilla_num_isqrt_u64(uint64_t n);

int32_t fb_mozilla_num_mod_inverse_u64(
    uint64_t a,
    uint64_t m,
    uint64_t *out_val);

/* mozilla_chunky_vec */
int32_t fb_mozilla_cv64_push_pop_sum(
    uint64_t shift,
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_chunks,
    uint64_t *out_sum);

int32_t fb_mozilla_cv64_extend_get(
    uint64_t shift,
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t idx,
    uint64_t *out_val);

int32_t fb_mozilla_cv64_truncate_shrink(
    uint64_t shift,
    uint64_t count,
    uint64_t new_len,
    uint64_t *out_chunks_after);

int32_t fb_mozilla_cv64_copy_range_sum(
    uint64_t shift,
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t start,
    uint64_t count,
    uint64_t *out_copied,
    uint64_t *out_sum);

/* mozilla_base16 */
int32_t fb_mozilla_b16_encode_lower(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_b16_encode_upper(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_b16_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_b16_is_valid(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* mozilla_circular */
int32_t fb_mozilla_circ_write_read_len(
    uint64_t cap,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t read_max,
    uint64_t *out_read,
    uint64_t *out_avail);

int32_t fb_mozilla_circ_find_crlf(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_idx);

int32_t fb_mozilla_circ_consume_line_crlf(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_circ_shift_grow_cap(
    uint64_t init_cap,
    uint64_t grow_to,
    uint64_t *out_cap);

/* mozilla_parking_lot */
int32_t fb_mozilla_pl_mutex_cycle_ok(void);
int32_t fb_mozilla_pl_rwlock_upgrade_ok(void);

int32_t fb_mozilla_pl_rwlock_reader_count(
    uint64_t readers,
    uint64_t *out_count);

int32_t fb_mozilla_pl_once_lifecycle_ok(void);

/* mozilla_serde_path_to_error */
int32_t fb_mozilla_serde_path_format_sample(
    const uint8_t *map_ptr,
    uint64_t map_len,
    uint64_t seq_idx,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_serde_path_json_ptr_sample(
    const uint8_t *map_ptr,
    uint64_t map_len,
    uint64_t seq_idx,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_serde_json_ptr_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

int32_t fb_mozilla_serde_json_ptr_is_valid(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* =========================================================================
 * Section 75: Wave 50 — Golden Milestone (358 modules / 1,264 fb_* T!)
 *   mozilla_walkdir, mozilla_cargo_platform, mozilla_clap_lex,
 *   mozilla_serde_urlencoded, mozilla_anstyle, mozilla_unicode_ident,
 *   mozilla_utf8parse, mozilla_num_rational
 * ========================================================================= */

/* mozilla_walkdir */
int32_t fb_mozilla_wd_join_path(
    const uint8_t *parent_ptr,
    uint64_t parent_len,
    const uint8_t *child_ptr,
    uint64_t child_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_wd_sample_count(
    uint64_t depth_limit,
    int32_t contents_first,
    uint64_t *out_count);

int32_t fb_mozilla_wd_sample_first_path(
    uint64_t depth_limit,
    int32_t contents_first,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_wd_detect_symlink_loop(void);

/* mozilla_cargo_platform */
int32_t fb_mozilla_cp_is_valid_spec(
    const uint8_t *spec_ptr,
    uint64_t spec_len);

int32_t fb_mozilla_cp_matches_linux_x64(
    const uint8_t *spec_ptr,
    uint64_t spec_len);

int32_t fb_mozilla_cp_matches_mac_arm64(
    const uint8_t *spec_ptr,
    uint64_t spec_len);

int32_t fb_mozilla_cp_format_canonical(
    const uint8_t *spec_ptr,
    uint64_t spec_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_clap_lex */
int32_t fb_mozilla_clx_is_escape(
    const uint8_t *arg_ptr,
    uint64_t arg_len);

int32_t fb_mozilla_clx_is_stdio(
    const uint8_t *arg_ptr,
    uint64_t arg_len);

int32_t fb_mozilla_clx_is_number(
    const uint8_t *arg_ptr,
    uint64_t arg_len);

int32_t fb_mozilla_clx_split_long(
    const uint8_t *arg_ptr,
    uint64_t arg_len,
    uint8_t *out_name_ptr,
    uint64_t out_name_cap,
    uint64_t *out_name_len,
    int32_t *out_has_val,
    uint8_t *out_val_ptr,
    uint64_t out_val_cap,
    uint64_t *out_val_len);

/* mozilla_serde_urlencoded */
int32_t fb_mozilla_su_percent_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_su_pair_count(
    const uint8_t *query_ptr,
    uint64_t query_len,
    uint64_t *out_count);

int32_t fb_mozilla_su_has_key(
    const uint8_t *query_ptr,
    uint64_t query_len,
    const uint8_t *key_ptr,
    uint64_t key_len);

int32_t fb_mozilla_su_get_str(
    const uint8_t *query_ptr,
    uint64_t query_len,
    const uint8_t *key_ptr,
    uint64_t key_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_anstyle */
int32_t fb_mozilla_anst_render_ansi_fg_bg(
    uint8_t fg_idx,
    uint8_t bg_idx,
    int32_t bold,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_anst_render_rgb_fg(
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_anst_strip_ansi(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_anst_parse_sgr_is_bold(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* mozilla_unicode_ident */
int32_t fb_mozilla_uid_is_xid_start(uint32_t cp);
int32_t fb_mozilla_uid_is_xid_continue(uint32_t cp);

int32_t fb_mozilla_uid_is_ident_str(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_uid_scan_ident_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);

/* mozilla_utf8parse */
int32_t fb_mozilla_u8p_is_valid_utf8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_u8p_decode_lossy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_u8p_decode_strict(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_u8p_count_replacement_lossy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count);

/* mozilla_num_rational */
int32_t fb_mozilla_nr_gcd_reduce(
    int64_t numer,
    int64_t denom,
    int64_t *out_numer,
    int64_t *out_denom);

int32_t fb_mozilla_nr_add(
    int64_t n1,
    int64_t d1,
    int64_t n2,
    int64_t d2,
    int64_t *out_numer,
    int64_t *out_denom);

int32_t fb_mozilla_nr_to_f64(
    int64_t numer,
    int64_t denom,
    double *out_val);

int32_t fb_mozilla_nr_from_f64_approx(
    double x,
    int64_t max_denom,
    int64_t *out_numer,
    int64_t *out_denom);

/* =========================================================================
 * Section 76: Wave 51 — 1,300 Milestone (366 modules / 1,300 fb_* T!)
 *   mozilla_powerfmt, mozilla_httparse, mozilla_deranged, mozilla_termcolor,
 *   mozilla_half, mozilla_errno, mozilla_cachemap2, mozilla_float_cmp
 * ========================================================================= */

/* mozilla_powerfmt */
uint64_t fb_mozilla_pf_measure_u64_width(uint64_t v, uint32_t radix);

int32_t fb_mozilla_pf_format_u64_hex_padded(
    uint64_t v,
    uint64_t width,
    int32_t upper,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_pf_format_i64_signed_padded(
    int64_t v,
    uint64_t width,
    int32_t zero_pad,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_pf_format_fixed_dec_i64(
    int64_t scaled,
    uint32_t decimals,
    uint64_t pad_width,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_httparse */
int32_t fb_mozilla_hp_is_token_byte(uint8_t b);
int32_t fb_mozilla_hp_is_uri_byte(uint8_t b);

int32_t fb_mozilla_hp_parse_chunk_size(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_size,
    uint64_t *out_consumed);

int32_t fb_mozilla_hp_parse_request_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_headers,
    uint64_t *out_count);

int32_t fb_mozilla_hp_parse_response_code(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_headers,
    uint16_t *out_code);

/* mozilla_deranged */
int32_t fb_mozilla_dr_ri64_clamp(
    int64_t v,
    int64_t min_val,
    int64_t max_val,
    int64_t *out_val);

int32_t fb_mozilla_dr_ri64_checked_add(
    int64_t v,
    int64_t min_val,
    int64_t max_val,
    int64_t delta,
    int64_t *out_val);

int32_t fb_mozilla_dr_ru64_wrap(
    uint64_t v,
    uint64_t min_val,
    uint64_t max_val,
    uint64_t *out_val);

int32_t fb_mozilla_dr_ri64_parse_in_range(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t min_val,
    int64_t max_val,
    int64_t *out_val);

/* mozilla_termcolor */
int32_t fb_mozilla_tc_parse_color_ok(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_tc_parse_spec_is_bold(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_tc_render_fg_text(
    const uint8_t *color_ptr,
    uint64_t color_len,
    const uint8_t *text_ptr,
    uint64_t text_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_tc_resolve_choice(
    int32_t requested,
    int32_t is_tty,
    int32_t no_color,
    int32_t term_dumb);

/* mozilla_half */
uint16_t fb_mozilla_half_f32_to_f16(float v);
float fb_mozilla_half_f16_to_f32(uint16_t bits);
uint16_t fb_mozilla_half_f32_to_bf16(float v);
float fb_mozilla_half_bf16_to_f32(uint16_t bits);
uint16_t fb_mozilla_half_f16_add(uint16_t a, uint16_t b);

/* mozilla_errno */
int32_t fb_mozilla_errno_is_ok(int32_t code);
int32_t fb_mozilla_errno_is_transient(int32_t code);

int32_t fb_mozilla_errno_name(
    int32_t code,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_errno_description(
    int32_t code,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_errno_format(
    int32_t code,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_cachemap2 */
int32_t fb_mozilla_cm64_dedup_count(
    const uint64_t *keys_ptr,
    uint64_t count,
    uint64_t *out_unique);

int32_t fb_mozilla_cm64_lookup_slot(
    const uint64_t *keys_ptr,
    uint64_t count,
    uint64_t target,
    uint32_t *out_slot);

int32_t fb_mozilla_cm_intern_two_eq(
    const uint8_t *s1_ptr,
    uint64_t s1_len,
    const uint8_t *s2_ptr,
    uint64_t s2_len);

int32_t fb_mozilla_cm_intern_len_pair(
    const uint8_t *s1_ptr,
    uint64_t s1_len,
    const uint8_t *s2_ptr,
    uint64_t s2_len,
    uint64_t *out_len);

/* mozilla_float_cmp */
int32_t fb_mozilla_fcmp_ulps_diff_f32(float a, float b, int32_t *out_diff);
int32_t fb_mozilla_fcmp_ulps_diff_f64(double a, double b, int64_t *out_diff);
int32_t fb_mozilla_fcmp_approx_eq_f32(float a, float b, float eps, int32_t ulps);
int32_t fb_mozilla_fcmp_approx_eq_f64(double a, double b, double eps, int64_t ulps);
double fb_mozilla_fcmp_next_up_f64(double x);

/* =========================================================================
 * Section 77: Wave 52 — (374 modules / 1,332 fb_* T!)
 *   mozilla_bytemuck, mozilla_naga_types, mozilla_enum_map,
 *   mozilla_raw_window_handle, mozilla_error_graph, mozilla_atomic_refcell,
 *   mozilla_http_body, mozilla_async_task
 * ========================================================================= */

/* mozilla_bytemuck */
int32_t fb_mozilla_bm_is_aligned_to(uint64_t addr, uint64_t align);
int32_t fb_mozilla_bm_align_up_pow2(uint64_t addr, uint64_t align, uint64_t *out_val);

int32_t fb_mozilla_bm_checked_cast_slice_len(
    uint64_t in_len,
    uint64_t in_elem_size,
    uint64_t out_elem_size,
    uint64_t *out_len);

int32_t fb_mozilla_bm_pack_uniform_f32x4(
    float v0,
    float v1,
    float v2,
    float v3,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_naga_types */
uint32_t fb_mozilla_naga_round_up_align(uint32_t align, uint32_t offset);
int32_t fb_mozilla_naga_storage_has_load(uint32_t flags);
int32_t fb_mozilla_naga_storage_has_store(uint32_t flags);

int32_t fb_mozilla_naga_uniform_array_stride(
    uint32_t elem_size,
    uint32_t elem_align,
    uint32_t *out_stride);

/* mozilla_enum_map */
int32_t fb_mozilla_em_u64_sum(
    uint64_t variant_count,
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_sum);

int32_t fb_mozilla_em_u64_max_entry(
    uint64_t variant_count,
    const uint64_t *vals_ptr,
    uint64_t vals_len,
    uint64_t *out_disc,
    uint64_t *out_val);

int32_t fb_mozilla_em_sparse_count(
    uint64_t variant_count,
    uint64_t disc_a,
    uint64_t disc_b,
    uint64_t *out_count);

int32_t fb_mozilla_em_u64_inc_get(
    uint64_t variant_count,
    uint64_t disc,
    uint64_t delta,
    uint64_t *out_val);

/* mozilla_raw_window_handle */
int32_t fb_mozilla_rwh_validate_pair(
    int32_t display_kind,
    uint64_t display_ptr,
    int32_t window_kind,
    uint64_t window_ptr);

int32_t fb_mozilla_rwh_validate_display(
    int32_t display_kind,
    uint64_t display_ptr);

int32_t fb_mozilla_rwh_display_name(
    int32_t display_kind,
    uint64_t display_ptr,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_rwh_window_name(
    int32_t window_kind,
    uint64_t window_ptr,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_error_graph */
int32_t fb_mozilla_eg_chain_is_acyclic(int32_t add_cycle);
int32_t fb_mozilla_eg_chain_root_count(uint64_t *out_count);
int32_t fb_mozilla_eg_chain_affected_count(uint64_t *out_count);
int32_t fb_mozilla_eg_chain_node_count(uint64_t *out_count);

/* mozilla_atomic_refcell */
int32_t fb_mozilla_arc_borrow_cycle_ok(void);
int32_t fb_mozilla_arc_mut_blocks_shared(void);
int32_t fb_mozilla_arc_reader_count(uint64_t borrows, uint64_t *out_count);

int32_t fb_mozilla_arc_box_replace_ok(
    uint64_t init_val,
    uint64_t new_val,
    uint64_t *out_prev);

/* mozilla_http_body */
int32_t fb_mozilla_hb_is_trailer_name(const uint8_t *src_ptr, uint64_t src_len);
int32_t fb_mozilla_hb_hint_add_exact(uint64_t a, uint64_t b, uint64_t *out_val);

int32_t fb_mozilla_hb_collect_full(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_bytes,
    uint64_t *out_len);

int32_t fb_mozilla_hb_hint_is_exact(uint64_t lower, int32_t has_upper, uint64_t upper);

/* mozilla_async_task */
int32_t fb_mozilla_at_lifecycle_complete_ok(void);
int32_t fb_mozilla_at_cancel_closes(void);
int32_t fb_mozilla_at_ref_count_inc_dec(uint64_t adds, uint64_t *out_count);
int32_t fb_mozilla_at_pool_spawn_count(uint64_t n_tasks, uint64_t *out_len);

/* =========================================================================
 * Section 78: Wave 53 — (382 modules / 1,364 fb_* T!)
 *   mozilla_mtu, mozilla_litrs, mozilla_rustversion, mozilla_triple_buffer,
 *   mozilla_smawk, mozilla_unix_path, mozilla_wgpu_types, mozilla_sharded_slab
 * ========================================================================= */

/* mozilla_mtu */
uint16_t fb_mozilla_mtu_max_udp_payload(uint16_t mtu, int32_t is_ipv6);

int32_t fb_mozilla_mtu_pmtud_probe_step(
    uint16_t base_mtu,
    uint16_t max_mtu,
    int32_t is_ipv6,
    uint16_t *out_probe);

int32_t fb_mozilla_mtu_pmtud_ptb_clamp(
    uint16_t base_mtu,
    uint16_t max_mtu,
    uint16_t reported_mtu,
    uint16_t *out_mtu);

int32_t fb_mozilla_mtu_table_lookup_v4(
    uint32_t prefix_v4,
    uint8_t prefix_len,
    uint16_t route_mtu,
    uint32_t ip,
    uint16_t *out_mtu);

/* mozilla_litrs */
int32_t fb_mozilla_litrs_classify(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t *out_kind);

int32_t fb_mozilla_litrs_parse_bool(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t *out_val);

int32_t fb_mozilla_litrs_parse_int_lo(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_lo);

int32_t fb_mozilla_litrs_parse_str(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_rustversion */
int32_t fb_mozilla_rv_is_valid_date(uint16_t year, uint8_t month, uint8_t day);

int32_t fb_mozilla_rv_parse_minor_patch(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_minor,
    uint16_t *out_patch);

int32_t fb_mozilla_rv_is_valid_pred(
    const uint8_t *pred_ptr,
    uint64_t pred_len);

int32_t fb_mozilla_rv_eval_pred(
    const uint8_t *ver_ptr,
    uint64_t ver_len,
    const uint8_t *pred_ptr,
    uint64_t pred_len);

/* mozilla_triple_buffer */
int32_t fb_mozilla_tb_u64_overwrite_ok(
    uint64_t init_val,
    uint64_t first_pub,
    uint64_t second_pub,
    uint64_t *out_read);

int32_t fb_mozilla_tb_u64_perm_ok(uint64_t steps);
int32_t fb_mozilla_tb_u64_single_update_ok(uint64_t val);
int32_t fb_mozilla_tb_generic_perm_ok(void);

/* mozilla_smawk */
int32_t fb_mozilla_smawk_is_monge(
    uint64_t rows,
    uint64_t cols,
    const int64_t *mat_ptr,
    uint64_t mat_len);

int32_t fb_mozilla_smawk_row_minima(
    uint64_t rows,
    uint64_t cols,
    const int64_t *mat_ptr,
    uint64_t mat_len,
    uint64_t *out_ptr,
    uint64_t out_cap);

int32_t fb_mozilla_smawk_col_minima(
    uint64_t rows,
    uint64_t cols,
    const int64_t *mat_ptr,
    uint64_t mat_len,
    uint64_t *out_ptr,
    uint64_t out_cap);

int32_t fb_mozilla_smawk_dp_breaks(
    uint64_t n,
    const int64_t *weights_ptr,
    int64_t target_width,
    uint64_t *out_ptr,
    uint64_t out_cap);

/* mozilla_unix_path */
int32_t fb_mozilla_upath_is_abs(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_upath_normalize(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_upath_join(
    const uint8_t *base_ptr,
    uint64_t base_len,
    const uint8_t *rhs_ptr,
    uint64_t rhs_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_upath_extension(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_wgpu_types */
int32_t fb_mozilla_wgpu_validate_buffer_usages(uint32_t usages);
uint32_t fb_mozilla_wgpu_max_mips_2d(uint32_t width, uint32_t height);

int32_t fb_mozilla_wgpu_texture_copy_size_rgba8(
    uint32_t width,
    uint32_t height,
    uint32_t depth,
    uint32_t bytes_per_row,
    uint32_t rows_per_image,
    uint64_t *out_size);

uint32_t fb_mozilla_wgpu_default_max_texture_2d(void);

/* mozilla_sharded_slab */
uint64_t fb_mozilla_sslab_pack_key(
    uint32_t shard_idx,
    uint32_t page_idx,
    uint32_t slot_idx,
    uint32_t generation);

int32_t fb_mozilla_sslab_unpack_key(
    uint64_t key,
    uint32_t *out_shard,
    uint32_t *out_page,
    uint32_t *out_slot,
    uint32_t *out_gen);

uint64_t fb_mozilla_sslab_page_capacity(uint64_t page_idx);
int32_t fb_mozilla_sslab_aba_reject_ok(uint64_t val_a, uint64_t val_b);

/* =========================================================================
 * Section 79: Wave 54 — 1,400 Milestone (390 modules / 1,400 fb_* T!)
 *   mozilla_oneshot, mozilla_presser, mozilla_uniffi_meta, mozilla_core_maths,
 *   mozilla_comedy, mozilla_core_detect, mozilla_flagset, mozilla_fragile
 * ========================================================================= */

/* mozilla_oneshot */
int32_t fb_mozilla_os_send_recv_ok(uint64_t val, uint64_t *out_val);
int32_t fb_mozilla_os_send_drop_sender_ok(uint64_t val, uint64_t *out_val);
int32_t fb_mozilla_os_drop_recv_blocks_send(uint64_t val);
int32_t fb_mozilla_os_pool_roundtrip_ok(uint64_t val, uint64_t *out_val);

/* mozilla_presser */
int32_t fb_mozilla_presser_copy_aligned_offset(
    uint64_t slab_size,
    uint64_t base_align,
    uint64_t copy_len,
    uint64_t align,
    uint64_t *out_offset,
    uint64_t *out_padding);

int32_t fb_mozilla_presser_two_copy_padding(
    uint64_t slab_size,
    uint64_t first_len,
    uint64_t second_len,
    uint64_t align,
    uint64_t *out_offset2,
    uint64_t *out_padding);

int32_t fb_mozilla_presser_slab_remaining(
    uint64_t slab_size,
    uint64_t copy_len,
    uint64_t align,
    uint64_t *out_rem);

int32_t fb_mozilla_presser_validate_new(uint64_t slab_size, uint64_t base_align);

/* mozilla_uniffi_meta */
int32_t fb_mozilla_um_fnv1a_checksum16(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_sum);

int32_t fb_mozilla_um_encode_namespace(
    const uint8_t *crate_ptr,
    uint64_t crate_len,
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_um_decode_is_valid(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mozilla_um_decode_kind(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t *out_kind);

int32_t fb_mozilla_um_fn_checksum_empty(
    const uint8_t *ns_ptr,
    uint64_t ns_len,
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint16_t *out_sum);

/* mozilla_core_maths */
double fb_mozilla_cm_sin(double x);
double fb_mozilla_cm_cos(double x);
double fb_mozilla_cm_hypot(double x, double y);
double fb_mozilla_cm_atan2(double y, double x);
double fb_mozilla_cm_cbrt(double x);

/* mozilla_comedy */
int32_t fb_mozilla_comedy_hresult_failed(uint32_t hr);
uint16_t fb_mozilla_comedy_hresult_facility(uint32_t hr);
uint32_t fb_mozilla_comedy_hresult_from_win32(uint32_t win32_err);

int32_t fb_mozilla_comedy_hresult_name(
    uint32_t hr,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_mozilla_comedy_guid_is_valid(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* mozilla_core_detect */
uint64_t fb_mozilla_cd_decode_x86_cpuid(
    uint32_t leaf1_ecx,
    uint32_t leaf1_edx,
    uint32_t leaf7_ebx,
    uint32_t leaf7_ecx,
    uint64_t xcr0);

uint64_t fb_mozilla_cd_decode_arm64_hwcap(uint64_t hwcap, uint64_t hwcap2);
int32_t fb_mozilla_cd_select_simd_tier(uint64_t x86_bits);

int32_t fb_mozilla_cd_parse_cpuinfo_flags(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_bits);

int32_t fb_mozilla_cd_format_x86_features(
    uint64_t x86_bits,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_flagset */
int32_t fb_mozilla_fs32_validate_bits(uint32_t bits, uint32_t valid_mask);
uint32_t fb_mozilla_fs32_complement(uint32_t bits, uint32_t valid_mask);
uint32_t fb_mozilla_fs64_bit_count(uint64_t bits, uint64_t valid_mask);

int32_t fb_mozilla_fs64_lowest_highest(
    uint64_t bits,
    uint64_t valid_mask,
    uint32_t *out_lo,
    uint32_t *out_hi);

/* mozilla_fragile */
int32_t fb_mozilla_fragile_same_thread_ok(
    uint64_t val,
    uint64_t owner_tid,
    uint64_t *out_val);

int32_t fb_mozilla_fragile_wrong_thread_rejected(
    uint64_t owner_tid,
    uint64_t caller_tid);

int32_t fb_mozilla_fragile_take_once_ok(uint64_t val, uint64_t owner_tid);

int32_t fb_mozilla_fragile_sticky_drop_thread(
    uint64_t tid_a,
    uint64_t tid_b,
    uint64_t *out_dropped);

/* =========================================================================
 * Section 80: Wave 55 (398 modules / 1,432 fb_* T!)
 *   mozilla_type_map, mozilla_jxl_transforms, mozilla_murmurhash3,
 *   mozilla_macho_unwind_info, mozilla_keccak, mozilla_id_arena,
 *   mozilla_sys_locale, mozilla_potential_utf
 * ========================================================================= */

/* mozilla_type_map */
int32_t fb_mozilla_tm_type_id_from_name(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_tid);
int32_t fb_mozilla_tm_insert_get_u64(
    uint64_t tid,
    uint64_t val,
    uint64_t *out_val);
int32_t fb_mozilla_tm_replace_remove_ok(
    uint64_t tid,
    int64_t v1,
    int64_t v2,
    int64_t *out_prev,
    int64_t *out_removed);
int32_t fb_mozilla_tm_named_roundtrip(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t val,
    uint64_t *out_val);

/* mozilla_jxl_transforms */
int32_t fb_mozilla_jxl_tendency(
    int32_t prev_avg,
    int32_t avg,
    int32_t next_avg);
int32_t fb_mozilla_jxl_select_afv_corner(uint32_t corner);
int32_t fb_mozilla_jxl_dct4_roundtrip(const float *in_ptr, float *out_ptr);
int32_t fb_mozilla_jxl_squeeze_1d_roundtrip(
    const int32_t *in_ptr,
    uint64_t len,
    int32_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_murmurhash3 */
int32_t fb_mozilla_mmh3_x86_32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t seed,
    uint32_t *out_hash);
int32_t fb_mozilla_mmh3_x64_128(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t seed,
    uint64_t *out_h1,
    uint64_t *out_h2);
int32_t fb_mozilla_mmh3_x86_128(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t seed,
    uint64_t *out_h1,
    uint64_t *out_h2);
int32_t fb_mozilla_mmh3_smhasher_verify(uint32_t variant, uint32_t *out_hash);

/* mozilla_macho_unwind_info */
int32_t fb_mozilla_mui_parse_header_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_index_count);
int32_t fb_mozilla_mui_lookup_encoding(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t pc_rva,
    uint32_t *out_encoding,
    uint32_t *out_lsda,
    uint32_t *out_has_lsda);
int32_t fb_mozilla_mui_decode_arm64(
    uint32_t enc,
    uint32_t *out_mode,
    uint32_t *out_stack_size,
    uint32_t *out_has_lsda);
int32_t fb_mozilla_mui_decode_x86_64(
    uint32_t enc,
    uint32_t *out_mode,
    uint32_t *out_stack_size,
    uint32_t *out_has_lsda);

/* mozilla_keccak */
int32_t fb_mozilla_keccak_sha3_256(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_keccak_sha3_512(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_keccak_256(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_keccak_shake256(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t req_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_id_arena */
int32_t fb_mozilla_ida_alloc_get_u64(
    uint32_t arena_id,
    uint64_t val,
    uint32_t *out_index,
    uint64_t *out_val);
int32_t fb_mozilla_ida_set_roundtrip_u64(
    uint32_t arena_id,
    uint64_t initial,
    uint64_t updated,
    uint64_t *out_val);
int32_t fb_mozilla_ida_cross_arena_rejected(uint32_t arena_a, uint32_t arena_b);
int32_t fb_mozilla_ida_range_contains(
    uint32_t start,
    uint32_t end,
    uint32_t arena_id,
    uint32_t idx,
    uint32_t id_arena);

/* mozilla_sys_locale */
int32_t fb_mozilla_sloc_is_posix_c(const uint8_t *src_ptr, uint64_t src_len);
int32_t fb_mozilla_sloc_parse_posix(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_sloc_canonicalize_bcp47(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_sloc_resolve_env(
    const uint8_t *lc_all_ptr,
    uint64_t lc_all_len,
    const uint8_t *lc_msg_ptr,
    uint64_t lc_msg_len,
    const uint8_t *lang_ptr,
    uint64_t lang_len,
    const uint8_t *language_ptr,
    uint64_t language_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_potential_utf */
int32_t fb_mozilla_pu8_is_valid_utf8(const uint8_t *src_ptr, uint64_t src_len);
int32_t fb_mozilla_pu8_valid_prefix_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);
int32_t fb_mozilla_pu8_to_utf8_lossy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_wtf8_to_utf8_lossy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* =========================================================================
 * Section 81: Wave 56 (407 modules / 1,468 fb_* T!)
 *   mozilla_phf_generator, mozilla_toml_datetime, mozilla_moz_cbor,
 *   mozilla_mls_rs_core, mozilla_windows_strings, mozilla_procfs_core,
 *   mozilla_windows_numerics, mozilla_utf_types, mozilla_windows_result
 * ========================================================================= */

/* mozilla_phf_generator */
int32_t fb_mozilla_phf_siphash13_128(
    uint64_t k0,
    uint64_t k1,
    uint32_t len_prefix,
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_h1,
    uint64_t *out_h2);
uint32_t fb_mozilla_phf_displace(
    uint32_t f1,
    uint32_t f2,
    uint32_t d1,
    uint32_t d2);
int32_t fb_mozilla_phf_hash_str(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t key,
    uint32_t *out_g,
    uint32_t *out_f1,
    uint32_t *out_f2);
int32_t fb_mozilla_phf_generate_verify_csv(
    const uint8_t *csv_ptr,
    uint64_t csv_len,
    uint64_t *out_key,
    uint64_t *out_count);

/* mozilla_toml_datetime */
int32_t fb_mozilla_tdt_is_leap_year(uint16_t year);
uint8_t fb_mozilla_tdt_days_in_month(uint16_t year, uint8_t month);
int32_t fb_mozilla_tdt_parse_epoch_secs(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_epoch);
int32_t fb_mozilla_tdt_canonicalize(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_moz_cbor */
int32_t fb_mozilla_cbor_validate(const uint8_t *src_ptr, uint64_t src_len);
int32_t fb_mozilla_cbor_canonicalize(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_cbor_encode_u64(
    uint64_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_cbor_encode_text(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* mozilla_mls_rs_core */
int32_t fb_mozilla_mls_tree_root(uint32_t leaf_count, uint32_t *out_root);
int32_t fb_mozilla_mls_varint_encode(
    uint32_t val,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_mls_varint_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_val,
    uint64_t *out_consumed);
int32_t fb_mozilla_mls_cipher_suite_info(
    uint16_t cs_id,
    uint32_t *out_hash_len,
    uint32_t *out_key_len,
    uint32_t *out_nonce_len);

/* mozilla_windows_strings */
int32_t fb_mozilla_ws_bstr_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_ws_bstr_decode_lossy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);
int32_t fb_mozilla_ws_pcwstr_validate_nul(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_units);
int32_t fb_mozilla_ws_hstring_unit_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_units);

/* mozilla_procfs_core */
int32_t fb_mozilla_pfs_parse_stat(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t *out_pid,
    int32_t *out_ppid,
    int64_t *out_rss,
    uint8_t *out_comm_ptr,
    uint64_t out_comm_cap,
    uint64_t *out_comm_len);
int32_t fb_mozilla_pfs_parse_maps_count(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_count,
    uint64_t *out_exec_bytes);
int32_t fb_mozilla_pfs_parse_status_kb(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t *out_pid,
    uint64_t *out_vm_size_kb,
    uint64_t *out_vm_rss_kb);
int32_t fb_mozilla_pfs_parse_meminfo_kb(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_total_kb,
    uint64_t *out_avail_kb,
    uint64_t *out_swap_free_kb);

/* mozilla_windows_numerics */
float fb_mozilla_wn_mat3x2_det(float m11, float m12, float m21, float m22);
int32_t fb_mozilla_wn_mat4x4_det(const float *m_ptr, float *out_det);
int32_t fb_mozilla_wn_mat4x4_invert(const float *m_ptr, float *out_ptr);
int32_t fb_mozilla_wn_quat_rotate_vec3(
    float qx,
    float qy,
    float qz,
    float qw,
    float vx,
    float vy,
    float vz,
    float *out_xyz);

/* mozilla_utf_types */
int32_t fb_mozilla_ut_detect_bom(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_kind,
    uint64_t *out_bom_len);
int32_t fb_mozilla_ut_utf8_to_utf16_offset(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t byte_off,
    uint64_t *out_u16_off);
int32_t fb_mozilla_ut_utf16_to_utf8_offset(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t u16_off,
    uint64_t *out_byte_off);
int32_t fb_mozilla_ut_utf8_to_utf32_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_len);

/* mozilla_windows_result */
uint32_t fb_mozilla_wr_ntstatus_to_hresult(uint32_t nt);
uint32_t fb_mozilla_wr_hresult_from_win32(uint32_t code);
uint32_t fb_mozilla_wr_ntstatus_severity(uint32_t nt);
int32_t fb_mozilla_wr_ntstatus_name(
    uint32_t nt,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

/* ---------- Wave 17: Zero-Alloc libxul.so Replacements ---------- */

#define FB_MTB_HAS_CHARSET    1u
#define FB_MTB_CHARSET_QUOTED 2u
#define FB_MTB_PARAM_FOUND    4u
#define FB_MTB_ACCEPT         8u

typedef struct FbMediaTypeBounds {
    uint64_t type_start;
    uint64_t type_end;
    uint64_t charset_start;
    uint64_t charset_end;
    uint64_t charset_param_start;
    uint64_t charset_param_end;
    uint32_t flags;
    uint32_t reserved;
} FbMediaTypeBounds;

int32_t fb_cors_referrer_policy_from_token_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    uint8_t allow_legacy);

int32_t fb_http_unescape_quoted_string(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_http_default_status_text(
    uint16_t code,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_http_parse_simple_color_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    uint32_t *out_nscolor);

int32_t fb_ws_subprotocol_match(
    const uint8_t *list_ptr,
    uint64_t list_len,
    const uint8_t *proto_ptr,
    uint64_t proto_len);

int32_t fb_http_parse_media_type_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t strict,
    FbMediaTypeBounds *out_ptr);

/* ---------- Wave 18: Zero-Alloc libxul.so Replacements ---------- */

#define FB_NV_IS_QUOTED     1u
#define FB_NV_INVALID_VALUE 2u
#define FB_NV_SKIP          4u

typedef struct FbTokenValueBounds {
    uint64_t tok_start;
    uint64_t tok_end;
    uint64_t val_start;
    uint64_t val_end;
    uint64_t next_pos;
    uint32_t eq_found;
    uint32_t reserved;
} FbTokenValueBounds;

typedef struct FbNameValueBounds {
    uint64_t name_start;
    uint64_t name_end;
    uint64_t val_start;
    uint64_t val_end;
    uint32_t flags;
    uint32_t reserved;
} FbNameValueBounds;

typedef struct FbTokenItemBounds {
    uint64_t start;
    uint64_t end;
    uint64_t next_pos;
    uint32_t found;
    uint32_t reserved;
} FbTokenItemBounds;

int32_t fb_mime_parse_segment_number(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mime_decode_q(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_cookie_contains_ctl(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_cookie_parse_token_value_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbTokenValueBounds *out_ptr);

int32_t fb_http_parse_name_and_value_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t allow_invalid_value,
    FbNameValueBounds *out_ptr);

int32_t fb_http_next_tokenized_item_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t delim,
    FbTokenItemBounds *out_ptr);

/* ---------- Wave 19: Core nsURLParsers.cpp Zero-Alloc Replacements ---------- */

typedef struct FbUrlPathBounds {
    uint32_t fp_pos;
    int32_t fp_len;
    uint32_t q_pos;
    int32_t q_len;
    uint32_t ref_pos;
    int32_t ref_len;
} FbUrlPathBounds;

typedef struct FbUrlFileNameBounds {
    uint32_t base_pos;
    int32_t base_len;
    uint32_t ext_pos;
    int32_t ext_len;
} FbUrlFileNameBounds;

typedef struct FbUrlFilePathBounds {
    uint32_t dir_pos;
    int32_t dir_len;
    uint32_t base_pos;
    int32_t base_len;
    uint32_t ext_pos;
    int32_t ext_len;
} FbUrlFilePathBounds;

typedef struct FbUrlUserInfoBounds {
    uint32_t user_pos;
    int32_t user_len;
    uint32_t pass_pos;
    int32_t pass_len;
} FbUrlUserInfoBounds;

typedef struct FbUrlServerInfoBounds {
    uint32_t host_pos;
    int32_t host_len;
    int32_t port;
    uint32_t reserved;
} FbUrlServerInfoBounds;

typedef struct FbUrlAuthorityBounds {
    uint32_t user_pos;
    int32_t user_len;
    uint32_t pass_pos;
    int32_t pass_len;
    uint32_t host_pos;
    int32_t host_len;
    int32_t port;
    uint32_t reserved;
} FbUrlAuthorityBounds;

int32_t fb_url_parse_path_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlPathBounds *out_ptr);

int32_t fb_url_parse_filename_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlFileNameBounds *out_ptr);

int32_t fb_url_parse_filepath_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlFilePathBounds *out_ptr);

int32_t fb_url_parse_userinfo_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlUserInfoBounds *out_ptr);

int32_t fb_url_parse_serverinfo_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlServerInfoBounds *out_ptr);

int32_t fb_url_parse_authority_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlAuthorityBounds *out_ptr);

/* ---------- Wave 20: Zero-Alloc libxul.so Replacements (-> 90) ---------- */

#define FB_UH_HAS_SCHEME 1u
#define FB_UH_WS_ONLY    2u

typedef struct FbUrlHeadBounds {
    uint32_t scheme_pos;
    int32_t scheme_len;
    uint32_t rest_pos;
    int32_t rest_len;
    uint32_t flags;
    uint32_t reserved;
} FbUrlHeadBounds;

typedef struct FbUrlAuthPathBounds {
    uint32_t auth_pos;
    int32_t auth_len;
    uint32_t path_pos;
    int32_t path_len;
} FbUrlAuthPathBounds;

int32_t fb_url_parse_url_head_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlHeadBounds *out_ptr);

int32_t fb_url_parse_after_scheme_noauth_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlAuthPathBounds *out_ptr);

int32_t fb_url_parse_after_scheme_auth_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlAuthPathBounds *out_ptr);

int32_t fb_url_parse_after_scheme_std_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbUrlAuthPathBounds *out_ptr);

int32_t fb_csp_percent_decode_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    uint16_t *dst_ptr,
    uint64_t dst_cap_u16,
    uint64_t *out_len_u16);

int32_t fb_url_normalize_pct2e_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint64_t *out_len);

/* ---------- Wave 21: Zero-Alloc libxul.so Replacements (90 -> 96) ---------- */

#define FB_DIGEST_ALGO_SPECIFIED   0x01u
#define FB_DIGEST_ALGO_MD5         0x02u
#define FB_DIGEST_ALGO_MD5_SESS    0x04u
#define FB_DIGEST_ALGO_SHA256      0x08u
#define FB_DIGEST_ALGO_SHA256_SESS 0x10u
#define FB_DIGEST_QOP_AUTH         0x01u
#define FB_DIGEST_QOP_AUTH_INT     0x02u

typedef struct FbDigestChallenge {
    uint32_t realm_off;
    uint32_t realm_len;
    uint32_t domain_off;
    uint32_t domain_len;
    uint32_t nonce_off;
    uint32_t nonce_len;
    uint32_t opaque_off;
    uint32_t opaque_len;
    uint16_t algorithm;
    uint16_t qop;
    uint8_t stale;
    uint8_t pad0;
    uint16_t pad1;
} FbDigestChallenge;

typedef struct FbCoalesceResult {
    uint32_t prefix_len;
    uint32_t last_slash;
    uint32_t end_of_basename;
    uint32_t reserved;
} FbCoalesceResult;

int32_t fb_http_digest_parse_challenge(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbDigestChallenge *out_ptr);

int32_t fb_http_digest_quote_string(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_url_collapse_dots_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    FbCoalesceResult *out_ptr);

int32_t fb_http_parse_legacy_font_size_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_http_is_valid_element_local_name_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_http_is_valid_attr_local_name_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

/* ---------- Wave 22: DOM/HTML/MIME Zero-Alloc Validators ---------- */

int32_t fb_http_is_valid_namespace_prefix_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_http_is_valid_doctype_name_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_http_parse_qualified_name_relaxed_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    int32_t is_attr,
    uint64_t *out_colon);

int32_t fb_http_is_valid_sandbox_flag_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_http_is_js_mime_type_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_http_is_special_window_name_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

/* ---------- Wave 23: XML 1.0 & MIME/Response Header Zero-Alloc Validators ---------- */

int32_t fb_xml_is_valid_name_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_xml_is_valid_char_data_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_http_is_forbidden_response_header(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_js_mime_type(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_plain_text_type(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_utf8_only_plain_text_type(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* ---------- Wave 24: HTML Integer, CSP Directive/Keyword, Image Flavor & Local Ref ---------- */

typedef struct FbHtmlIntResult {
    int32_t value;
    uint32_t flags;
} FbHtmlIntResult;

int32_t fb_html_parse_integer_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    FbHtmlIntResult *out_ptr);

int32_t fb_html_parse_integer(
    const uint8_t *src_ptr,
    uint64_t src_len,
    FbHtmlIntResult *out_ptr);

int32_t fb_csp_string_to_directive_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_csp_is_quoteless_keyword_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_http_is_flavor_image(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_html_is_local_ref_url_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

/* ---------- Wave 25: HTML5 <input> Year/Month/Week/Date/Time/DateTimeLocal Parsers ---------- */

typedef struct FbDateTimeLocal {
    uint32_t year;
    uint32_t month;
    uint32_t day;
    uint32_t time_ms;
} FbDateTimeLocal;

int32_t fb_html_parse_year_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    uint32_t *out_year);

int32_t fb_html_parse_month_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    uint32_t *out_year,
    uint32_t *out_month);

int32_t fb_html_parse_week_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    uint32_t *out_year,
    uint32_t *out_week);

int32_t fb_html_parse_date_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    uint32_t *out_year,
    uint32_t *out_month,
    uint32_t *out_day);

int32_t fb_html_parse_time_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    uint32_t *out_ms);

int32_t fb_html_parse_datetime_local_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    FbDateTimeLocal *out_ptr);

/* ---------- Wave 26: HTML Dimension, ASCII Email, URL Char-Set & Lowercase Helpers ---------- */

typedef struct FbHtmlDimension {
    double dval;
    int32_t ival;
    uint8_t kind;
    uint8_t canonical;
    uint16_t pad;
} FbHtmlDimension;

int32_t fb_html_parse_dimension_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    int32_t ensure_nonzero,
    FbHtmlDimension *out_ptr);

int32_t fb_html_is_valid_email_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16);

int32_t fb_url_find_char_in_set(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    const uint8_t *set_ptr,
    uint64_t set_len,
    uint64_t *out_off);

int32_t fb_url_find_char_not_in_set(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    const uint8_t *set_ptr,
    uint64_t set_len,
    uint64_t *out_off);

int32_t fb_url_rfind_char_not_in_set(
    const uint8_t *buf_ptr,
    uint64_t buf_len,
    const uint8_t *set_ptr,
    uint64_t set_len,
    uint64_t *out_off);

int32_t fb_url_to_lower_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len);

/* ---------- Wave 27: Data URI Trim/Base64, Root Domain, WT<->H3 Err, PseudoAttr, LowerCstr ---------- */

int32_t fb_data_uri_trim_and_base64_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_start,
    uint64_t *out_end);

int32_t fb_net_has_root_domain(
    const uint8_t *input_ptr,
    uint64_t input_len,
    const uint8_t *host_ptr,
    uint64_t host_len);

uint64_t fb_http_wt_err_to_h3(
    uint32_t wt_code);

int32_t fb_http_h3_err_to_wt(
    uint64_t h3_code,
    uint32_t *out_wt);

int32_t fb_dom_get_pseudo_attr_bounds_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    const uint16_t *name_ptr,
    uint64_t name_len,
    uint64_t *out_off,
    uint64_t *out_len);

int32_t fb_url_to_lower_cstr_inplace(
    uint8_t *buf_ptr,
    uint64_t max_len);

/* ---------- Wave 28: nsColor (Hex/LooseHex/Compose) & nsEscape (Unescape/HTML/nsEscape) ---------- */

int32_t fb_gfx_hex_to_rgba_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    int32_t allow_alpha,
    uint32_t *out_rgba);

int32_t fb_gfx_loose_hex_to_rgb_u16(
    const uint16_t *src_ptr,
    uint64_t len_u16,
    uint32_t *out_rgba);

uint32_t fb_gfx_compose_colors(
    uint32_t bg,
    uint32_t fg);

int32_t fb_url_unescape_count_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint64_t *out_len);

int32_t fb_html_escape_append(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_url_ns_escape(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t flags,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

/* ---------- Wave 29: NS_UnescapeURL (flags) & nsReadableUtils ---------- */

int32_t fb_url_unescape_flags(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t flags,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_str_to_upper_ascii_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len);

int32_t fb_str_to_upper_ascii_copy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap);

int32_t fb_str_to_lower_ascii_copy(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap);

int32_t fb_str_find_in_readable(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t *out_off);

int32_t fb_str_rfind_in_readable(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t *out_off);

/* ---------- Wave 30: nsReadableUtils (ToLowerInplace, CI Find/RFind, UTF-16 Search) ---------- */

int32_t fb_str_to_lower_ascii_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len);

int32_t fb_str_find_in_readable_ci(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t *out_off);

int32_t fb_str_rfind_in_readable_ci(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t *out_off);

int32_t fb_str_find_in_readable_u16(
    const uint16_t *hay_ptr,
    uint64_t hay_len,
    const uint16_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t *out_off);

int32_t fb_str_rfind_in_readable_u16(
    const uint16_t *hay_ptr,
    uint64_t hay_len,
    const uint16_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t *out_off);

int32_t fb_str_find_char_in_readable_u16(
    const uint16_t *hay_ptr,
    uint64_t hay_len,
    uint16_t needle,
    uint64_t *out_off);

/* ---------- Wave 31: nsReadableUtils (FindChar, BeginsWith/EndsWith, CI Find u16) ---------- */

int32_t fb_str_find_char_in_readable(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    uint8_t needle,
    uint64_t *out_off);

int32_t fb_str_begins_with(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *sub_ptr,
    uint64_t sub_len);

int32_t fb_str_ends_with(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *sub_ptr,
    uint64_t sub_len);

int32_t fb_str_begins_with_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    const uint16_t *sub_ptr,
    uint64_t sub_len);

int32_t fb_str_ends_with_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    const uint16_t *sub_ptr,
    uint64_t sub_len);

int32_t fb_str_find_in_readable_ci_u16(
    const uint16_t *hay_ptr,
    uint64_t hay_len,
    const uint16_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t *out_off);

/* ---------- Wave 32: nsTStringComparator / nsTStringRepr (CmpCI, CountChar, RFindChar, FindCharInSet) ---------- */

int32_t fb_str_cmp_ascii_ci(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    int32_t *out_cmp);

int32_t fb_str_count_char(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t ch,
    uint64_t *out_count);

int32_t fb_str_count_char_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint16_t ch,
    uint64_t *out_count);

int32_t fb_str_rfind_char(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t ch,
    int32_t offset,
    uint64_t *out_pos);

int32_t fb_str_rfind_char_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint16_t ch,
    int32_t offset,
    uint64_t *out_pos);

int32_t fb_str_find_char_in_set(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *set_ptr,
    uint64_t set_len,
    uint64_t offset,
    uint64_t *out_pos);

/* ---------- Wave 33: nsTStringRepr (RFindCharInSet, EqualsCI, FindChar, LowerCaseFindASCII) ---------- */

int32_t fb_str_rfind_char_in_set(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *set_ptr,
    uint64_t set_len,
    int32_t offset,
    uint64_t *out_pos);

int32_t fb_str_equals_ascii_ci(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_str_equals_ascii_ci_u16(
    const uint16_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_str_find_char_offset(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t ch,
    uint64_t offset,
    uint64_t *out_pos);

int32_t fb_str_find_char_offset_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint16_t ch,
    uint64_t offset,
    uint64_t *out_pos);

int32_t fb_str_lower_find_ascii(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t offset,
    uint64_t *out_pos);

/* ---------- Wave 34: nsTStringRepr (EqualsLatin1, Find, RFind, LowerCaseFindASCII u16) ---------- */

int32_t fb_str_equals_latin1_u16(
    const uint16_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_str_find_offset(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t offset,
    uint64_t *out_pos);

int32_t fb_str_find_offset_u16(
    const uint16_t *hay_ptr,
    uint64_t hay_len,
    const uint16_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t offset,
    uint64_t *out_pos);

int32_t fb_str_rfind(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t *out_pos);

int32_t fb_str_rfind_u16(
    const uint16_t *hay_ptr,
    uint64_t hay_len,
    const uint16_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t *out_pos);

int32_t fb_str_lower_find_ascii_u16(
    const uint16_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *ndl_ptr,
    uint64_t ndl_len,
    uint64_t offset,
    uint64_t *out_pos);

/* ---------- Wave 35: nsTSubstring (StripChar, ReplaceChar, CompressWhitespace) ---------- */

int32_t fb_str_strip_char_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint8_t ch,
    uint64_t *out_len);

int32_t fb_str_strip_char_inplace_u16(
    uint16_t *buf_ptr,
    uint64_t buf_len,
    uint16_t ch,
    uint64_t *out_len);

int32_t fb_str_replace_char_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint8_t old_ch,
    uint8_t new_ch);

int32_t fb_str_replace_char_inplace_u16(
    uint16_t *buf_ptr,
    uint64_t buf_len,
    uint16_t old_ch,
    uint16_t new_ch);

int32_t fb_str_compress_ws_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint8_t trim_leading,
    uint8_t trim_trailing,
    uint64_t *out_len);

int32_t fb_str_compress_ws_inplace_u16(
    uint16_t *buf_ptr,
    uint64_t buf_len,
    uint8_t trim_leading,
    uint8_t trim_trailing,
    uint64_t *out_len);

/* ---------- Wave 36: nsTSubstring (StripCRLF, StripWhitespace, ReplaceCharInSet, TrimBounds) ---------- */

int32_t fb_str_strip_crlf_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint64_t *out_len);

int32_t fb_str_strip_crlf_inplace_u16(
    uint16_t *buf_ptr,
    uint64_t buf_len,
    uint64_t *out_len);

int32_t fb_str_strip_ws_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint64_t *out_len);

int32_t fb_str_strip_ws_inplace_u16(
    uint16_t *buf_ptr,
    uint64_t buf_len,
    uint64_t *out_len);

int32_t fb_str_replace_char_in_set_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    const uint8_t *set_ptr,
    uint64_t set_len,
    uint8_t new_ch);

int32_t fb_str_trim_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *set_ptr,
    uint64_t set_len,
    uint8_t trim_leading,
    uint8_t trim_trailing,
    uint8_t ignore_quotes,
    uint64_t *out_start,
    uint64_t *out_end);

/* ---------- Wave 37: IPv4Parser (WHATWG URL §3.5) & nsTSubstring::StripChars ---------- */

int32_t fb_url_only_ascii_digits(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_only_ascii_hex_digits(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_ends_in_a_number(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_parse_ipv4_number(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t base,
    uint32_t max_number,
    uint32_t *out_num);

int32_t fb_url_normalize_ipv4(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_ipv4);

int32_t fb_str_strip_chars_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    const uint8_t *chars_ptr,
    uint64_t chars_len,
    uint64_t *out_len);

/* ---------- Wave 38 (200 Milestone!): URLParams, MaskCRLFTab, UTF-16 Strip/Trim/Replace/FindInSet ---------- */

int32_t fb_url_form_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_url_query_split_next(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_name_len,
    uint64_t *out_val_off,
    uint64_t *out_val_len,
    uint64_t *out_consumed,
    uint8_t *out_has_eq);

int32_t fb_str_strip_crlf_tab_inplace(
    uint8_t *buf_ptr,
    uint64_t buf_len,
    uint64_t *out_len);

int32_t fb_str_strip_chars_inplace_u16(
    uint16_t *buf_ptr,
    uint64_t buf_len,
    const uint16_t *chars_ptr,
    uint64_t chars_len,
    uint64_t *out_len);

int32_t fb_str_trim_bounds_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    const uint8_t *set_ptr,
    uint64_t set_len,
    uint8_t trim_leading,
    uint8_t trim_trailing,
    uint8_t ignore_quotes,
    uint64_t *out_start,
    uint64_t *out_end);

int32_t fb_str_replace_char_in_set_inplace_u16(
    uint16_t *buf_ptr,
    uint64_t buf_len,
    const uint16_t *set_ptr,
    uint64_t set_len,
    uint16_t new_ch);

int32_t fb_str_find_char_in_set_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    const uint16_t *set_ptr,
    uint64_t set_len,
    uint64_t offset,
    uint64_t *out_pos);

int32_t fb_str_rfind_char_in_set_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    const uint16_t *set_ptr,
    uint64_t set_len,
    int32_t offset,
    uint64_t *out_pos);

/* ---------- Wave 39: Hex, LinebreakConverter & EqualsASCII cstr ---------- */

int32_t fb_str_hex_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t upper,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_str_hex_decode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_str_count_linebreaks(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t b0,
    uint8_t b1,
    uint64_t *out_count);

int32_t fb_str_count_linebreaks_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint8_t b0,
    uint8_t b1,
    uint64_t *out_count);

int32_t fb_str_equals_ascii_cstr(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *cstr_ptr,
    uint64_t cstr_max);

int32_t fb_str_equals_ascii_cstr_u16(
    const uint16_t *a_ptr,
    uint64_t a_len,
    const uint8_t *cstr_ptr,
    uint64_t cstr_max);

int32_t fb_str_lower_equals_ascii_cstr(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *cstr_ptr,
    uint64_t cstr_max);

int32_t fb_str_lower_equals_ascii_cstr_u16(
    const uint16_t *a_ptr,
    uint64_t a_len,
    const uint8_t *cstr_ptr,
    uint64_t cstr_max);

/* ---------- Wave 40: nsWildCard, CookiePrefixes u16, nsHttpResponseHead Age/ContentRange ---------- */

int32_t fb_str_wildcard_valid(
    const uint8_t *expr_ptr,
    uint64_t expr_len);

int32_t fb_str_wildcard_valid_u16(
    const uint16_t *expr_ptr,
    uint64_t expr_len);

int32_t fb_str_wildcard_scan_stop(
    const uint8_t *expr_ptr,
    uint64_t expr_len,
    uint8_t stop1,
    uint8_t stop2,
    uint64_t *out_pos);

int32_t fb_str_wildcard_scan_stop_u16(
    const uint16_t *expr_ptr,
    uint64_t expr_len,
    uint16_t stop1,
    uint16_t stop2,
    uint64_t *out_pos);

int32_t fb_cookie_prefix_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_content_range_total(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_total);

int32_t fb_http_parse_age_value(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_age);

uint32_t fb_http_compute_current_age(
    uint32_t now_secs,
    uint32_t request_time,
    uint32_t date_value,
    uint8_t has_date,
    uint32_t age_value,
    uint8_t has_age);

int32_t fb_http_auth_matches_base_uri(
    const uint8_t *scheme_ptr,
    uint64_t scheme_len,
    const uint8_t *host_ptr,
    uint64_t host_len,
    int32_t match_port,
    const uint8_t *url_ptr,
    uint64_t url_len);

int32_t fb_http_should_sanitize_header(
    const uint8_t *name_ptr,
    uint64_t name_len);

int32_t fb_http_sanitize_header_line_name_end(
    const uint8_t *line_ptr,
    uint64_t line_len,
    uint64_t *out_name_end);

int32_t fb_http_is_safe_method(
    const uint8_t *method_ptr,
    uint64_t method_len);

int32_t fb_http_status_must_validate(
    uint16_t status);

int32_t fb_http_stale_while_revalidate(
    uint32_t now_secs,
    uint32_t expiration,
    uint8_t swr_set,
    uint32_t swr_val);

int64_t fb_cookie_cap_expiry(
    int64_t now_ms,
    int64_t expiry_ms,
    int64_t max_age_cap_sec);

int64_t fb_cookie_cap_max_age(
    int64_t now_ms,
    int64_t max_age_sec,
    int64_t max_age_cap_sec);

int32_t fb_url_form_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_orb_is_blocklisted_mime(
    const uint8_t *ct_ptr,
    uint64_t ct_len);

int32_t fb_orb_is_never_sniffed_mime(
    const uint8_t *ct_ptr,
    uint64_t ct_len);

int32_t fb_orb_is_spec_breaking_mime(
    const uint8_t *ct_ptr,
    uint64_t ct_len,
    uint8_t nosniff,
    uint32_t strategy);

int32_t fb_http_xcto_first_value_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_start,
    uint64_t *out_end);

int32_t fb_http_proxy_type(
    const uint8_t *type_ptr,
    uint64_t type_len,
    uint8_t resolves_host);

int32_t fb_cookie_domain_matches(
    const uint8_t *host_ptr,
    uint64_t host_len,
    const uint8_t *raw_host_ptr,
    uint64_t raw_host_len,
    const uint8_t *domain_ptr,
    uint64_t domain_len,
    uint8_t is_domain);

int32_t fb_url_is_escape_kept(
    uint16_t ch,
    uint32_t flags);

int32_t fb_net_resolve_content_range(
    uint8_t has_start,
    uint64_t start,
    uint8_t has_end,
    uint64_t end,
    uint64_t size,
    uint64_t *out_start,
    uint64_t *out_end,
    uint64_t *out_size);

int32_t fb_sec_parse_hsts_state(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_expire_time,
    uint32_t *out_state,
    uint8_t *out_include_subdomains);

int32_t fb_sec_is_token_symbol(
    uint8_t b);

int32_t fb_http_is_token_symbol(
    uint8_t b);

int32_t fb_sec_is_quoted_text_symbol(
    uint8_t b);

int32_t fb_sec_skip_lws(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_pos);

int32_t fb_http_digest_expand_hex(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap);

int32_t fb_altsvc_parse_port(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t *out_port);

int32_t fb_altsvc_scheme_is_https(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_url_count_leading_slashes(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_is_valid_scheme_char(
    uint8_t b);

int32_t fb_mime_is_hex_digit(
    uint8_t b);

int32_t fb_mime_contains_null(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_mime_is_7bit_non_ascii_charset(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_is_permanent_redirect(
    uint32_t status);

uint32_t fb_http_disallow_https_rr(
    uint32_t caps,
    uint32_t disallow_flag,
    uint32_t force_wait_flag);

int32_t fb_str_equals_u8(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_str_equals_u16(
    const uint16_t *a_ptr,
    uint64_t a_len,
    const uint16_t *b_ptr,
    uint64_t b_len);

int32_t fb_str_equals_ascii_u8(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_str_equals_ascii_u16(
    const uint16_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_str_convert_breaks_len_u8(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t dest_break_len,
    uint64_t *out_len);

int32_t fb_str_convert_breaks_len_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint64_t dest_break_len,
    uint64_t *out_len);

int32_t fb_str_convert_breaks_inplace_u8(
    uint8_t *buf_ptr,
    uint64_t len,
    uint8_t src_ch,
    uint8_t dst_ch);

int32_t fb_str_convert_breaks_inplace_u16(
    uint16_t *buf_ptr,
    uint64_t len,
    uint8_t src_ch,
    uint8_t dst_ch);

int32_t fb_str_convert_unknown_breaks_u8(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint8_t d0,
    uint8_t d1,
    uint64_t *out_len);

int32_t fb_str_convert_unknown_breaks_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint16_t *dst_ptr,
    uint64_t dst_cap,
    uint8_t d0,
    uint8_t d1,
    uint64_t *out_len);

int32_t fb_http_version_telemetry_kind(
    uint32_t version_code);

uint64_t fb_sec_abs_diff_i64(
    int64_t a,
    int64_t b);

int32_t fb_cache_hash_evahash(
    const uint8_t *data_ptr,
    uint32_t data_len,
    uint32_t initval,
    uint32_t *out_hash);

int32_t fb_cache_hash_evahash16(
    const uint8_t *data_ptr,
    uint32_t data_len,
    uint32_t initval,
    uint16_t *out_hash);

int32_t fb_cache_key_tag_char_valid(
    uint8_t ch);

int32_t fb_cache_validity_in_or_follows(
    uint32_t offset,
    uint32_t len,
    uint32_t test_off);

int32_t fb_cache_validity_can_merge(
    uint32_t a_off,
    uint32_t a_len,
    uint32_t b_off,
    uint32_t b_len);

int32_t fb_cache_validity_less_than(
    uint32_t a_off,
    uint32_t a_len,
    uint32_t b_off,
    uint32_t b_len);

int32_t fb_cache_validity_merge(
    uint32_t a_off,
    uint32_t a_len,
    uint32_t b_off,
    uint32_t b_len,
    uint32_t *out_off,
    uint32_t *out_len);

uint64_t fb_http_zstd_max_dict_window(
    uint64_t dict_len);

int32_t fb_net_dir_index_field_type(
    const uint8_t *name_ptr,
    uint64_t name_len);

int32_t fb_net_dir_index_file_type(
    const uint8_t *val_ptr,
    uint64_t val_len);

/* GARGO Wave 1 Pure-Blood Media / Places / URL-Classifier exports */
int32_t fb_media_sniff_mp3(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_sniff_mpegts(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_sniff_container(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_sniff_mp4(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t allow_iso);

int32_t fb_media_places_is_valid_guid(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_hash_url(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t mode,
    uint64_t *out_hash);

uint64_t fb_media_places_prefix_len(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_host_port_range(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_index,
    uint64_t *out_len);

int32_t fb_media_uc_parse_canonical_num(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t allow_octal,
    uint32_t *out_val);

int32_t fb_media_uc_parse_chunk_range(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_first,
    uint32_t *out_last);
/* ---------- GARGO Wave 1: XPCOM / Intl Pure-Blood Ports ---------- */

int32_t fb_xpcom_nsid_parse(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_m0,
    uint16_t *out_m1,
    uint16_t *out_m2,
    uint8_t *out_m3);

int32_t fb_xpcom_nsid_format(
    uint32_t m0,
    uint16_t m1,
    uint16_t m2,
    const uint8_t *m3_ptr,
    uint8_t *dst_ptr,
    uint64_t dst_cap);

uint32_t fb_xpcom_snappy_mask_checksum(
    uint32_t val);

uint32_t fb_xpcom_crc32c(
    uint32_t crc,
    const uint8_t *buf_ptr,
    uint64_t buf_len);

int32_t fb_xpcom_dafsa_lookup(
    const uint8_t *graph_ptr,
    uint64_t graph_len,
    const uint8_t *key_ptr,
    uint64_t key_len);

uint16_t fb_xpcom_bidi_handle_number_u16(
    uint16_t ch,
    uint8_t prev_char_arabic,
    uint32_t num_flag);

int32_t fb_xpcom_bidi_handle_numbers_u16(
    uint16_t *buf_ptr,
    uint32_t size,
    uint32_t num_flag);

int32_t fb_xpcom_ascii_case_cmp_u16(
    const uint16_t *lhs_ptr,
    uint64_t lhs_len,
    const uint16_t *rhs_ptr,
    uint64_t rhs_len);

void fb_xpcom_to_lower_ascii_u16(
    const uint16_t *src_ptr,
    uint16_t *dst_ptr,
    uint64_t len);

int32_t fb_xpcom_ini_validate(
    const uint8_t *ptr,
    uint64_t len,
    uint32_t kind);

int32_t fb_xpcom_version_compare(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

/* GARGO Wave 2 Pure-Blood Media / EBML / Places / URL-Classifier exports */
int32_t fb_media_uc_reverse_bytes(
    uint8_t *buf_ptr,
    uint64_t len);

int32_t fb_media_uc_should_url_escape(
    uint8_t c);

int32_t fb_media_uc_special_encode(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t fold_slashes,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len,
    uint8_t *out_changed);

int32_t fb_media_uc_cleanup_hostname(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_media_uc_is_test_table(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_media_ebml_id_len(
    uint64_t class_id);

int32_t fb_media_ebml_encode_len(
    int64_t val,
    uint32_t *out_size,
    uint64_t *out_val);

uint32_t fb_media_ebml_encode_uint_size(
    uint64_t ui);

int64_t fb_media_places_round_ms(
    int64_t time_us);

int32_t fb_media_places_is_on_boundary(
    uint8_t prev_byte,
    uint8_t cur_byte);

uint64_t fb_media_places_next_search_candidate(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t search_for);

int32_t fb_media_places_reverse_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint16_t *dst_ptr,
    uint64_t dst_cap);
/* ---------- GARGO Wave 2: XPCOM CRT / Parser / Unicode / Snappy ---------- */

int32_t fb_xpcom_html5_lower_starts_ascii_u16(
    const uint16_t *str_ptr,
    uint64_t str_len,
    const uint8_t *lit_cstr);

int32_t fb_xpcom_unicode_is_cluster_extender(
    uint32_t ch,
    uint8_t category);

int32_t fb_xpcom_unicode_is_cluster_extender_no_joiners(
    uint32_t ch,
    uint8_t category);

uint32_t fb_xpcom_crt_strlen_u16(
    const uint16_t *str_ptr);

int32_t fb_xpcom_crt_strcmp_u16(
    const uint16_t *a_ptr,
    const uint16_t *b_ptr);

int32_t fb_xpcom_crt_strncmp_u16(
    const uint16_t *a_ptr,
    const uint16_t *b_ptr,
    uint64_t len);

uint64_t fb_xpcom_crt_strspnp_off(
    const uint8_t *delims_ptr,
    const uint8_t *str_ptr);

int32_t fb_xpcom_crt_ns_strcmp_u16(
    const uint16_t *a_ptr,
    const uint16_t *b_ptr);

int64_t fb_xpcom_crt_atoll(
    const uint8_t *str_ptr);

uint8_t fb_xpcom_snappy_chunk_type(
    uint8_t byte);

/* GARGO Wave 3 Pure-Blood URL-Classifier / Find / EBML exports */
uint32_t fb_media_uc_bin_search_u32(
    const uint32_t *arr_ptr,
    uint64_t arr_len,
    uint32_t start_in,
    uint32_t end_in,
    uint32_t target);

uint32_t fb_media_uc_chunk_range_len(
    uint32_t begin,
    uint32_t end);

int32_t fb_media_uc_chunk_range_fold_left(
    uint32_t self_begin,
    uint32_t self_end,
    uint32_t other_begin,
    uint32_t other_end,
    uint32_t *out_end);

int32_t fb_media_uc_chunk_range_remove(
    uint32_t self_begin,
    uint32_t self_end,
    uint32_t rm_begin,
    uint32_t rm_end,
    uint32_t *out_b1,
    uint32_t *out_e1,
    uint32_t *out_b2,
    uint32_t *out_e2);

int32_t fb_media_uc_bytes_to_hex(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap);

int32_t fb_media_uc_prefix_cmp(
    const uint8_t *a_ptr,
    const uint8_t *b_ptr);

int32_t fb_media_uc_is_v5_table(
    const uint8_t *table_ptr,
    uint64_t table_len,
    const uint8_t *prov_ptr,
    uint64_t prov_len);

uint8_t fb_media_uc_rice_lowest_bits(
    uint8_t byte,
    uint64_t bit_count);

uint8_t fb_media_uc_rice_highest_bits(
    uint8_t byte,
    uint64_t bit_count);

int32_t fb_media_find_is_space_u32(
    uint32_t ch);

int32_t fb_media_ebml_bin_size(
    uint64_t bin);
/* ---------- GARGO Wave 3: Snappy / Escape / CRT / Props / HTML5 / Locale ---------- */

uint8_t fb_xpcom_snappy_write_chunk_type(
    uint8_t chunk_type);

uint32_t fb_xpcom_snappy_read_u24(
    const uint8_t *buf_ptr);

void fb_xpcom_snappy_write_u24(
    uint8_t *buf_ptr,
    uint32_t val);

int32_t fb_xpcom_snappy_is_stream_id(
    const uint8_t *data_ptr,
    uint64_t data_len);

uint32_t fb_xpcom_escape_append_pct_u8(
    uint8_t *dst_ptr,
    uint8_t ch);

uint32_t fb_xpcom_escape_append_pct_u16(
    uint16_t *dst_ptr,
    uint16_t ch);

int32_t fb_xpcom_crt_is_upper(
    uint8_t ch);

int32_t fb_xpcom_crt_is_lower(
    uint8_t ch);

int32_t fb_xpcom_props_parse_hex_digit(
    uint16_t ch);

int32_t fb_xpcom_props_is_ws_u16(
    uint16_t ch);

int32_t fb_xpcom_html5_equals_ascii_u16(
    const uint16_t *str_ptr,
    uint64_t str_len,
    const uint8_t *lit_cstr);

int32_t fb_xpcom_html5_lower_equals_ascii_u16(
    const uint16_t *str_ptr,
    uint64_t str_len,
    const uint8_t *lit_cstr);

int32_t fb_xpcom_intl_style_to_int(
    uint8_t has_style,
    uint8_t style_code);

/* GARGO Wave 4 Pure-Blood URL-Classifier / Places exports */
int32_t fb_media_uc_is_canonical_ip(
    const uint8_t *host_ptr,
    uint64_t host_len);

int32_t fb_media_uc_parse_wait_sec(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_sec);

int32_t fb_media_uc_parse_chunk_control(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_cmd,
    uint32_t *out_num,
    uint32_t *out_hash_size,
    uint32_t *out_len);

int32_t fb_media_uc_parse_add_chunk_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_chunk);

int32_t fb_media_uc_swap_be32_inplace(
    uint8_t *buf_ptr,
    uint64_t count);

uint32_t fb_media_uc_duration_to_ms(
    int64_t seconds);

int32_t fb_media_uc_chunk_range_cmp(
    uint32_t range_begin,
    uint32_t range_end,
    uint32_t target_begin,
    uint32_t target_end);

int32_t fb_media_places_parse_bool(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_val);

int32_t fb_media_places_parse_i64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int64_t *out_val);

int32_t fb_media_places_is_hidden(
    uint8_t is_redirect,
    uint32_t transition_type,
    uint32_t framed_link_val,
    uint32_t embed_val);

/* GARGO Wave 5 Pure-Blood Extensions / Reputation / MIME / Places exports */
int32_t fb_media_ext_glob_classify(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t allow_question,
    uint64_t *out_prefix_len);

int32_t fb_media_ext_glob_to_regex(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t allow_question,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_media_ext_glob_prefix_match(
    const uint8_t *prefix_ptr,
    uint64_t prefix_len,
    const uint8_t *str_ptr,
    uint64_t str_len);

int32_t fb_media_ext_glob_exact_match(
    const uint8_t *lit_ptr,
    uint64_t lit_len,
    const uint8_t *str_ptr,
    uint64_t str_len);

int32_t fb_media_ext_is_ipv6_host_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_media_ext_has_subdomain_wildcard_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_media_rep_ends_with_ci(
    const uint8_t *str_ptr,
    uint64_t str_len,
    const uint8_t *suf_ptr,
    uint64_t suf_len);

int32_t fb_media_rep_download_type(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_bytes_to_hex_lower(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap);

uint64_t fb_media_mime_next_ext_comma(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_is_valid_place_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* GARGO Wave 6: extensions, url-classifier, reputationservice, places */
int32_t fb_media_ext_matches_domain(
    const uint8_t *pat_ptr,
    uint64_t pat_len,
    uint8_t is_wildcard,
    uint8_t match_sub,
    const uint8_t *dom_ptr,
    uint64_t dom_len);

int32_t fb_media_ext_matches_cookie_tail(
    const uint8_t *dom_ptr,
    uint64_t dom_len,
    const uint8_t *host_ptr,
    uint64_t host_len);

int32_t fb_media_ext_subsumes_domain(
    const uint8_t *self_ptr,
    uint64_t self_len,
    uint8_t self_wildcard,
    uint8_t self_sub,
    const uint8_t *other_ptr,
    uint64_t other_len,
    uint8_t other_sub);

int32_t fb_media_uc_vl_bin_search(
    const uint8_t *fullhash_ptr,
    uint64_t fullhash_len,
    const uint8_t *prefixes_ptr,
    uint64_t prefixes_len,
    uint64_t prefix_size);

int32_t fb_media_uc_classify_table_dir(
    const uint8_t *table_ptr,
    uint64_t table_len,
    const uint8_t *prov_ptr,
    uint64_t prov_len);

uint32_t fb_media_uc_http_status_bucket(uint32_t status);

int32_t fb_media_uc_bitbuf_peek_bits(
    const uint8_t *bytes_ptr,
    uint64_t byte_count,
    uint64_t byte_off,
    uint64_t bit_off,
    uint64_t bit_count,
    uint32_t *out_val_ptr);

int32_t fb_media_uc_bitbuf_consume_bits(
    uint64_t byte_count,
    uint64_t *byte_off_ptr,
    uint64_t *bit_off_ptr,
    uint64_t bit_count);

int32_t fb_media_uc_bitbuf_read_bits(
    const uint8_t *bytes_ptr,
    uint64_t byte_count,
    uint64_t *byte_off_ptr,
    uint64_t *bit_off_ptr,
    uint64_t bit_count,
    uint32_t *out_val_ptr);

int32_t fb_media_uc_bitbuf_read_eg(
    const uint8_t *bytes_ptr,
    uint64_t byte_count,
    uint64_t *byte_off_ptr,
    uint64_t *bit_off_ptr,
    uint32_t *out_val_ptr);

int32_t fb_media_rep_escape_cert_attr(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len_ptr);

int32_t fb_media_rep_escape_fingerprint(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len_ptr);

uint32_t fb_media_rep_archive_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint64_t fb_media_places_strip_scheme_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* GARGO Wave 7: sessionstore, telemetry, resistfingerprinting */
int32_t fb_media_ss_is_valid_cc_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_tel_is_in_dataset(
    uint32_t dataset,
    uint32_t containing,
    uint32_t all_ch,
    uint32_t prerelease_ch);

int32_t fb_media_tel_can_record_dataset(
    uint32_t dataset,
    uint8_t can_base,
    uint8_t can_ext,
    uint32_t all_ch,
    uint32_t prerelease_ch);

int32_t fb_media_tel_can_record_in_process(
    uint16_t processes,
    uint32_t proc_type);

int32_t fb_media_tel_is_valid_char(
    uint8_t ch,
    uint8_t allow_period,
    uint8_t allow_underscore);

int32_t fb_media_tel_is_valid_id(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_len,
    uint8_t allow_infix_period,
    uint8_t allow_infix_underscore);

uint32_t fb_media_rfp_target_video_res(uint32_t video_quality);

int32_t fb_media_rfp_spoofed_total_frames(
    double time,
    double precision_sec,
    uint32_t fps,
    uint32_t *out_frames_ptr);

int32_t fb_media_rfp_spoofed_dropped_frames(
    double time,
    uint32_t width,
    uint32_t height,
    uint32_t target_res,
    double precision_sec,
    uint32_t fps,
    uint32_t dropped_ratio,
    uint32_t *out_frames_ptr);

int32_t fb_media_rfp_spoofed_presented_frames(
    double time,
    uint32_t width,
    uint32_t height,
    uint32_t target_res,
    double precision_sec,
    uint32_t fps,
    uint32_t dropped_ratio,
    uint32_t *out_frames_ptr);

uint32_t fb_media_rfp_timer_precision_type(
    uint8_t caller_type,
    uint8_t reduce_on,
    uint8_t unconditional_on);

uint32_t fb_media_rfp_timer_precision_type_rfp_only(
    uint8_t caller_type,
    uint8_t unconditional_on);

int32_t fb_media_rfp_clamp_time_int(
    double time,
    uint32_t time_scale,
    double resolution_usec,
    int64_t *out_time_int_ptr,
    int64_t *out_res_int_ptr,
    int64_t *out_clamped_ptr);

/* GARGO Wave 8: antitracking, url-classifier, resistfingerprinting */
int32_t fb_media_at_extract_scheme(
    const uint8_t *origin_ptr,
    uint64_t origin_len,
    uint64_t *out_scheme_len_ptr);

int32_t fb_media_at_origin_matches_pattern(
    const uint8_t *origin_ptr,
    uint64_t origin_len,
    const uint8_t *pat_scheme_ptr,
    uint64_t pat_scheme_len,
    const uint8_t *pat_suffix_ptr,
    uint64_t pat_suffix_len,
    uint8_t is_wildcard);

int32_t fb_media_at_parse_pattern(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_scheme_len_ptr,
    uint64_t *out_suffix_off_ptr,
    uint8_t *out_is_wildcard_ptr);

int32_t fb_media_uc_classify_chunk_type(
    const uint8_t *table_ptr,
    uint64_t table_len,
    uint8_t cmd_byte);

int32_t fb_media_uc_classify_chunk_handler(
    const uint8_t *table_ptr,
    uint64_t table_len);

int32_t fb_media_uc_validate_chunk_ctrl(
    uint32_t length,
    uint32_t max_len,
    uint32_t hash_size,
    uint32_t prefix_size,
    uint32_t complete_size);

int32_t fb_media_uc_validate_chunk_range(
    uint32_t first,
    uint32_t last,
    uint32_t max_range);

int64_t fb_media_uc_parse_ip_end(
    const uint8_t *host_ptr,
    uint64_t host_len);

uint32_t fb_media_uc_list_name_to_threat_v4(
    const uint8_t *name_ptr,
    uint64_t name_len);

uint32_t fb_media_uc_list_name_to_threat_v5(
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint8_t is_official);

int32_t fb_media_uc_v5_local_to_server_kind(
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint8_t is_official,
    uint8_t is_android);

int32_t fb_media_uc_v5_server_to_local_kind(
    const uint8_t *name_ptr,
    uint64_t name_len,
    uint8_t is_official,
    uint8_t is_android);

uint32_t fb_media_rfp_fp_protection_type(
    uint8_t rfp_on,
    uint8_t fpp_on,
    uint8_t baseline_on);

int32_t fb_media_rfp_check_exceptional_target(
    uint8_t is_always_precompute,
    uint8_t is_js_locale,
    uint8_t is_active,
    int32_t spoof_english_pref);

/* GARGO Wave 9: docshell, uriloader, extensions, places */
int32_t fb_media_hist_is_disallowed_scheme(
    const uint8_t *scheme_ptr,
    uint64_t scheme_len);

int32_t fb_media_hist_is_about_smartpage(
    const uint8_t *scheme_ptr,
    uint64_t scheme_len,
    const uint8_t *module_ptr,
    uint64_t module_len);

int32_t fb_media_uri_is_pdf_mime(
    const uint8_t *mime_ptr,
    uint64_t mime_len);

int32_t fb_media_uri_is_guess_from_ext_mime(
    const uint8_t *mime_ptr,
    uint64_t mime_len);

int32_t fb_media_uri_is_pdf_filename_u16(
    const uint16_t *name_ptr,
    uint64_t name_len);

int32_t fb_media_uri_is_pdf_ext(
    const uint8_t *ext_ptr,
    uint64_t ext_len);

uint32_t fb_media_uri_nav_type_map(
    uint32_t vtype,
    uint8_t is_supported_img);

int32_t fb_media_ext_is_all_urls_u16(
    const uint16_t *pat_ptr,
    uint64_t pat_len);

int32_t fb_media_ext_inherits_principal_u16(
    const uint16_t *spec_ptr,
    uint64_t spec_len);

int64_t fb_media_ext_find_colon_u16(
    const uint16_t *pat_ptr,
    uint64_t pat_len);

int64_t fb_media_ext_find_slash_u16(
    const uint16_t *tail_ptr,
    uint64_t tail_len);

uint32_t fb_media_places_query_key_id(
    const uint8_t *key_ptr,
    uint64_t key_len);

int32_t fb_media_places_result_type_is_bookmark(
    uint16_t result_type,
    uint16_t tags_root,
    uint16_t roots_query,
    uint16_t left_pane);

int32_t fb_dom_parse_link_types_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    uint32_t* out_mask);

int32_t fb_dom_contains_markup_u16(
    const uint16_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_is_flash_mime_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_check_token_u16(
    const uint16_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_svg_preserve_aspect_ratio_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    uint16_t* out_align,
    uint16_t* out_meet_or_slice);

uint16_t fb_dom_svg_transform_type_u16(
    const uint16_t* src_ptr,
    uint64_t src_len);

uint16_t fb_dom_svg_length_unit_type_u16(
    const uint16_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_svg_parse_integer_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    int32_t* out_val,
    uint64_t* out_consumed);

int32_t fb_dom_svg_one_token_bounds_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    uint64_t* out_start,
    uint64_t* out_len);

int32_t fb_dom_svg_skip_comma_wsp_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    uint64_t* out_consumed);

int32_t fb_dom_fetch_validate_method_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_fetch_find_crlf_u8(
    const uint8_t* src_ptr,
    uint64_t src_len,
    uint64_t* out_off);

int32_t fb_dom_xhr_is_cors_safe_header_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_smil_parse_sec_or_min_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    uint32_t* out_val);

int32_t fb_dom_smil_parse_clock_metric_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    uint32_t* out_mult);

int32_t fb_dom_smil_clock_type_u16(
    const uint16_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_smil_check_neg_number_u16(
    const uint16_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_smil_skip_ws_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    uint64_t* out_consumed);

int32_t fb_dom_is_plugin_mime_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_window_feature_normalize_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_media_parse_h264_codec_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    int32_t strict,
    uint8_t* out_profile,
    uint8_t* out_constraint,
    uint8_t* out_level);

int32_t fb_dom_media_parse_vpx_codec_u16(
    const uint16_t* src_ptr,
    uint64_t src_len,
    uint8_t* out_fields8,
    uint8_t* out_count);

int32_t fb_dom_media_is_h265_profile_recognizable(
    uint8_t profile,
    int32_t compat_flags);

uint32_t fb_dom_media_reverse_bits_u32(
    uint32_t val);

int32_t fb_dom_media_is_aac_codec_u16(
    const uint16_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_media_is_wave_mime_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_media_resolution_bucket(
    int32_t height);

int32_t fb_dom_media_is_hls_mime_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_media_major_mime_type_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_ws_is_valid_protocol_u16(
    const uint16_t* src_ptr,
    uint64_t src_len);

uint32_t fb_dom_mp3_layer(
    uint8_t raw_layer);

uint32_t fb_dom_mp3_sample_rate(
    uint8_t raw_ver,
    uint8_t raw_srate);

uint32_t fb_dom_mp3_samples_per_frame(
    uint8_t raw_ver,
    uint8_t raw_layer);

uint32_t fb_dom_mp3_bitrate(
    uint8_t raw_ver,
    uint8_t raw_layer,
    uint8_t raw_br);

uint32_t fb_dom_mp3_slot_size(
    uint8_t raw_layer);

int32_t fb_dom_mp3_is_frame_header_byte_valid(
    int32_t pos,
    uint8_t byte_val);

int32_t fb_dom_ogg_is_valid_vorbis_tag_name_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_ogg_read_varint_u8(
    const uint8_t* src_ptr,
    uint64_t src_len,
    int64_t* out_val,
    uint64_t* out_consumed);

int32_t fb_dom_ogg_is_opus_header_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_ogg_is_skeleton_header_u8(
    const uint8_t* src_ptr,
    uint64_t src_len,
    int32_t kind);

uint32_t fb_mod_zip_hash_name(
    const uint8_t *ptr,
    uint64_t len);

uint16_t fb_mod_zip_read_le16(
    const uint8_t *ptr,
    uint64_t len);

uint32_t fb_mod_zip_read_le32(
    const uint8_t *ptr,
    uint64_t len);

uint64_t fb_mod_pref_align_offset(
    uint64_t offset,
    uint64_t align);

int32_t fb_mod_sqlite_is_error(
    int32_t rc);

int32_t fb_mod_sqlite_result_tag(
    int32_t rc);

int32_t fb_mod_chrome_is_system_path(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_chrome_default_ext_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_chrome_validate_path(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_scache_pick_base(
    const uint8_t *spec_ptr,
    uint64_t spec_len,
    const uint8_t *gre_ptr,
    uint64_t gre_len,
    const uint8_t *app_ptr,
    uint64_t app_len);

int32_t fb_mod_oa_find_suffix(
    const uint8_t *ptr,
    uint64_t len,
    uint64_t *out_pos);

int32_t fb_mod_oa_parse_partition_key_u16(
    const uint16_t *ptr,
    uint64_t len,
    uint64_t *scheme_off,
    uint64_t *scheme_len,
    uint64_t *host_off,
    uint64_t *host_len,
    int32_t *out_port,
    int32_t *out_foreign);

int32_t fb_mod_chrome_languages_match(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

uint32_t fb_mod_ssm_skip_past(
    const uint8_t *ptr,
    uint32_t len,
    uint32_t base,
    int32_t include_comma);

uint32_t fb_mod_ssm_skip_until(
    const uint8_t *ptr,
    uint32_t len,
    uint32_t base,
    int32_t include_comma);

int32_t fb_mod_cp_find_query_or_hash(
    const uint8_t *ptr,
    uint64_t len,
    uint64_t *out_pos);

uint64_t fb_mod_cp_strip_port_end(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_find_split(
    const uint8_t *ptr,
    uint64_t len,
    uint64_t *out_jar_start,
    uint64_t *out_jar_end,
    uint64_t *out_entry_start);

uint8_t fb_mod_obfs_hex_to_int(
    int32_t ch);

int32_t fb_mod_obfs_classify_header(
    const uint8_t *ptr,
    uint64_t len);

uint64_t fb_mod_obfs_main_db_len(
    const uint8_t *ptr,
    uint64_t len,
    int32_t suffix_kind);

int32_t fb_mod_zip_is_dir(
    const uint8_t *ptr,
    uint64_t len,
    int32_t is_synthetic);

int32_t fb_mod_sqlite_code_from_tag(
    int32_t tag);

uint16_t fb_mod_zip_dos_mode(
    uint8_t ext_attr_2,
    int32_t is_synthetic);

int32_t fb_mod_zip_find_extra_field(
    const uint8_t *ptr,
    uint32_t buflen,
    uint16_t target_tag,
    uint32_t *out_off,
    uint16_t *out_blocksize);

int32_t fb_mod_jar_entry_is_dir(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_is_canonical_entry(
    const uint8_t *ptr,
    uint64_t len);

uint32_t fb_mod_zip_header_perms(
    uint32_t eattr);

int32_t fb_mod_zip_pad_extra_size(
    uint32_t base_offset,
    uint16_t align_size,
    uint32_t cur_extra_len,
    uint32_t *out_pad);

int32_t fb_mod_zip_deflate_wrap_mode(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_zip_deflate_window(
    int32_t wrap_mode,
    int32_t max_wbits);

int32_t fb_mod_sqlite_like_ascii_u16(
    const uint16_t *pat_ptr,
    uint64_t pat_len,
    const uint16_t *str_ptr,
    uint64_t str_len,
    uint16_t escape_ch);

int32_t fb_mod_pref_domain_has_multi_dot(
    const uint8_t *ptr,
    uint64_t len);

uint64_t fb_mod_pref_strip_trailing_dot_len(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_is_static_magic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_is_js_leaf_ci(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_channel_telemetry_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_branch_matches(
    const uint8_t *name_ptr,
    uint64_t name_len,
    const uint8_t *branch_ptr,
    uint64_t branch_len);

int32_t fb_mod_pref_needs_trailing_dot(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_scache_validate_header(
    const uint8_t *ptr,
    uint64_t total_size,
    uint32_t *out_header_size);

int32_t fb_mod_bp_is_onion_host(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_bp_is_allowlist_scheme(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_is_wildcard_special(
    uint8_t ch);

uint64_t fb_mod_jar_escape_wildcard_len(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_find_eocdr(
    const uint8_t *ptr,
    uint64_t len,
    uint64_t eocdr_size,
    uint32_t sig,
    uint64_t *out_pos);

int32_t fb_mod_zip_read_eocdr_fields(
    const uint8_t *ptr,
    uint64_t len,
    uint64_t pos,
    uint16_t *out_entries,
    uint32_t *out_cds_off,
    uint16_t *out_comment_len);

int32_t fb_mod_zip_dos_to_ymd_hms(
    uint16_t dos_date,
    uint16_t dos_time,
    int32_t *out_year,
    int32_t *out_month0,
    int32_t *out_mday,
    int32_t *out_hour,
    int32_t *out_min,
    int32_t *out_sec);

int32_t fb_mod_zip_ymd_hms_to_dos(
    int32_t year,
    int32_t month0,
    int32_t mday,
    int32_t hour,
    int32_t min,
    int32_t sec,
    uint16_t *out_date,
    uint16_t *out_time);

uint32_t fb_mod_zip_header_len(
    uint32_t fixed_size,
    uint32_t name_len,
    uint32_t extra_len,
    uint32_t comment_len);

int32_t fb_mod_zip_check_central_diff(
    uint16_t namelen,
    uint16_t extralen,
    uint16_t commentlen,
    uint32_t max_name_len,
    uint64_t avail,
    uint32_t fixed_size,
    uint32_t *out_diff);

uint16_t fb_mod_zip_compress_method(
    int32_t compression_level);

int32_t fb_mod_zip_write_le32_at(
    uint8_t *buf_ptr,
    uint32_t buf_cap,
    uint32_t off,
    uint32_t val);

int32_t fb_mod_storage_page_size_valid(
    int32_t page_size);

int32_t fb_mod_storage_vacuum_due(
    int32_t now_sec,
    int32_t last_sec,
    int32_t interval_sec);

int32_t fb_mod_jar_contains_nul(
    const uint8_t *ptr,
    uint64_t len);

uint32_t fb_mod_jar_find_filename_start(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_telemetry_ext_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_is_omnijar_file(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_is_omnijar_res_dtd(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_needs_temp_kw(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_schema_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_uri_param_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_find_dot(
    const uint8_t *ptr,
    uint64_t len,
    uint64_t *out_pos);

int32_t fb_mod_ssm_target_scheme_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_ssm_is_null_principal_scheme_ci(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_ssm_is_allaccess_ci_u16(
    const uint16_t *ptr,
    uint64_t len);

/* Wave 52: storage, libjar, caps, chrome */
int32_t fb_mod_sqlite_is_bootstrap_db(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_is_slow_sql_db(
    const uint8_t *ptr,
    uint64_t len);

int64_t fb_mod_sqlite_round_up_chunk(
    int64_t size,
    int64_t chunk_size);

int32_t fb_mod_sqlite_col_value_type(
    int32_t sqlite_type);

int32_t fb_mod_sqlite_vtype_value_type(
    uint16_t vtype);

int32_t fb_mod_jar_read_line(
    const uint8_t *ptr,
    uint64_t len,
    uint64_t *out_next_off);

int32_t fb_mod_jar_is_bogus_entry_scheme(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_is_scheme_jar(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_oa_scheme_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_oa_suffix_attr_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_chrome_split_provider_path(
    const uint8_t *ptr,
    uint64_t len,
    uint64_t *out_prov_len,
    uint64_t *out_path_start);

int32_t fb_mod_chrome_is_ja_jp_macos_ci(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_chrome_is_en_us(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 53: libpref, zipwriter, startupcache, storage */
int32_t fb_mod_pref_escape_needed(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_escape_char_kind(
    uint8_t ch);

int32_t fb_mod_pref_decode_header(
    const uint8_t *ptr,
    uint64_t len,
    int32_t *out_type,
    int32_t *out_locked,
    int32_t *out_sanitized);

int32_t fb_mod_pref_parse_bool_char(
    uint8_t ch);

int32_t fb_mod_pref_find_rel_key_end(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_str_len_sanity(
    uint32_t len,
    uint32_t max_advisable,
    uint32_t max_len);

int32_t fb_mod_zip_write_le16_at(
    uint8_t *buf,
    uint64_t buf_len,
    uint64_t pos,
    uint16_t val);

int32_t fb_mod_zip_read_le16_at(
    const uint8_t *buf,
    uint64_t buf_len,
    uint64_t pos,
    uint16_t *out_val);

int32_t fb_mod_zip_read_le32_at(
    const uint8_t *buf,
    uint64_t buf_len,
    uint64_t pos,
    uint32_t *out_val);

int32_t fb_mod_zip_align_size_valid(
    uint16_t align_size);

int32_t fb_mod_zip_is_dir_entry_name(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_zip_is_ext_ts_valid(
    uint16_t block_size,
    uint8_t flags);

int32_t fb_mod_scache_should_compact(
    uint32_t table_count,
    uint32_t requested_count);

int32_t fb_mod_scache_resolve_scheme_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_variant_class(
    uint16_t vtype);

/* Wave 54: storage, caps, libjar */
int32_t fb_mod_sqlite_query_bucket(
    int32_t srv);

int32_t fb_mod_sqlite_is_sql_comment(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_is_file_uri(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_row_value_class(
    int32_t val_type);

int32_t fb_mod_cp_is_http_origin(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_cp_contains_caret(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_bp_json_key_kind(
    const uint8_t *ptr,
    uint64_t len,
    int32_t allow_expanded);

int32_t fb_mod_ep_json_key_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_np_json_key_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_ssm_scheme_pair_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_ssm_ascii_eq_ci(
    const uint8_t *p1,
    uint64_t l1,
    const uint8_t *p2,
    uint64_t l2);

int32_t fb_mod_ssm_is_pdfjs_host(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_default_charset_utf8(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 55: caps, chrome, storage, libjar, libpref, zipwriter */
int32_t fb_mod_dp_next_dot_pos(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_chrome_is_global_pkg(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_chrome_observe_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_is_ro_pragma(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_sqlite_is_memory_key(
    const uint8_t *ptr,
    uint64_t len);

uint16_t fb_mod_zip_prev_dir_end(
    const uint8_t *ptr,
    uint64_t len,
    uint16_t cur_dirlen);

int32_t fb_mod_zip_entry_eq(
    const uint8_t *p1,
    uint64_t l1,
    const uint8_t *p2,
    uint64_t l2);

int32_t fb_mod_jar_is_stored_or_deflated(
    uint16_t method);

uint32_t fb_mod_jar_copy_chunk_len(
    uint32_t avail,
    uint32_t buf_size,
    int32_t do_copy);

int32_t fb_mod_pref_has_trailing_dot(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_oa_is_unit_flag(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_zip_ext_ts_encode(
    uint8_t *buf,
    uint64_t buf_len,
    uint32_t epoch_sec);

/* Wave 56: zipwriter, libjar, startupcache, libpref, caps */
int32_t fb_mod_zip_encode_eocdr(
    uint8_t *buf,
    uint64_t buf_len,
    uint16_t entries,
    uint32_t cds_size,
    uint32_t cds_offset,
    uint16_t comment_len);

int32_t fb_mod_zip_encode_local_hdr(
    uint8_t *buf,
    uint64_t buf_len,
    uint16_t ver,
    uint16_t flags,
    uint16_t method,
    uint16_t time,
    uint16_t date,
    uint32_t crc,
    uint32_t csize,
    uint32_t usize,
    uint16_t name_len,
    uint16_t extra_len);

int32_t fb_mod_zip_read_ext_ts_epoch(
    const uint8_t *buf,
    uint64_t buf_len,
    uint32_t *out_epoch);

int32_t fb_mod_jar_is_scheme_jar_ci(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_scache_is_memory_only_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_scache_observe_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_cstr_cmp(
    const uint8_t *p1,
    uint64_t l1,
    const uint8_t *p2,
    uint64_t l2);

int32_t fb_mod_pref_is_same_cstr(
    const uint8_t *p1,
    uint64_t l1,
    const uint8_t *p2,
    uint64_t l2);

int32_t fb_mod_oa_has_wildcard(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_oa_is_suffix_start(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_zip_eocdr_comment_fits(
    uint64_t seek,
    uint64_t pos,
    uint64_t comment_len,
    uint64_t file_size);

int32_t fb_mod_bp_is_file_scheme(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 57: libjar, caps, libpref, storage */
int32_t fb_mod_jar_cache_observe_topic(
    const uint8_t *ptr,
    uint64_t len);

uint64_t fb_mod_jar_clamp_available(
    uint64_t out_size,
    uint64_t total_out,
    uint64_t max_avail);

uint32_t fb_mod_jar_copy_read_len(
    uint32_t req,
    uint32_t out_size,
    uint32_t total_out);

int32_t fb_mod_ssm_is_invalid_origin_prefix(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_is_beta_channel(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_observe_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_has_prefix(
    const uint8_t *pref_ptr,
    uint64_t pref_len,
    const uint8_t *branch_ptr,
    uint64_t branch_len);

int32_t fb_mod_pref_is_xpcom_shutdown(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_storage_is_idle_daily(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_storage_wrap_start_index(
    int32_t start_idx,
    int32_t count);

uint64_t fb_mod_storage_like_escaped_len_u8(
    const uint8_t *ptr,
    uint64_t len,
    uint8_t esc);

uint64_t fb_mod_storage_like_escaped_len_u16(
    const uint16_t *ptr,
    uint64_t len,
    uint16_t esc);

int32_t fb_mod_storage_should_skip_sort_warn(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 58: zipwriter CDS codec, libjar channel MIME, caps, storage VFS/fs */
int32_t fb_mod_zip_encode_cds_hdr(
    uint8_t *buf,
    uint64_t buf_len,
    uint16_t ver_made,
    uint16_t ver_needed,
    uint16_t flags,
    uint16_t method,
    uint16_t time,
    uint16_t date,
    uint32_t crc,
    uint32_t csize,
    uint32_t usize,
    uint16_t name_len,
    uint16_t field_len,
    uint16_t comment_len,
    uint16_t disk,
    uint16_t iattr,
    uint32_t eattr,
    uint32_t offset);

int32_t fb_mod_zip_decode_cds_hdr(
    const uint8_t *buf,
    uint64_t buf_len,
    uint16_t *out_u16,
    uint32_t *out_u32);

int32_t fb_mod_zip_encode_pad_extra_hdr(
    uint8_t *buf,
    uint64_t buf_len,
    uint32_t pad_size);

uint32_t fb_mod_zip_copy_chunk(
    uint32_t count,
    uint32_t buf_size);

uint32_t fb_mod_zip_cds_shift_offset(
    uint32_t next_off,
    uint32_t cur_off);

int32_t fb_mod_jar_is_http_index_mime(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_is_text_css_mime(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_jar_is_newtab_noscripts(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_ssm_is_file_to_moz_icon_ci(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *dst_ptr,
    uint64_t dst_len);

int32_t fb_mod_storage_is_default_vfs_name(
    const uint8_t *ptr,
    uint64_t len,
    int32_t is_win);

int32_t fb_mod_storage_fs_is_eq_path_constraint(
    int32_t col,
    int32_t usable,
    uint8_t op,
    uint8_t eq_op);

/* Wave 59: CRX/ZIP binary offsets, deflate/datastream, storage enc/quota/obfs */
int32_t fb_mod_crx_data_offset(
    const uint8_t *buf,
    uint64_t buf_len,
    uint32_t crx_magic,
    uint32_t *out_offset);

int32_t fb_mod_zip_local_data_offset(
    const uint8_t *data,
    uint64_t data_len,
    uint64_t local_off,
    uint32_t local_sig,
    uint64_t local_hdr_size,
    uint64_t *out_offset);

uint32_t fb_mod_zip_readahead_len(
    uint32_t first_u32,
    uint32_t fd_len);

int32_t fb_mod_zip_check_central_sig(
    const uint8_t *buf,
    uint64_t buf_len,
    uint32_t central_sig);

int32_t fb_mod_zip_read_eocdr_central_off(
    const uint8_t *buf,
    uint64_t buf_len,
    uint64_t eocdr_off,
    uint32_t *out_off);

uint32_t fb_mod_zip_deflate_bytes_to_write(
    uint32_t buf_size,
    uint32_t avail_out);

uint32_t fb_mod_zip_complete_csize(
    int64_t pos,
    uint32_t offset,
    uint32_t hdr_len);

int32_t fb_mod_enc_observe_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_quota_is_wal_name(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_obfs_is_sqlite_magic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_obfs_payload_len(
    int32_t n_byte,
    int32_t reserved,
    int32_t prefix_len);

/* Wave 60: StartupCache bounds/headers, ObfuscatingVFS hex/page1, ZipWriter seek */
int32_t fb_mod_scache_entry_bounds_ok(
    uint32_t offset,
    uint32_t comp_size,
    uint32_t cur_off,
    uint64_t data_len);

int32_t fb_mod_scache_next_offset(
    uint32_t cur_off,
    uint32_t comp_size,
    uint32_t *out_next);

uint64_t fb_mod_scache_chunk_len(
    uint64_t total,
    uint64_t pos,
    uint64_t chunk_size);

uint32_t fb_mod_scache_compressed_delta(
    uint64_t end_off,
    uint64_t start_off);

int32_t fb_mod_scache_encode_entry_hdr(
    uint8_t *buf,
    uint64_t buf_len,
    uint32_t offset,
    uint32_t comp_size);

int32_t fb_mod_obfs_is_change_counter_read(
    int32_t in_ckpt,
    int64_t offset,
    int32_t amt,
    int64_t cc_off,
    int32_t cc_len);

int32_t fb_mod_obfs_should_decode_amt(
    int32_t amt,
    int32_t pgsz,
    int32_t wal_hdr,
    int32_t in_ckpt);

int32_t fb_mod_obfs_init_empty_db_page(
    uint8_t *buf,
    uint64_t buf_len,
    uint8_t reserved);

int32_t fb_mod_obfs_is_page_size_pragma_ci(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_obfs_decode_hex_key(
    const uint8_t *hex_ptr,
    uint64_t hex_len,
    uint8_t *out_ptr,
    uint64_t out_len);

int32_t fb_mod_zip_clamp_seek_window(
    int64_t seek,
    uint32_t length,
    int64_t *out_seek,
    uint32_t *out_len);

/* Wave 61: SQLite Levenshtein DP/case/LIKE, pref len-prefix, QuotaVFS i64 */
int32_t fb_mod_sqlite_min3(
    int32_t a,
    int32_t b,
    int32_t c);

int32_t fb_mod_sqlite_levenshtein_u16(
    const uint16_t *s_ptr,
    uint64_t s_len,
    const uint16_t *t_ptr,
    uint64_t t_len,
    int32_t *scratch,
    uint64_t scratch_cap,
    int32_t *out_dist);

int32_t fb_mod_sqlite_ascii_case_u16(
    uint16_t *ptr,
    uint64_t len,
    int32_t to_upper);

int32_t fb_mod_sqlite_like_ascii_eq(
    uint16_t a,
    uint16_t b);

int32_t fb_mod_sqlite_stmt_utf16_chars(
    int32_t byte_len);

int32_t fb_mod_pref_parse_len_prefix(
    const uint8_t *ptr,
    uint64_t len,
    uint32_t *out_val,
    uint64_t *out_consumed);

int32_t fb_mod_quota_parse_i64(
    const uint8_t *ptr,
    uint64_t len,
    int64_t *out_val);

/* Wave 62: permissions, appshell, xpcom/threads, xpcom/ioutils, js/xpconnect */
int32_t fb_mod_perm_is_magic_file_host(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_perm_observe_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_perm_is_replace_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_perm_is_deleted_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_appwin_clamp_size(
    int32_t val,
    int32_t min_val,
    int32_t has_max,
    int32_t max_val);

int32_t fb_mod_appwin_cap_dim(
    int32_t val,
    int32_t avail,
    int32_t slop);

int32_t fb_mod_appwin_windowtype_kind_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_appwin_bool_attr_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_appwin_is_document_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_appwin_is_min_width_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_appwin_size_with_limit(
    int32_t win_dim,
    int32_t desired,
    int32_t shell_item);

int32_t fb_mod_timer_sleep_topic(
    const uint8_t *ptr,
    uint64_t len);

uint32_t fb_mod_task_runnable_name_len(
    uint32_t name_len,
    uint32_t buf_size);

uint32_t fb_mod_ioutils_chunk_len(
    uint64_t remaining);

int32_t fb_mod_xpc_watchdog_cat_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_scheme_kind(
    const uint8_t *ptr,
    uint64_t len);

uint32_t fb_mod_xpc_clamp_cpu_count(
    int32_t proc);

int32_t fb_mod_xpc_is_window_class(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 63: extensions/{auth,spellcheck}, js/xpconnect/{loader,wrappers}, xpcom/components */
int32_t fb_mod_auth_module_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_preloader_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_is_xdr_magic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_is_url_magic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_cache_header_ok(
    uint64_t size,
    uint64_t magic_size);

int32_t fb_mod_xpc_url_scheme_kind(
    const uint8_t *ptr,
    uint64_t len);

uint64_t fb_mod_xpc_profiler_url_len(
    uint64_t len);

int32_t fb_mod_xpc_is_about_scheme(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_is_activity_stream_path(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_cat_observe_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_spell_ends_with_dic_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_spell_profile_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_is_cross_origin_class(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 64: autoconfig, auth, spellcheck, xpconnect, components, threads, appshell */
int32_t fb_mod_acfg_is_prefservice_read_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_acfg_is_beta_or_release(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_acfg_is_profile_after_change(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_auth_ntlm_prefix_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_spell_clamp_before_offset(
    int32_t offset,
    int32_t buf_len);

uint64_t fb_mod_xpc_clamp_stack_quota(
    uint64_t avail,
    uint64_t min_q,
    uint64_t max_q);

uint64_t fb_mod_xpc_min_stack_quota(
    uint64_t uncapped,
    uint64_t cap);

double fb_mod_xpc_min_slow_script_limit(
    double pref_limit,
    double cutoff);

int32_t fb_mod_xpc_is_get_interface_pair(
    const uint8_t *iface_ptr,
    uint64_t iface_len,
    const uint8_t *prop_ptr,
    uint64_t prop_len);

int32_t fb_mod_xpc_is_components_utils_class(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_is_locales_changed_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_manifest_is_category(
    const uint8_t *ptr,
    uint64_t len);

float fb_mod_cpu_usage_floor(
    int32_t num_cpus,
    float floor_val);

float fb_mod_cpu_clamp_nonneg(
    float global_u,
    float proc_u);

int32_t fb_mod_appshell_shutdown_topic(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 65: xpcshell, heapsnapshot, threads, spellcheck, ioutils, permissions */
int32_t fb_mod_xpcshell_is_stdin_arg(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpcshell_opt_flag(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpcshell_is_resources_leaf(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpcshell_dir_prop(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_heap_u16_eq(
    const uint16_t *a_ptr,
    const uint16_t *b_ptr,
    uint64_t len);

double fb_mod_idle_min_period_ms(
    double high_rate,
    double min_ms);

int32_t fb_mod_spell_coalesce_threshold(
    int32_t pref_val);

int32_t fb_mod_path_is_unc_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_xpcom_is_shutdown_threads(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_perm_parse_u32_u16(
    const uint16_t *ptr,
    uint64_t len,
    uint32_t *out_val);

int32_t fb_mod_perm_parse_i32_u8(
    const uint8_t *ptr,
    uint64_t len,
    int32_t *out_val);

/* Wave 66: tools/profiler (core, lul, EHABI) */
int32_t fb_mod_prof_is_about_blank(
    const uint8_t *ptr,
    uint64_t len);

uint32_t fb_mod_prof_chunk_size(
    uint64_t clamped_entries,
    uint64_t bytes_per_entry,
    uint64_t min_chunks,
    uint64_t max_chunk);

int32_t fb_mod_prof_java_category(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_prof_is_default_feature(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_elf_is_magic(
    const uint8_t *ptr,
    uint64_t len);

uint64_t fb_mod_elf_guid_copy_len(
    uint64_t guid_size,
    uint64_t desc_size);

uint64_t fb_mod_elf_hash_scan_len(
    uint64_t text_size);

uint32_t fb_mod_prof_min_u32(
    uint32_t a,
    uint32_t b);

uint64_t fb_mod_prof_max_u64(
    uint64_t a,
    uint64_t b);

uint64_t fb_mod_prof_ellipsis_len(
    uint64_t len);

int32_t fb_mod_prof_is_resolvable_scheme(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_ehabi_update_pc_range(
    uint32_t cur_start,
    uint32_t cur_end,
    uint32_t vaddr,
    uint32_t memsz,
    uint32_t *out_start,
    uint32_t *out_end);

/* Wave 67: general scan/case-fold/parse + performance, xpcom/build, storage, perm, caps */
int32_t fb_mod_find_char_u8(
    const uint8_t *ptr,
    uint64_t len,
    uint8_t needle);

int32_t fb_mod_rfind_char_u8(
    const uint8_t *ptr,
    uint64_t len,
    uint8_t needle);

int32_t fb_mod_find_char_u16(
    const uint16_t *ptr,
    uint64_t len,
    uint16_t needle);

int32_t fb_mod_rfind_char_u16(
    const uint16_t *ptr,
    uint64_t len,
    uint16_t needle);

uint64_t fb_mod_ascii_lower_inplace_cstr(
    uint8_t *ptr,
    uint64_t max_len);

int32_t fb_mod_starts_with_bytes(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *needle_ptr,
    uint64_t needle_len);

int32_t fb_mod_strstr_offset(
    const uint8_t *hay_ptr,
    uint64_t hay_len,
    const uint8_t *needle_ptr,
    uint64_t needle_len);

int32_t fb_mod_u16_eq_ascii_ci(
    const uint16_t *u16_ptr,
    uint64_t u16_len,
    const uint8_t *ascii_ptr,
    uint64_t ascii_len);

int32_t fb_mod_perm_match_type_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_storage_observe_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpcom_is_c_locale(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_oa_is_foreign_flag_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_oa_parse_port_u16(
    const uint16_t *ptr,
    uint64_t len,
    int32_t *out_port);

int32_t fb_mod_pref_parse_i32_prefix(
    const uint8_t *ptr,
    uint64_t len,
    int32_t *out_val,
    uint64_t *out_consumed);

double fb_mod_timer_clamp_delay_nonneg_ms(
    double ms);

int32_t fb_mod_prof_is_chrome_prefix(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pageload_major_ver(
    const uint8_t *ptr,
    uint64_t len,
    uint32_t *out_major);

int32_t fb_mod_prof_is_started_stopped_topic(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 68 (30 exports -> 301 fb_mod_*) */
int32_t fb_mod_rapl_channel_kind(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_rapl_is_core_prefix(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_appwin_parse_i32_u16(
    const uint16_t *ptr,
    uint64_t len,
    int32_t *out_val);

int32_t fb_mod_appwin_within_slop(
    int32_t x1,
    int32_t y1,
    int32_t x2,
    int32_t y2,
    int32_t slop);

int32_t fb_mod_xpc_is_ignored_addon_uri(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_perm_is_http_origin(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_timer_is_nonfn_js(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_timer_is_anon_prefix(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_storage_free_pages_to_shrink(
    int32_t free_list,
    int32_t chunk_size,
    int32_t page_size);

int32_t fb_mod_xpc_is_chrome_js_category(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_is_mochikit_url(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_is_omni_res_path(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_hal_is_media_wakelock_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_oa_validate_u32_range(
    int64_t val);

int32_t fb_mod_oa_fits_u32_max(
    int64_t val);

uint64_t fb_mod_io_list_chunk_len(
    uint64_t chunk_len,
    uint64_t remaining);

uint64_t fb_mod_fileloc_trunc_len(
    const uint8_t *ptr,
    uint64_t len);

int64_t fb_mod_lul_find_nul_len(
    const uint8_t *ptr,
    uint64_t max_len);

int32_t fb_mod_prof_is_star_prefix(
    const uint8_t *ptr,
    uint64_t len);

uint64_t fb_mod_skip_ascii_digits(
    const uint8_t *ptr,
    uint64_t max_len);

double fb_mod_prof_pct_f64(
    double v);

int32_t fb_mod_prof_interval_us_min1(
    double ms);

uint32_t fb_mod_prof_sleep_ms_min1(
    uint32_t us);

int32_t fb_mod_prof_clamp_args(
    int32_t num_args,
    int32_t max_args);

int32_t fb_mod_pref_starts_with_dot(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_pref_ends_with_dot(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_starts_with_u16(
    const uint16_t *hay_ptr,
    uint64_t hay_len,
    const uint16_t *ndl_ptr,
    uint64_t ndl_len);

int32_t fb_mod_auth_host_is_short_name(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_auth_is_negotiate_ci(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_task_parse_threadcount(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 69 (21 exports -> 322 fb_mod_*) */
int32_t fb_mod_sandbox_global_prop_id(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_storage_jshelper_prop(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_storage_is_win_verbatim_prefix(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_storage_is_drive_prefix(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_timer_clamp_select(
    int32_t lt_min,
    int32_t gt_max);

int32_t fb_mod_thread_is_shutdown_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_thread_name_prefix_eq(
    const uint8_t *a_ptr,
    const uint8_t *b_ptr,
    uint64_t max_len);

int32_t fb_mod_xpc_is_xray_expando_name(
    const uint8_t *ptr,
    uint64_t len);

uint8_t fb_mod_hal_max_u8(
    uint8_t a,
    uint8_t b);

uint8_t fb_mod_hal_min_u8(
    uint8_t a,
    uint8_t b);

int32_t fb_mod_hal_is_google_soc(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_lul_addr_in_range(
    uint64_t ia,
    uint64_t min_addr,
    uint64_t len);

int32_t fb_mod_lul_range_within(
    uint64_t avma,
    uint64_t len,
    uint64_t map_min,
    uint64_t map_max);

int32_t fb_mod_devtools_stream_avail(
    int32_t buf_size,
    int32_t amount_used);

int64_t fb_mod_devtools_stream_total_bytes(
    int64_t written,
    int32_t used);

int32_t fb_mod_spell_word_len_diff(
    uint64_t new_len,
    uint64_t old_len);

int32_t fb_mod_spell_adjust_sel(
    int32_t sel,
    int32_t begin,
    int32_t diff);

uint64_t fb_mod_prof_released_bytes(
    uint64_t cur,
    uint64_t destroyed,
    uint64_t added);

int32_t fb_mod_prof_over_mem_limit(
    uint64_t unreleased,
    uint64_t released,
    uint64_t max_bytes);

int32_t fb_mod_prof_alloc_matches_len(
    uint64_t alloc_size,
    uint64_t len);

int32_t fb_mod_caps_refcnt_nonneg(
    uint32_t rc);

/* Wave 70 (30 exports -> 352 fb_mod_*) */
int32_t fb_mod_strcmp_lt(
    const uint8_t *a_ptr,
    const uint8_t *b_ptr,
    uint64_t max_len);

int32_t fb_mod_appwin_is_main_window_id_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_appwin_is_browser_xhtml_uri_u16(
    const uint16_t *ptr,
    uint64_t len);

int32_t fb_mod_appwin_is_bookmarks_shown_u16(
    const uint16_t *ptr,
    uint64_t len);

int64_t fb_mod_prof_size_suffix_factor(
    const uint8_t *ptr,
    uint64_t len,
    int64_t bytes_per_entry);

int32_t fb_mod_prof_parse_decimal_i64(
    const uint8_t *ptr,
    uint64_t len,
    int64_t *out_val);

int32_t fb_mod_cstr_eq_any2(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len,
    const uint8_t *c_ptr,
    uint64_t c_len);

int32_t fb_mod_hal_is_xpcom_shutdown(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_hal_is_content_shutdown(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_spell_is_profile_topic(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_bp_is_bracket_prefix(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_bp_is_null_scheme(
    const uint8_t *ptr,
    uint64_t len);

uint64_t fb_mod_timer_round_clamp_u64(
    double ms,
    double max_val);

int32_t fb_mod_prof_is_run_script_label(
    const uint8_t *ptr,
    uint64_t len);

uint32_t fb_mod_zip_read_chunk_u32(
    uint32_t count,
    uint32_t buf_size);

int64_t fb_mod_xpc_parse_chaos_hex(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_is_explicit_prefix(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_mod_xpc_min3_i32(
    int32_t a,
    int32_t b,
    int32_t c);

int32_t fb_mod_xpc_pos_or_intmax(
    int32_t v);

int32_t fb_mod_pref_seg_boundary(
    uint64_t hay_len,
    uint64_t seg_len,
    uint8_t next_byte);

int32_t fb_mod_prof_is_nonempty_cstr(
    const uint8_t *ptr,
    uint64_t max_len);

int32_t fb_mod_perm_sep_valid(
    int32_t sep_idx,
    int32_t min_idx);

uint32_t fb_mod_zip_align_shift_off(
    uint32_t data_off,
    uint32_t count,
    uint32_t read);

int64_t fb_mod_timer_ms_to_100ns_neg(
    int64_t us);

int32_t fb_mod_timer_is_precise_wait(
    int32_t is_precise,
    int32_t has_hires);

uint64_t fb_mod_timer_select_tolerance(
    int32_t can_be_precise,
    uint64_t tol_ms);

int32_t fb_mod_hal_should_skip_shutdown(
    int32_t is_shutting_down);

int32_t fb_mod_prof_valid_entries_i64(
    int32_t ok,
    int64_t cap,
    int64_t max_val);

int32_t fb_mod_pref_is_slash_delim(
    uint8_t b);

int32_t fb_mod_xpc_chaos_is_nonzero(
    int64_t v);

/* Wave 71 (30 O(1) exports -> 382 fb_mod_*) */
int32_t fb_mod_tpool_valid_grace_timeout(uint32_t val);
int32_t fb_mod_tpool_should_notify_shorter(int32_t new_lt_old);
int32_t fb_mod_tqueue_has_pending(uint64_t next_idx, uint64_t total);
uint32_t fb_mod_tqueue_dispatch_flags(uint32_t flags, uint32_t at_end, uint32_t fallible);
int32_t fb_mod_tmgr_is_active_state(int32_t cur_state, int32_t active_state);
int32_t fb_mod_inputtm_can_enable(int32_t cur_state, int32_t disabled_state);
int32_t fb_mod_inputtm_can_flush(int32_t cur_state, int32_t enabled_state, int32_t suspend_state);
int32_t fb_mod_inputtm_next_flush_state(int32_t cur_state, int32_t enabled_state, int32_t flushing_state, int32_t suspend_state);
int32_t fb_mod_inputtm_can_suspend(int32_t cur_state, int32_t enabled_state, int32_t flushing_state);
int32_t fb_mod_inputtm_can_resume(int32_t cur_state, int32_t suspend_state);
int32_t fb_mod_absthread_usage_is_zero(uint32_t count);
int32_t fb_mod_prof_ctx_exact_cap(uint64_t len, uint64_t cap);
int32_t fb_mod_prof_ctx_has_room(uint64_t len, uint64_t cap);
int32_t fb_mod_prof_ctx_lens_match(uint64_t a, uint64_t b);
int32_t fb_mod_wjs_refcnt_nonneg(uint32_t rc);
int32_t fb_mod_wjs_refcnt_pos(uint32_t rc);
int32_t fb_mod_wjs_should_unmark_gray(uint32_t cnt, int32_t valid);
int32_t fb_mod_wjs_is_stabilized(uint32_t rc);
int32_t fb_mod_xpcscope_map_empty(uint32_t cnt);
uint32_t fb_mod_xpcccx_tearoff_err(int32_t failed, uint32_t rv, uint32_t fallback_rv);
int32_t fb_mod_sqlite_vfs_ver_ok(int32_t ver);
int32_t fb_mod_hal_sensor_in_bounds(int32_t sensor_type, int32_t num_types);
uint32_t fb_mod_fdout_status_rv(int32_t has_fd, uint32_t ok_rv, uint32_t err_rv);
int32_t fb_mod_fdout_write_ok(int64_t written);
uint32_t fb_mod_fdout_sync_rv(int32_t synced_ok, uint32_t ok_rv, uint32_t err_rv);
double fb_mod_treeowner_scale_or_one(int32_t has_win, double scale);
int32_t fb_mod_lul_unmapped_size_ok(uint64_t size);
int32_t fb_mod_lul_mapped_size_ok(uint64_t size);
int32_t fb_mod_compmgr_status_eq(int32_t cur, int32_t expected);
int32_t fb_mod_xpcwn_is_global_flag(uint32_t flags, uint32_t global_bit);

/* Wave 72 (29 O(1) exports -> 411 fb_mod_*) */
int32_t fb_mod_xpcinfo_setter_idx_ok(uint64_t idx, uint64_t cur_i);
int32_t fb_mod_xpcinfo_ptr_eq(uint64_t a, uint64_t b);
int32_t fb_mod_xpcinfo_is_readonly_ok(int32_t is_ro);
int32_t fb_mod_xpcinfo_members_nonempty(uint64_t cnt);
int32_t fb_mod_xpcinfo_is_const_flag(int32_t is_const);
int32_t fb_mod_xpcproto_ptr_eq(uint64_t a, uint64_t b);
int32_t fb_mod_xpcproto_ptr_ne(uint64_t a, uint64_t b);
int32_t fb_mod_xpcvar_state_valid(int32_t state, int32_t err_state);
int32_t fb_mod_xpcvar_type_valid(int32_t t, int32_t err_t, int32_t var_t, int32_t unk_t);
int32_t fb_mod_xpcvar_state_not_unk(int32_t state, int32_t unk_state);
int32_t fb_mod_xpcvar_is_done(int32_t state, int32_t var_state);
int32_t fb_mod_wfact_is_unwrapped(uint64_t obj, uint64_t unwrapped);
int32_t fb_mod_wfact_waiver_matches(int32_t has_waiver, int32_t allow_existing);
int32_t fb_mod_syncmod_rv_matches_module(int32_t has_mod, int32_t ok);
int32_t fb_mod_syncmod_should_report(int32_t failed, int32_t threw);
int32_t fb_mod_block_cv_no_timeout(int32_t status, int32_t no_timeout);
int32_t fb_mod_block_owner_is_null(uint64_t owner);
int32_t fb_mod_winhw_wait_ok(uint32_t res, uint32_t ok_val);
int32_t fb_mod_winhw_is_stale_cb(uint64_t cb_handle, uint64_t active_handle);
int32_t fb_mod_proftreg_is_unprofiled(int32_t cur, int32_t not_prof);
int32_t fb_mod_proftreg_has_data(uint64_t ptr);
int32_t fb_mod_profcpu_is_avg_bulk(uint32_t ctype, uint32_t expected);
int32_t fb_mod_profcpu_is_base_flag(uint32_t ctype, uint32_t base_flag);
int32_t fb_mod_timer_pick_cutoff(int32_t cand_lt_cur);
int32_t fb_mod_timer_bundle_order_ok(int32_t bundle_le_cutoff);
int32_t fb_mod_timer_has_wait(int32_t delta_pos);
int32_t fb_mod_timer_is_forever_wait(int32_t is_null);
int32_t fb_mod_spelleng_offset_oob(uint64_t off, uint64_t len);
int32_t fb_mod_thread_is_same_ptr(uint64_t a, uint64_t b);

/* Wave 73 (29 O(1) exports -> 440 fb_mod_*) */
int32_t fb_mod_asyncstmt_on_thread_ok(int32_t on_thread);
int32_t fb_mod_asyncstmt_conn_ready(int32_t ready);
int32_t fb_mod_delayrun_on_target(int32_t on_target);
int32_t fb_mod_delayrun_has_timer(int32_t has_timer);
int32_t fb_mod_mempress_not_none(int32_t cur, int32_t none_val);
int32_t fb_mod_kqueue_rv_ok(int32_t rv);
int32_t fb_mod_teq_nested_nonempty(int32_t empty);
int32_t fb_mod_teq_target_eq(uint64_t a, uint64_t b);
int32_t fb_mod_teq_is_single_nested(uint64_t len);
int32_t fb_mod_idlerun_on_target(int32_t on_target);
int32_t fb_mod_poisonmac_err_none(int32_t t, int32_t none_val);
int32_t fb_mod_latewrite_is_pos(int32_t cur);
int32_t fb_mod_latewrite_dec(int32_t cur);
int32_t fb_mod_lul_maps_empty(uint64_t count);
int32_t fb_mod_profcode_has_demangled(uint8_t first_byte);
int32_t fb_mod_profcpulin_idx_ok(uint64_t cpu_id, uint64_t len);
int32_t fb_mod_profcpulin_has_fd(int32_t fd);
uint32_t fb_mod_res_append_rv(int32_t ok, uint32_t ok_rv, uint32_t oom_rv);
uint32_t fb_mod_xpcrtsvc_bool_rv(int32_t ok, uint32_t ok_rv, uint32_t fail_rv);
int32_t fb_mod_xpcmaps_has_wrapper(uint64_t ptr);
int32_t fb_mod_xpcmaps_wrapper_valid(int32_t valid);
int32_t fb_mod_export_is_fn_tag(uint32_t tag, uint32_t fn_tag);
int32_t fb_mod_export_fn_idx_ok(uint64_t idx, uint64_t len);
uint64_t fb_mod_winid_pick_id(int32_t has_win, uint64_t win_id);
int32_t fb_mod_winid_nonempty(int32_t is_empty);
uint32_t fb_mod_sasl_wrap_rv(int32_t succeeded, uint32_t finished_rv, uint32_t orig_rv);
int32_t fb_mod_sasl_is_finished_rv(uint32_t rv, uint32_t finished_rv);
uint64_t fb_mod_sasl_msg_sub1(uint64_t msg_len);
int32_t fb_mod_heapsnap_has_parent(int32_t is_nothing);
/* Wave 74: 20 new unhooked FINAL_LIBRARY="xul" files (+30 exports) */
int32_t fb_mod_scriptcache_unexpected(int32_t want_data, uint64_t len);
int32_t fb_mod_scriptcache_needs_xdr(uint64_t size);
int32_t fb_mod_astmt_state(int32_t finalized, int32_t invalid_state, int32_t ready_state);
int32_t fb_mod_astmt_sqlite_ok(int32_t rc, int32_t ok_rc);
int32_t fb_mod_domtree_size_gt(uint64_t lhs, uint64_t rhs);
int32_t fb_mod_domtree_is_self_dom(int32_t has_dom, int32_t is_same);
int32_t fb_mod_eq_needs_pad(uint64_t dispatch_count, uint64_t queue_count);
int32_t fb_mod_tet_is_blocked(int32_t block_dispatch, uint32_t flags, uint32_t ignore_flag);
int32_t fb_mod_tet_delay_valid(uint32_t delay_ms);
int32_t fb_mod_idle_id_matches(uint64_t req_id, uint64_t grant_id);
int32_t fb_mod_idle_priority_ok(int32_t prio, int32_t fg_prio);
int32_t fb_mod_teq2_should_ensure_exec(int32_t is_paused, int32_t is_empty);
int32_t fb_mod_teq2_is_empty(uint32_t len);
int32_t fb_mod_ioi_gen_matches(uint32_t cur_gen, uint32_t thread_gen);
int32_t fb_mod_ioi_is_observed(int32_t enabled, uint32_t ops_mask, uint32_t op);
int32_t fb_mod_nsprio_readlink_ok(int32_t ret);
int32_t fb_mod_autoconf_priv(int32_t sandbox_enabled, int32_t is_priv);
int32_t fb_mod_rlbox_word_too_long(uint64_t len, uint64_t limit);
int32_t fb_mod_perfstats_bit_set(uint64_t mask, uint32_t bit_idx);
uint64_t fb_mod_perfstats_bit_mask(uint32_t bit_idx);
int32_t fb_mod_bparams_needs_grow(uint64_t cur_len, uint64_t idx);
uint32_t fb_mod_bparams_idx_sub1(int32_t one_idx);
int32_t fb_mod_proc_exit_is_ok(int32_t exit_val);
int32_t fb_mod_jssvc_has_extra_ifaces(uint64_t len);
int32_t fb_mod_xpcthrow_rv_eq(uint32_t a, uint32_t b);
int32_t fb_mod_xpcwrap_argc_is_one(uint32_t argc);
int32_t fb_mod_stopgap_has_target(int32_t is_set);
int32_t fb_mod_winenum_is_same_ptr(uint64_t a, uint64_t b);
int32_t fb_mod_winenum_has_pos(uint64_t ptr);
int32_t fb_mod_jsiter_is_done(int32_t done);
/* Wave 75: 21 new unhooked FINAL_LIBRARY="xul" files (+32 exports -> 502 total!) */
int32_t fb_mod_damm_too_big(int64_t size, int64_t max_u32);
uint32_t fb_mod_damm_trunc_u32(int64_t size);
int32_t fb_mod_lamm_has_fd(uint64_t ptr);
int32_t fb_mod_lamm_valid_fd(int32_t valid);
uint32_t fb_mod_jslu_transcode_rv(uint32_t code, uint32_t ok_code, uint32_t throw_code, uint32_t rv_ok, uint32_t rv_oom, uint32_t rv_fail);
int32_t fb_mod_jslu_size_too_big(uint64_t size, uint64_t max_u32);
int32_t fb_mod_xpcex_rv_match(uint32_t rv, uint32_t entry_rv);
int32_t fb_mod_xpcex_has_name(uint64_t ptr);
int32_t fb_mod_bparr_owner_eq(uint64_t a, uint64_t b);
int32_t fb_mod_jsid_is_class_eq(uint64_t a, uint64_t b);
int32_t fb_mod_jsid_has_arg(uint32_t argc);
int32_t fb_mod_csl_offthread_ok(int32_t pref_on, uint64_t len, uint64_t min_len);
int32_t fb_mod_csl_is_pending(int32_t state, int32_t pending);
int32_t fb_mod_xpcconv_has_slot0(int32_t slot0);
int32_t fb_mod_xpcconv_u32_add_ok(uint32_t len, uint32_t max_u32);
int32_t fb_mod_impmod_has_export(uint64_t ptr);
int32_t fb_mod_weakref_has_ref(int32_t is_set);
int32_t fb_mod_waive_is_nothing(int32_t is_nothing);
int32_t fb_mod_shxdr_valid(int32_t is_valid);
int32_t fb_mod_asp_has_stmt(int32_t is_set);
int32_t fb_mod_sp_has_stmt(int32_t is_set);
int32_t fb_mod_env_has_value(int32_t ptr_nonzero, uint8_t first_byte);
int32_t fb_mod_perm_should_strip(int32_t force_strip);
int32_t fb_mod_filtwrap_allow_native(int32_t allow);
int32_t fb_mod_cmutil_has_mgr(uint64_t ptr);
int32_t fb_mod_cmutil_has_errptr(uint64_t ptr);
int32_t fb_mod_mtiolog_is_stage(int32_t op, int32_t stage_op);
int32_t fb_mod_mtiolog_write_ok(int32_t n);
int32_t fb_mod_hstmp_allowed(int32_t opened);
int32_t fb_mod_hstmp_failed(int32_t failed);
uint64_t fb_mod_rlhost_size_add1(uint64_t len);
uint32_t fb_mod_rlhost_next_id(uint64_t cur_id);
/* Wave 76: 9 new unhooked xul files + deeper XPCConvert (+35 exports -> 537 total!) */
int32_t fb_mod_viaduct_has_result(uint64_t ptr);
int32_t fb_mod_viaduct_should_timeout(uint32_t timeout_ms);
int32_t fb_mod_viaduct_has_bytes(uint32_t n);
int32_t fb_mod_viaduct_disable_redirects(uint32_t limit);
int32_t fb_mod_viaduct_has_body(uint64_t ptr, uint64_t len);
int32_t fb_mod_viaduct_method_idx(int32_t method);
int32_t fb_mod_viaduct_is_self_assign(uint64_t a, uint64_t b);
int32_t fb_mod_viaduct_has_errptr(uint64_t ptr);
int32_t fb_mod_viaduct_has_timer(int32_t is_set);
int32_t fb_mod_viaduct_has_channel(int32_t is_set);
int32_t fb_mod_xpti_in_parent(uint32_t idx, uint32_t parent_count);
uint16_t fb_mod_xpti_sub_parent(uint32_t idx, uint32_t parent_count);
int32_t fb_mod_xpti_idx_ok(uint32_t idx, uint32_t count);
uint32_t fb_mod_xpti_select_rv(int32_t has_ptr, uint32_t ok_rv, uint32_t fail_rv);
int32_t fb_mod_xpti_is_symbol(int32_t is_sym);
int32_t fb_mod_jsinsp_unwound_ok(uint32_t cur_level, uint32_t saved_level);
int32_t fb_mod_jsinsp_same_level(uint32_t cur_level, uint32_t saved_level);
int32_t fb_mod_jsinsp_can_exit(uint32_t level);
uint32_t fb_mod_jsinsp_dec_level(uint32_t level);
int32_t fb_mod_zw_has_rem(uint32_t count);
int32_t fb_mod_zw_is_eof(uint32_t read_n, uint32_t rem);
int32_t fb_mod_zw_write_zero(uint32_t written);
int32_t fb_mod_jarph_has_handler(int32_t is_set);
int32_t fb_mod_jarph_has_mime(int32_t is_set);
int32_t fb_mod_rspellp_ok(int32_t succeeded);
int32_t fb_mod_rspellp_misspell_or_false(int32_t failed, int32_t misspelled);
int32_t fb_mod_rspellc_has_owner(int32_t is_set);
int32_t fb_mod_rspellc_set_ok(int32_t ok);
int32_t fb_mod_scinfo_has_cache(int32_t is_set);
int32_t fb_mod_scinfo_has_file(int32_t has_cache, int32_t has_file);
int32_t fb_mod_cow_can_pass(int32_t has_val, int32_t check_ok);
int32_t fb_mod_xpcconv_is_sizeis(uint32_t tag, uint32_t pstr_tag, uint32_t pwstr_tag);
int32_t fb_mod_xpcconv_len_exceeds(uint64_t len, uint64_t arrlen);
uint64_t fb_mod_xpcconv_len_max(uint64_t len, uint64_t arrlen);
int32_t fb_mod_xpcconv_is_str_err(uint64_t len, uint64_t bad_val);
/* Wave 77: 9 giant core xul files, zero moz.build edits (+38 exports -> 575 total!) */
int32_t fb_mod_stmt_sqlite_ok(int32_t rc, int32_t ok_rc);
int32_t fb_mod_stmt_has_stmt(int32_t is_set);
uint32_t fb_mod_stmt_exec_rv(int32_t rv_failed, uint32_t rv, uint32_t rv2);
int32_t fb_mod_stmt_is_single_row(uint32_t len);
int32_t fb_mod_stmt_step_kind(int32_t srv, int32_t row_rc, int32_t done_rc, int32_t busy_rc, int32_t misuse_rc);
int32_t fb_mod_stmt_is_row_or_done(int32_t srv, int32_t row_rc, int32_t done_rc);
int32_t fb_mod_stmt_state(int32_t has_stmt, int32_t executing, int32_t st_inv, int32_t st_exec, int32_t st_ready);
int32_t fb_mod_stmt_next_executing(int32_t kind, int32_t cur_exec);
int32_t fb_mod_stmt_more_results(int32_t kind);
int32_t fb_mod_swu_neg_idx(int32_t idx);
int32_t fb_mod_swu_check_prev(int32_t is_end, uint64_t idx);
int32_t fb_mod_swu_prev_end_eq(int32_t start, int32_t len, int32_t target);
int32_t fb_mod_swu_in_span(int32_t off, int32_t len);
int32_t fb_mod_swu_in_offset(int32_t target, int32_t base, int32_t len);
int32_t fb_mod_swu_word_end_eq(int32_t end_off, int32_t target);
int32_t fb_mod_swu_first_after(int32_t first_off, int32_t target);
int32_t fb_mod_swu_next_in_bounds(uint64_t idx, uint64_t len);
int32_t fb_mod_tmgr2_is_uninit(int32_t state, int32_t uninit);
int32_t fb_mod_tmgr2_needs_prio_wrap(uint8_t argc, uint32_t prio, uint32_t normal_prio);
int32_t fb_mod_tmgr2_has_timeout(uint32_t timeout);
int32_t fb_mod_tmgr2_has_main(int32_t is_set);
int32_t fb_mod_tmgr2_init_failed(int32_t failed);
int32_t fb_mod_tutil_stop_drain(int32_t rv_failed, int32_t processed);
int32_t fb_mod_tutil_timed_out(uint32_t now, uint32_t start, uint32_t timeout);
int32_t fb_mod_tutil_succeeded_and(int32_t ok, int32_t val);
int32_t fb_mod_tutil_has_thread(uint64_t ptr);
int32_t fb_mod_tutil_need_warn(int32_t rv_failed);
int32_t fb_mod_cm_null_on_ok(int32_t succeeded, int32_t has_result);
int32_t fb_mod_cm_has_factory(int32_t is_set);
uint32_t fb_mod_cm_select_rv(int32_t is_ok, uint32_t ok_rv, uint32_t fail_rv);
int32_t fb_mod_cm_is_shutting_down(int32_t shutting_down);
int32_t fb_mod_xpcwn2_count_kind(uint16_t count);
int32_t fb_mod_xpcwn2_is_first_extra(uint16_t idx);
int32_t fb_mod_xpcwn2_is_last_extra(uint16_t idx, uint16_t count);
int32_t fb_mod_pbe_is_empty(uint64_t len);
int32_t fb_mod_pbe_is_done(int32_t done);
int32_t fb_mod_timer_is_slack_or_low(int32_t is_slack, int32_t is_low);
int32_t fb_mod_thread_qos_enabled(int32_t enabled);
/* Wave 78: 8 mega core xul files, zero moz.build edits (+40 exports -> 615 total!) */
uint32_t fb_mod_prof_adj_io(uint32_t features, uint32_t all_bit, uint32_t mt_bit, uint32_t file_bit);
uint32_t fb_mod_prof_adj_tracing(uint32_t features, uint32_t trace_bit, uint32_t mem_bit, uint32_t noss_bit, uint32_t js_bit);
int32_t fb_mod_prof_should_interpose(int32_t mt, int32_t file_io, int32_t file_all);
int32_t fb_mod_prof_has_feature(uint32_t features, uint32_t bit);
uint32_t fb_mod_prof_clear_feature(uint32_t features, uint32_t bit);
uint32_t fb_mod_prof_or_feature(uint32_t features, uint32_t bit);
uint32_t fb_mod_prof_mask_features(uint32_t features, uint32_t avail);
int32_t fb_mod_conn_is_ready(int32_t ready);
int32_t fb_mod_conn_limit_neg(int32_t limit);
int32_t fb_mod_conn_mask_base_rc(int32_t srv);
int32_t fb_mod_conn_empty_ok(int32_t rc, int32_t ok_rc, int32_t stmt_null);
int32_t fb_mod_conn_no_shrink(int32_t chunk, int32_t free_pages);
int32_t fb_mod_conn_has_step_row(int32_t ok, int32_t has_res);
int32_t fb_mod_conn_exec_rv(int32_t ready, int32_t misuse_rc);
int32_t fb_mod_pref_type_eq(uint32_t a, uint32_t b);
int32_t fb_mod_pref_want_default(int32_t is_def_kind, int32_t is_locked, int32_t has_user);
int32_t fb_mod_pref_has_default(int32_t has_def);
int32_t fb_mod_pref_pick_kind(int32_t want_def, int32_t def_kind, int32_t user_kind);
int32_t fb_mod_pref_is_pref_ptr(int32_t is_ptr);
int32_t fb_mod_tc_max1(int32_t n);
int32_t fb_mod_tc_clamp_threads(int32_t n, int32_t lo, int32_t hi);
int32_t fb_mod_tc_prio_eq(uint32_t a, uint32_t b);
int32_t fb_mod_tc_big_med_minus1(int32_t big, int32_t med);
int32_t fb_mod_wnops_should_throw(int32_t failed, uint32_t rv, uint32_t no_iface);
int32_t fb_mod_wnops_is_dom_global(uint32_t flags, uint32_t bit);
int32_t fb_mod_wnops_is_helper(int32_t htype, int32_t helper_val);
uint32_t fb_mod_wnops_mask_no_enum(uint32_t flags, uint32_t enum_bit);
int32_t fb_mod_wnops_has_wrapper(uint64_t ptr);
int32_t fb_mod_wjsc_is_no_iface(uint32_t rv, uint32_t no_iface);
int32_t fb_mod_wjsc_no_fn_named(uint32_t rv, uint32_t target);
int32_t fb_mod_wjsc_should_report_exn(int32_t reportable, int32_t is_js_exn);
int32_t fb_mod_wjsc_clear_reportable(int32_t is_match, int32_t cur);
int32_t fb_mod_xpcc_should_fallback_dt(uint32_t rv, uint32_t fail_rv, int32_t has_dt);
int32_t fb_mod_xpcc_has_scope(uint64_t ptr);
int32_t fb_mod_xpcc_is_fail_rv(int32_t failed);
uint32_t fb_mod_xpcc_select_rv(int32_t ok, uint32_t ok_rv, uint32_t fail_rv);
int32_t fb_mod_plalin_retry_eintr(int32_t rv, int32_t err, int32_t eintr);
uint64_t fb_mod_plalin_usec_to_nsec(uint64_t us);
int32_t fb_mod_plalin_is_sub_sec(uint64_t us);
int32_t fb_mod_plalin_is_zero(int32_t rv);
/* Wave 79: 9 mega core xul files, zero moz.build edits (+40 exports -> 655 total!) */
int32_t fb_mod_profsig_read_kind(int64_t nread, int32_t err, int32_t eintr);
int32_t fb_mod_profsig_cmd_kind(uint8_t b, uint8_t start_c, uint8_t stop_c);
int32_t fb_mod_profsig_should_start(int32_t cmd, int32_t active);
int32_t fb_mod_profsig_should_stop(int32_t cmd, int32_t active);
int32_t fb_mod_profsig_is_one_byte(int64_t nread);
int32_t fb_mod_prof_has_counter_ptr(uint64_t ptr);
int32_t fb_mod_prof_has_filter(uint64_t ptr);
int32_t fb_mod_gss_is_complete(uint32_t maj, uint32_t complete);
int32_t fb_mod_gss_is_continue(uint32_t maj, uint32_t cont);
int32_t fb_mod_gss_has_token(uint64_t len);
uint32_t fb_mod_gss_auth_rv(uint32_t maj, uint32_t complete, uint32_t fin_rv, uint32_t ok_rv);
int32_t fb_mod_gss_is_kerberos(int32_t pkg, int32_t kerb);
int32_t fb_mod_gss_has_ctx(int32_t has_lib, int32_t ctx_valid);
int32_t fb_mod_ttq_has_samples(uint64_t count);
int32_t fb_mod_ttq_is_full(uint64_t count, uint64_t cap);
uint64_t fb_mod_ttq_next_count(uint64_t count, uint64_t cap);
int32_t fb_mod_tt_count_zero(uint64_t count);
int32_t fb_mod_tt_bound_zero(uint64_t bound);
int32_t fb_mod_bp_ports_eq(int32_t p1, int32_t p2);
int32_t fb_mod_bp_is_insuff_levels(uint32_t rv, uint32_t target);
int32_t fb_mod_bp_has_port(int32_t port);
int32_t fb_mod_bp_is_expanded_kind(int32_t kind, int32_t exp_kind);
int32_t fb_mod_bp_subdomain_loop(int32_t eq, uint64_t other_len, uint64_t our_len);
int32_t fb_mod_bak_should_cont(int32_t srv, int32_t ok, int32_t busy, int32_t locked);
int32_t fb_mod_bak_is_done(int32_t srv, int32_t done);
int32_t fb_mod_bak_time_pos(int64_t t);
int32_t fb_mod_bak_count_is_one(int32_t c);
int32_t fb_mod_bak_count_is_zero(int32_t c);
int32_t fb_mod_pm_is_unknown(uint32_t perm, uint32_t unk);
int32_t fb_mod_pm_is_closed_or_null(int32_t state, int32_t closed, int32_t has_db);
int32_t fb_mod_pm_is_v5(int32_t ver);
int32_t fb_mod_pm_is_v7_backup(int32_t ver, int32_t exists);
int32_t fb_mod_xpcrt_pos_found(int32_t pos);
int32_t fb_mod_xpcrt_is_slash(uint8_t ch);
int32_t fb_mod_xpcrt_has_last_slash(int32_t pos);
int32_t fb_mod_xpcrt_is_addon_hint(int32_t hint, int32_t addon);
int32_t fb_mod_hs_can_recurse(int32_t has_parent, uint32_t depth, uint32_t max_depth);
int32_t fb_mod_hs_is_empty(uint64_t len);
int32_t fb_mod_chr_pick_fallback(int32_t found, int32_t type_val, int32_t exact_val);
int32_t fb_mod_chr_is_zero_len(uint64_t len);
/* Wave 80: 9 core xul files, zero moz.build edits (+46 exports -> 701 total!) */
int32_t fb_mod_iou_is_not_found(uint32_t rv, uint32_t not_found_rv);
int32_t fb_mod_iou_is_not_dir(uint32_t rv, uint32_t dest_not_dir, uint32_t not_dir);
int32_t fb_mod_iou_max_bytes_zero(uint32_t max_bytes);
int32_t fb_mod_iou_reject_decrypt(int32_t has_max_bytes, uint64_t offset);
int32_t fb_mod_iou_is_append(int32_t mode, int32_t append_mode);
int32_t fb_mod_iou_write_flags(int32_t base_flags, int32_t mode_kind, int32_t flush_flag, int32_t trunc_flag, int32_t create_flag, int32_t append_flag, int32_t excl_flag, int32_t do_flush);
int32_t fb_mod_iou_is_dir_err(uint32_t rv, uint32_t is_dir_rv);
int32_t fb_mod_iou_min_magic_len(uint64_t data_len, uint64_t magic_len);
int32_t fb_mod_isc_token_eq(uint32_t tok_a, uint32_t tok_b);
int32_t fb_mod_isc_has_pending_dict(int32_t count);
int32_t fb_mod_isc_has_pending_checks(int32_t count);
int32_t fb_mod_isc_can_dec_words(int32_t num_words);
int32_t fb_mod_isc_dec_words(int32_t num_words);
int32_t fb_mod_xpcctx_should_wake(int32_t active, int32_t has_wd, int32_t hibernating);
int32_t fb_mod_xpcctx_wd_mismatch(int32_t want_wd, int32_t has_wd);
int32_t fb_mod_xpcctx_content_time(int32_t content_time, int32_t fallback);
int32_t fb_mod_xpcctx_timed_out(int64_t timediff, int64_t usecs);
int32_t fb_mod_xpcctx_is_state_cat(int32_t cat, int32_t state_cat);
int32_t fb_mod_xpcctx_activity_unchanged(int32_t active, int32_t old_val);
int32_t fb_mod_sprel_save_busy(int32_t save_complete, int32_t has_thread);
int32_t fb_mod_sprel_should_restart_save(int32_t save_complete, int32_t has_thread, int32_t has_child);
int32_t fb_mod_sprel_will_write(int32_t data_prepared, int32_t is_parent, int32_t has_child_actor);
int32_t fb_mod_sprel_range_overflow(uint64_t cur_addr, uint64_t size, uint64_t end_addr);
int32_t fb_mod_sprel_crc_mismatch(uint32_t expected_crc, uint32_t actual_crc);
int32_t fb_mod_sprel_offset_mismatch(uint64_t script_offset, uint64_t expected_offset);
int32_t fb_mod_jsml_is_failed_rv(int32_t is_failed);
int32_t fb_mod_jsml_short_read(uint64_t bytes_read, uint64_t want_len);
int32_t fb_mod_jsml_need_cache_load(int32_t has_stencil, int32_t has_cache);
int32_t fb_mod_jsml_is_not_found(uint32_t rv, uint32_t not_found_rv);
int32_t fb_mod_ovfs_bad_reserved(uint8_t actual, uint8_t expected);
int32_t fb_mod_ovfs_has_partner(uint64_t partner_ptr);
int32_t fb_mod_ovfs_is_sqlite_ok(int32_t rc, int32_t ok_code);
int32_t fb_mod_ovfs_should_encode(int32_t amt, int32_t pgsz, int32_t in_ckpt);
int32_t fb_mod_scache_mkdir_fatal(int32_t failed, uint32_t rv, uint32_t exists_rv);
int32_t fb_mod_scache_should_reset(int32_t ignore_disk, int32_t failed, uint32_t rv, uint32_t not_found_rv);
int32_t fb_mod_scache_order_eq(int32_t a, int32_t b);
int32_t fb_mod_scache_order_lt(int32_t a, int32_t b);
int32_t fb_mod_scache_skip_write(int32_t table_dirty, int32_t reg_done);
int32_t fb_mod_ssm2_is_mv2_addon(int32_t has_policy, uint32_t version);
int32_t fb_mod_ssm2_is_insuff_levels(uint32_t rv, uint32_t insuff_rv);
int32_t fb_mod_ssm2_is_system_ptr(uint64_t principal_ptr, uint64_t sys_ptr);
int32_t fb_mod_ssm2_same_uri_ptr(uint64_t src_ptr, uint64_t dst_ptr);
int32_t fb_mod_zw2_is_rdonly(int32_t io_flags, int32_t rdonly_flag);
int32_t fb_mod_zw2_missing_no_create(int32_t exists, int32_t io_flags, int32_t create_flag);
int32_t fb_mod_zw2_should_read_existing(int32_t exists, int32_t io_flags, int32_t trunc_or_wronly);
int32_t fb_mod_zw2_has_cds_offset(uint32_t cds_offset);
/* Wave 81: 9 core xul files, zero moz.build edits (+50 exports -> 751 total!) */
int32_t fb_mod_ldw_is_dwarf64_len(uint32_t init_len);
int32_t fb_mod_ldw_is_omit_enc(uint32_t enc, uint32_t omit_val);
int32_t fb_mod_ldw_is_aligned_enc(uint32_t enc, uint32_t aligned_val);
int32_t fb_mod_ldw_fmt_ok(uint32_t enc, uint32_t max_fmt);
int32_t fb_mod_ldw_rel_ok(uint32_t enc, uint32_t max_rel);
int32_t fb_mod_ldw_both_zero(uint64_t w1, uint64_t w2);
int32_t fb_mod_ldw_word2_zero(uint64_t w2);
int32_t fb_mod_ldw_tag_mismatch(int32_t t1, int32_t t2);
int32_t fb_mod_lelf_has_fd(int32_t fd);
int32_t fb_mod_lelf_has_mmap(int32_t is_set, uint64_t base_ptr);
int32_t fb_mod_lelf_open_failed(int32_t fd);
int32_t fb_mod_lelf_stat_bad(int32_t stat_rc, int64_t size);
int32_t fb_mod_lelf_is_lsb(uint8_t data_byte, uint8_t lsb_val);
int32_t fb_mod_lelf_is_msb(uint8_t data_byte, uint8_t msb_val);
int32_t fb_mod_nspr_z_not_ok(int32_t zerr, int32_t z_ok);
int32_t fb_mod_nspr_z_not_end(int32_t zerr, int32_t z_end);
int32_t fb_mod_nspr_rv_not_ok(uint32_t rv, uint32_t ok_rv);
int32_t fb_mod_nspr_not_gathering(int32_t gathering);
int32_t fb_mod_nspr_profile_too_big(uint64_t len, uint64_t max_len);
int32_t fb_mod_ppar_pid_eq(int64_t a, int64_t b);
int32_t fb_mod_ppar_pid_lt(int64_t a, int64_t b);
int32_t fb_mod_ppar_ts_pid_eq(int32_t ts_eq, int64_t pid_a, int64_t pid_b);
int32_t fb_mod_ppar_ts_pid_lt(int32_t ts_lt, int32_t ts_eq, int64_t pid_a, int64_t pid_b);
int32_t fb_mod_ppar_released_nz(uint64_t released);
uint64_t fb_mod_ppar_sub_bytes(uint64_t total, uint64_t released);
uint32_t fb_mod_nthr_features(int32_t is_main, uint32_t prio_flag, uint32_t base_flag, uint32_t shutdown_flags);
int32_t fb_mod_nthr_pool_free(int32_t has_ptr, int32_t is_free);
int32_t fb_mod_jar_remove_err(uint32_t rv, uint32_t not_empty, uint32_t fail_rv);
int32_t fb_mod_jar_short_read(uint32_t bytes_read, uint32_t len);
int32_t fb_mod_jar_is_not_found(uint32_t rv, uint32_t not_found_rv);
int32_t fb_mod_jar_within_cache(uint32_t count, uint32_t cache_size);
int32_t fb_mod_jar_has_timeout(uint32_t rel_time, uint32_t no_timeout);
int32_t fb_mod_jar_is_older(int32_t has_oldest, uint32_t cur_time, uint32_t oldest_time);
int32_t fb_mod_jarc_is_not_found(uint32_t rv, uint32_t not_found_rv);
int32_t fb_mod_jarc_skip_omt(int32_t has_precache, int32_t enable_omt);
int32_t fb_mod_jarc_has_active_pump(int32_t has_pump, int32_t is_ok);
int32_t fb_mod_jarc_has_pump(int32_t has_pump);
int32_t fb_mod_jarc_suspend_zero(uint32_t count);
int32_t fb_mod_appw_both_missing(int32_t has_pos, int32_t has_size);
int32_t fb_mod_appw_both_present(int32_t has_pos, int32_t has_size);
int32_t fb_mod_appw_no_ref(int32_t has_screen, int32_t has_rel);
int32_t fb_mod_appw_use_screen(int32_t has_arg, int32_t has_screen);
int32_t fb_mod_appw_no_coords(int32_t screen_c, int32_t win_c);
int32_t fb_mod_appw_should_center(int32_t size_changed, int32_t allow_center);
int32_t fb_mod_appw_sync_resize(int32_t visible, int32_t client_sized);
int32_t fb_mod_appw_skip_persist(int32_t is_hidden, int32_t size_mode, int32_t normal_mode);
int32_t fb_mod_cm2_need_shutdown(int32_t status, int32_t complete_val);
int32_t fb_mod_cm2_has_entry_target(int32_t has_factory, int32_t has_service);
int32_t fb_mod_cm2_is_recursive_tid(uint64_t pending_ptr, uint64_t cur_ptr);
int32_t fb_mod_cm2_has_pending_tid(uint64_t pending_ptr);
/* Wave 82: 7 mega core xul files, zero moz.build edits (+50 exports -> 801 total!) */
int32_t fb_mod_pm2_same_type(uint32_t t1, uint32_t t2);
int32_t fb_mod_pm2_check_pb_session(int32_t allow_persist, int64_t id, int64_t def_id, uint32_t perm, uint32_t unk, uint32_t expire_t, uint32_t session_t);
int32_t fb_mod_pm2_pb_not_default(int32_t succeeded, uint32_t pb_id, uint32_t def_pb_id);
int32_t fb_mod_pm2_should_notify_child(int32_t is_child, int32_t notify_op, int32_t e_notify);
int32_t fb_mod_pm2_invalid_type_idx(int32_t idx);
int32_t fb_mod_pm2_skip_perm_idx(int32_t idx, int64_t id, int64_t def_id);
int32_t fb_mod_pm2_is_default_id(int64_t id, int64_t def_id);
int32_t fb_mod_pm2_need_principal_check(int32_t compute_p, int32_t cond_ok);
int32_t fb_mod_pm2_type_idx_matches(int32_t idx, uint32_t entry_type);
int32_t fb_mod_pm2_need_origin_str(int32_t is_child, int32_t is_write_db, int32_t is_persistent);
int32_t fb_mod_conn2_not_ok(int32_t srv, int32_t ok_rc);
int32_t fb_mod_conn2_is_ok(int32_t srv, int32_t ok_rc);
int32_t fb_mod_conn2_retry_excl_sqlite(int32_t excl, int32_t srv, int32_t locked_rc, int32_t busy_rc);
int32_t fb_mod_conn2_retry_excl_rv(int32_t excl, uint32_t rv, uint32_t busy_rv, uint32_t locked_rv);
int32_t fb_mod_conn2_encrypt_no_key(int32_t must_enc, int32_t has_key);
int32_t fb_mod_conn2_want_excl(int32_t pref_on, int32_t not_excl);
int32_t fb_mod_conn2_pick_vfs(int32_t has_key, int32_t has_dir_lock);
int32_t fb_mod_conn2_empty_name(int32_t is_empty);
int32_t fb_mod_prof2_id_zero(uint64_t id);
int32_t fb_mod_prof2_id_mismatch(uint64_t id_a, uint64_t id_b);
int32_t fb_mod_prof2_has_resume_room(uint64_t count, uint64_t max_count);
uint64_t fb_mod_prof2_inc_count(uint64_t count);
int32_t fb_mod_prof2_sync_or_wasm(int32_t is_sync, int32_t is_wasm);
int32_t fb_mod_prof2_at_frame_cap(uint32_t count, uint32_t max_frames);
uint32_t fb_mod_prof2_add_count(uint32_t a, uint32_t b);
int32_t fb_mod_pbe2_pos_lt(uint64_t last_pos, uint64_t a_pos);
int32_t fb_mod_pbe2_iter_at_end(uint64_t iter_ptr, uint64_t end_ptr);
int32_t fb_mod_pbe2_has_source_interner(uint32_t source_id, int32_t has_interner);
int32_t fb_mod_pbe2_line_nz(uint32_t line);
int32_t fb_mod_pbe2_range_empty(uint64_t start, uint64_t end);
int32_t fb_mod_pbe2_sample_stale(int32_t not_empty, uint64_t sample_pos, uint64_t last_pos);
int32_t fb_mod_pbe2_is_ion_frame(int32_t frame_kind, int32_t ion_kind);
int32_t fb_mod_xpcrt2_owned_found(int32_t pos);
int32_t fb_mod_xpcrt2_owner_offset(int32_t pos, int32_t prefix_len);
int32_t fb_mod_xpcrt2_bytes_pos(uint64_t bytes);
int32_t fb_mod_xpcrt2_use_totals_path(int32_t is_totals, int32_t anonymize);
int32_t fb_mod_xpcc2_args_gt(uint64_t len, uint64_t thresh);
int32_t fb_mod_xpcc2_args_lt1(uint64_t len);
int32_t fb_mod_xpcc2_args_ge3(uint64_t len);
int32_t fb_mod_xpcc2_ctor_ready(int32_t has_xpc, int32_t has_scope, int32_t has_comp);
int32_t fb_mod_xpcc2_not_chrome(int32_t is_chrome);
int32_t fb_mod_xpcc2_no_ctorfn(int32_t has_fn);
int32_t fb_mod_xpcc2_is_obj(int32_t is_obj);
int32_t fb_mod_pref2_elem_ne(int32_t done_a, int32_t done_b, uint64_t ptr_a, uint64_t ptr_b);
int32_t fb_mod_pref2_done_ne(int32_t done_a, int32_t done_b);
int32_t fb_mod_pref2_ptr_ne(uint64_t ptr_a, uint64_t ptr_b);
int32_t fb_mod_pref2_no_table_or_prefs(int32_t has_table, int32_t has_prefs);
int32_t fb_mod_pref2_is_shutdown(int32_t is_shutdown);
int32_t fb_mod_pref2_mark_dirty(int32_t is_dirty);
int32_t fb_mod_pref2_should_schedule_save(int32_t has_file, int32_t allow_omt, int32_t pending);
/* Wave 83: 6 mega core xul files, zero moz.build edits (+50 exports -> 851 total!) */
int32_t fb_mod_lulm_is_empty_map(uint64_t min_avma, uint64_t max_avma);
int32_t fb_mod_lulm_offset_lt(uint64_t a, uint64_t b);
int32_t fb_mod_lulm_is_zero_sz(uint64_t n);
int32_t fb_mod_lulm_overlap(uint64_t prev_off, uint64_t prev_len, uint64_t here_off);
uint64_t fb_mod_lulm_trunc_len(uint64_t here_off, uint64_t prev_off);
int32_t fb_mod_lulm_len_zero(uint64_t len);
int32_t fb_mod_lulm_idx_ne(uint64_t j, uint64_t i);
int32_t fb_mod_lulm_lo_gt_hi(uint64_t lo, uint64_t hi);
int32_t fb_mod_lulm_can_split_after(uint64_t hi, uint64_t max_ptr);
uint64_t fb_mod_lulm_inc_idx(uint64_t v);
int32_t fb_mod_xpcwn3_use_proto(int32_t has_info, int32_t is_singleton);
int32_t fb_mod_xpcwn3_no_proto(int32_t has_proto);
int32_t fb_mod_xpcwn3_no_wrapper(int32_t has_wrapper);
int32_t fb_mod_xpcwn3_same_wrapper(uint64_t a, uint64_t b);
int32_t fb_mod_xpcwn3_ok_and_helper(int32_t succeeded, int32_t has_helper);
int32_t fb_mod_xpcwn3_can_defer_fin(int32_t has_native, int32_t has_rt);
int32_t fb_mod_xpcwn3_alt_ne_id(uint64_t alt_ptr, uint64_t id_ptr);
int32_t fb_mod_xpcwn3_same_jso(uint64_t jso_ptr, uint64_t flat_ptr);
int32_t fb_mod_tt2_interval_cmp(uint32_t interval);
int32_t fb_mod_tt2_past_cutoff(int32_t gt);
int32_t fb_mod_tt2_is_shutdown(int32_t is_shutdown);
int32_t fb_mod_tt2_no_target(int32_t has_target);
int32_t fb_mod_tt2_should_wake(int32_t waiting, int32_t firing_before, int32_t delay_zero);
int32_t fb_mod_tt2_is_not_low_prio(int32_t is_low);
int32_t fb_mod_tt2_on_cur_thread(int32_t succeeded, int32_t on_cur);
int32_t fb_mod_tt2_pick_fallback(int32_t fb_lt);
int32_t fb_mod_bp2_kind_mismatch(int32_t k1, int32_t k2);
int32_t fb_mod_bp2_is_system(int32_t kind, int32_t sys_kind);
int32_t fb_mod_bp2_same_ptr(uint64_t a, uint64_t b);
int32_t fb_mod_bp2_is_null_kind(int32_t kind, int32_t null_kind);
int32_t fb_mod_bp2_failed_or_empty(int32_t failed, int32_t empty);
int32_t fb_mod_za2_is_dir(int32_t is_dir);
int32_t fb_mod_za2_rv_not_ok(uint32_t rv, uint32_t ok_rv);
int32_t fb_mod_za2_count_zero(uint32_t count);
int32_t fb_mod_za2_short_write(int32_t written, int32_t count);
int32_t fb_mod_za2_has_fd(int32_t has_fd);
int32_t fb_mod_za2_should_remove(int32_t failed, int32_t has_file);
int32_t fb_mod_za2_bad_out_ptrs(int32_t has_res, int32_t has_len);
int32_t fb_mod_za2_ptr_overflow(uint64_t buf_addr, uint64_t start_addr);
int32_t fb_mod_stmt2_params_empty(uint64_t len);
int32_t fb_mod_stmt2_skip_record(int32_t is_resetting, int32_t is_err);
int32_t fb_mod_stmt2_should_record(int32_t recorded, int32_t has_conn);
int32_t fb_mod_stmt2_next_recorded(int32_t is_resetting);
int32_t fb_mod_stmt2_no_name(uint64_t name_ptr);
int32_t fb_mod_stmt2_param_idx_plus1(uint32_t idx);
int32_t fb_mod_stmt2_no_stmt(int32_t has_stmt);
int32_t fb_mod_stmt2_not_found(int32_t ind);
uint32_t fb_mod_stmt2_zero_based(int32_t ind);
int32_t fb_mod_stmt2_owner_mismatch(uint64_t owner_ptr, uint64_t self_ptr);
int32_t fb_mod_stmt2_arr_empty(uint64_t len);
/* Wave 84: 8 mega core xul files, zero moz.build edits (+50 exports -> 901 total!) */
int32_t fb_mod_wnops2_resolve_name_eq(int32_t eq);
int32_t fb_mod_wnops2_no_mutated_set(int32_t mutated);
int32_t fb_mod_wnops2_is_dom_global(uint32_t flags, uint32_t dom_flag);
int32_t fb_mod_wnops2_has_live_wrapper(int32_t has_wrapper, int32_t is_valid);
int32_t fb_mod_wnops2_no_set(int32_t has_set);
int32_t fb_mod_wnops2_proto_member(int32_t has_iface, int32_t is_local);
int32_t fb_mod_wnops2_is_resolving_wrapper(uint64_t resolving_ptr, uint64_t wrapper_ptr);
int32_t fb_mod_wjsc2_ok_and_wrapper(int32_t succeeded, int32_t has_wrapper);
int32_t fb_mod_wjsc2_skip_optional(int32_t is_opt, int32_t has_ptr);
int32_t fb_mod_wjsc2_has_error(uint64_t err_ptr);
int32_t fb_mod_wjsc2_wants_opt_argc(int32_t wants);
int32_t fb_mod_wjsc2_has_retval(int32_t has_ret);
uint8_t fb_mod_wjsc2_adj_argc(uint8_t param_count);
int32_t fb_mod_xsh_has_location_ok(int32_t succeeded, int32_t has_obj);
int32_t fb_mod_xsh_line_too_long(uint64_t linelen, uint64_t bufsize);
int32_t fb_mod_xsh_errno_not_eintr(int32_t err, int32_t eintr);
int32_t fb_mod_xsh_has_prompt_arg(uint64_t argc);
int32_t fb_mod_xsh_buflen_zero(uint32_t buflen);
int32_t fb_mod_xsh_is_newline(uint8_t ch);
uint32_t fb_mod_xsh_dec_buflen(uint32_t buflen);
int32_t fb_mod_za3_central_short(uint64_t buf_addr, uint64_t end_addr, uint64_t min_sz);
int32_t fb_mod_za3_bad_end_sig(uint32_t sig, uint32_t end_sig, uint32_t end_sig64);
int32_t fb_mod_za3_is_synthetic(int32_t is_syn);
int32_t fb_mod_za3_local_bad_offset(uint32_t len, uint32_t offset, uint32_t local_sz);
int32_t fb_mod_za3_offset_gt_len(uint32_t offset, uint32_t len);
int32_t fb_mod_za3_bad_data_range(uint32_t offset, uint32_t len, uint32_t size, uint32_t real_size, uint16_t comp, uint16_t stored);
int32_t fb_mod_za3_zero_offset(uint32_t offset);
int32_t fb_mod_za3_len_lt_size(uint32_t len, uint32_t size);
int32_t fb_mod_za3_off_gt_rem(uint32_t offset, uint32_t len, uint32_t size);
int32_t fb_mod_za3_stored_mismatch(uint16_t comp, uint16_t stored, uint32_t size, uint32_t real_size);
int32_t fb_mod_prof3_native_idx_nonneg(int32_t idx);
int32_t fb_mod_prof3_dec_native_idx(int32_t idx);
int32_t fb_mod_prof3_valid_fp_regs(uint64_t sp, uint64_t fp, uint64_t stack_end);
uint32_t fb_mod_prof3_frame_walk_rem(uint32_t max_frames, uint32_t count);
int32_t fb_mod_prof3_native_full(uint32_t count, uint32_t max_frames);
int32_t fb_mod_prof3_no_resume_info(int32_t has_ctrl, uint64_t resume_count);
int32_t fb_mod_conn3_op_is_async(int32_t op_type, int32_t async_val);
int32_t fb_mod_conn3_sync_supported(int32_t supported, int32_t sync_val, int32_t is_main);
int32_t fb_mod_conn3_is_closing(int32_t shutting_down, int32_t closed);
int32_t fb_mod_conn3_is_busy(int32_t srv, int32_t busy_rc);
int32_t fb_mod_conn3_close_ok(int32_t srv, int32_t ok_rc);
int32_t fb_mod_conn3_base_rc(int32_t srv);
int32_t fb_mod_pm3_since_in_future(int64_t since_ms, int64_t now_ms);
int32_t fb_mod_pm3_same_stripped_type(uint32_t t1, uint32_t t2);
int32_t fb_mod_pm3_mod_since_le(int64_t mod_time, int64_t entry_time);
uint64_t fb_mod_pm3_idx_inc(uint64_t idx);
uint32_t fb_mod_pref3_cb_total(uint32_t mirror_cnt, uint32_t cb_cnt);
int32_t fb_mod_pref3_is_suspect_count(uint32_t cur_cnt, uint32_t suspect_cnt);
int32_t fb_mod_pref3_has_prefs(uint64_t prefs_ptr);
int32_t fb_mod_pref3_not_shutdown(int32_t is_shutdown);

/* Milestone Wave 85: +50 O(1) helpers across 7 mega core xul files (951 fb_mod_*) */
int64_t fb_mod_prof2_safe_js_int(uint64_t val);
int32_t fb_mod_prof2_has_phys_cpus(int32_t cores);
int32_t fb_mod_prof2_has_logic_cpus(int32_t count);
int32_t fb_mod_prof2_prefix_too_long(uint64_t prefix_len, uint64_t str_len);
int32_t fb_mod_perm4_both_match(int32_t origin_eq, int32_t type_eq);
int32_t fb_mod_perm4_key_mismatch_nonempty(int32_t key_eq, int32_t key_empty);
int32_t fb_mod_perm4_is_initializing(int32_t state, int32_t init_state);
int32_t fb_mod_perm4_not_db_initialized(int32_t state, int32_t db_init_state);
int32_t fb_mod_perm4_skip_perm_line(int32_t is_empty, int32_t first_char);
int32_t fb_mod_perm4_bad_line_parts(uint64_t len);
int32_t fb_mod_stor4_ok_nonempty_path(int32_t succeeded, int32_t is_empty);
int32_t fb_mod_stor4_ok_no_ckpt(int32_t srv, int32_t sqlite_ok, int32_t no_ckpt);
int32_t fb_mod_stor4_sqlite_err(int32_t srv, int32_t sqlite_ok);
int32_t fb_mod_stor4_rm_fn_sqlite_err(int32_t srv, int32_t sqlite_ok);
int32_t fb_mod_stor4_clear_progress(int32_t has_handler, int32_t granularity);
int32_t fb_mod_stor4_low_disk_space(int64_t avail, int64_t min_bytes);
int32_t fb_mod_stor4_sqlite_ok(int32_t srv, int32_t sqlite_ok);
int32_t fb_mod_pref4_omt_uninit(int32_t val);
int32_t fb_mod_pref4_omt_enabled(int32_t val);
int32_t fb_mod_pref4_is_dirty(int32_t dirty);
int32_t fb_mod_pref4_null_file(int32_t has_file);
int32_t fb_mod_pref4_has_curr_file(int32_t has_file);
int32_t fb_mod_pref4_has_equals_curr(int32_t equals_curr);
int32_t fb_mod_pref4_no_pref_values(int32_t has_def, int32_t has_user, int32_t is_sanitized);
int32_t fb_mod_pref4_has_pref_root(int32_t not_null, int32_t first_byte);
int32_t fb_mod_pref4_empty_default_root(int32_t is_null, int32_t first_byte);
int32_t fb_mod_appwin2_resolve_h(int32_t spec_h, int32_t cur_h);
int32_t fb_mod_appwin2_resolve_w(int32_t spec_w, int32_t cur_w);
int32_t fb_mod_appwin2_is_fullscreen(int32_t mode, int32_t fs_mode);
int32_t fb_mod_appwin2_is_maximized(int32_t mode, int32_t max_mode);
int32_t fb_mod_appwin2_diff_window(int32_t same_win);
int32_t fb_mod_appwin2_stagger_x(int32_t req_x, int32_t bounced_x, int32_t offset);
int32_t fb_mod_appwin2_bounce_right(int32_t bounced_x, int32_t req_x, int32_t spec_w, int32_t x_most);
int32_t fb_mod_appwin2_bounce_left(int32_t bounced_x, int32_t req_x, int32_t screen_x);
int32_t fb_mod_appwin2_bounce_bottom(int32_t req_y, int32_t spec_h, int32_t y_most);
int32_t fb_mod_appwin2_keep_trying(int32_t bounced_x, int32_t bounced_y);
int32_t fb_mod_appwin2_size_diff_zero(int32_t size_diff);
int32_t fb_mod_appwin2_dir_multiplier(int32_t is_inner_to_outer);
int32_t fb_mod_appwin2_id_empty(int32_t is_empty);
int32_t fb_mod_appwin2_is_size_attr(int32_t is_w, int32_t is_h);
int32_t fb_mod_appwin2_persist_id_empty(int32_t is_empty);
int32_t fb_mod_xpcrt3_skip_orphan(int32_t has_tree, int32_t seen);
int32_t fb_mod_xpcrt3_has_wasm_guard(uint64_t bytes);
int32_t fb_mod_xpcrt3_has_wasm_stacks(uint64_t bytes);
int32_t fb_mod_heap2_keep_comp(int32_t has_comp, int32_t in_set);
int32_t fb_mod_heap2_has_policy(int32_t has_policy);
int32_t fb_mod_heap2_write_edge_name(int32_t want_names, int32_t has_name);
int32_t fb_mod_heap2_not_first_edge(int32_t is_first);
int32_t fb_mod_heap2_exclude_edges(int32_t policy, int32_t exclude_val);
int32_t fb_mod_heap2_resp_is_nsresult(int32_t resp_type, int32_t nsres_type);

/* Historic Milestone Wave 86: +50 O(1) helpers across 8 core xul files (1001 fb_mod_*) */
int32_t fb_mod_cm2_is_gpu(int32_t proc_type, int32_t gpu_type);
int32_t fb_mod_cm2_is_rdd(int32_t proc_type, int32_t rdd_type);
int32_t fb_mod_cm2_is_vr(int32_t proc_type, int32_t vr_type);
int32_t fb_mod_cm2_is_utility(int32_t proc_type, int32_t util_type);
int32_t fb_mod_cm2_is_gmplugin(int32_t proc_type, int32_t gmp_type);
int32_t fb_mod_cm2_is_ipdl_test(int32_t proc_type, int32_t ipdl_type);
int32_t fb_mod_cm2_factory_mismatch(int32_t has_entry, int32_t factory_eq);
int32_t fb_mod_tp2_qos_changed(int32_t thread_pri, int32_t pool_pri);
int32_t fb_mod_tp2_qos_changed_loop(int32_t thread_pri, int32_t pool_pri);
int32_t fb_mod_tp2_has_timeout_ms(int32_t timeout_ms);
uint32_t fb_mod_tp2_clamp_idle_limit(uint32_t idle_limit, uint32_t thread_limit);
uint32_t fb_mod_tp2_clamp_idle_limit_set(uint32_t idle_limit, uint32_t thread_limit);
int32_t fb_mod_tp2_is_infinite_timeout(uint32_t val);
int32_t fb_mod_thr2_no_shutdown_phase(int32_t phase, int32_t none_val);
int32_t fb_mod_thr2_wait_hang_monitor(int32_t use_mon, int32_t really_wait);
int32_t fb_mod_thr2_map_pr_priority(int32_t pri, int32_t highest, int32_t normal);
int32_t fb_mod_tt2_is_zero_count(uint64_t n);
int32_t fb_mod_tt2_timeout_after_default(int32_t is_gt);
int32_t fb_mod_tt2_can_reuse_canceled(uint64_t insert_at, int32_t prev_has_timer);
int32_t fb_mod_tt2_found_remove_slot(uint64_t idx, uint64_t no_index);
int32_t fb_mod_jarc2_is_dot_char(int32_t ch);
int32_t fb_mod_jarc2_is_no_parent_err(uint32_t status, uint32_t target);
int32_t fb_mod_jarc2_skip_ftl_not_found(int32_t is_test, uint32_t status, uint32_t not_found);
int32_t fb_mod_jarc2_skip_js_non_omni(int32_t is_test, int32_t is_omni);
int32_t fb_mod_jarc2_is_parsed_cached(uint32_t status, uint32_t cached_err);
int32_t fb_mod_jarc2_skip_css_corrupt(int32_t is_omni, uint32_t status, uint32_t corrupt_err);
int32_t fb_mod_jarc2_skip_json_not_found(int32_t is_test, uint32_t status, uint32_t not_found);
int32_t fb_mod_jarc2_skip_png_abort(int32_t is_omni, uint32_t status, uint32_t aborted);
int32_t fb_mod_jarc2_is_cache_miss(uint32_t rv, uint32_t miss_err);
int32_t fb_mod_ssm2_nested_domain_origin(int32_t depth);
int32_t fb_mod_ssm2_ignore_sandbox(int32_t ignore_sandbox, int32_t force_inherit);
int32_t fb_mod_ssm2_is_js_code_kind(int32_t kind, int32_t js_kind);
int32_t fb_mod_ssm2_neither_nested(int32_t has_a, int32_t has_b);
int32_t fb_mod_ssm2_one_nested(int32_t has_a, int32_t has_b);
int32_t fb_mod_ssm2_has_inner_win_id(uint64_t win_id);
int32_t fb_mod_ssm2_is_bad_uri(uint32_t rv, uint32_t bad_uri);
int32_t fb_mod_wn2_parent_changed(int32_t same_parent);
uint32_t fb_mod_wn2_adjust_dispatch_idx(uint32_t idx, uint32_t jscx_idx, uint32_t opt_idx);
int32_t fb_mod_wn2_is_qi_vtable(uint32_t vtable_idx);
int32_t fb_mod_wn2_len_fits_u32(uint64_t len);
int32_t fb_mod_wn2_has_param_arg(uint32_t param_idx, uint32_t argc);
int32_t fb_mod_wn2_qi_missing_args(uint32_t argc);
int32_t fb_mod_wn2_check_opt_or_short(uint32_t argc, uint32_t req_args, int32_t wants_opt);
int32_t fb_mod_wn2_missing_req_args(uint32_t argc, uint32_t req_args);
int32_t fb_mod_isc2_is_ime_insert(int32_t action, int32_t ime_action);
int32_t fb_mod_isc2_cmp_neg(int32_t cmp_res);
int32_t fb_mod_isc2_has_both_nodes(int32_t has_start, int32_t has_end);
int32_t fb_mod_isc2_anchor_to_caret(int32_t mode, int32_t yes_mode);
int32_t fb_mod_isc2_num_pending_started(int32_t old_num, int32_t new_num);
int32_t fb_mod_isc2_range_contained(int32_t cmp_start, int32_t cmp_end);

/* Wave 87: +50 O(1) helpers across 6 mega core xul files (1051 fb_mod_*) */
int32_t fb_mod_lul2_is_empty_map(uint64_t map_len);
int32_t fb_mod_lul2_bsearch_done(int64_t lo, int64_t hi);
int32_t fb_mod_lul2_bsearch_lt(uint64_t ia, uint64_t min_addr);
int32_t fb_mod_lul2_bsearch_gt(uint64_t ia, uint64_t max_addr);
int32_t fb_mod_lul2_is_zero_len(uint64_t len);
int32_t fb_mod_lul2_vals_differ(int32_t eq);
int32_t fb_mod_lul2_seg_done(int64_t lo, int64_t hi);
int32_t fb_mod_lul2_seg_lt(uint64_t addr, uint64_t mid_lo);
int32_t fb_mod_lul2_seg_gt(uint64_t addr, uint64_t mid_hi);
int32_t fb_mod_lul2_secmap_at_end(uint64_t idx, uint64_t num_maps);
int32_t fb_mod_dwf2_is_off4(uint32_t size);
int32_t fb_mod_dwf2_is_addr4(uint32_t size);
int32_t fb_mod_dwf2_expr_oob(uint64_t len, uint64_t expr_len, uint64_t bytes_left);
int32_t fb_mod_dwf2_is_cie_entry(int32_t kind, int32_t cie_kind);
int32_t fb_mod_dwf2_is_eh_term(uint64_t length, int32_t eh_frame);
int32_t fb_mod_dwf2_is_zero_id(uint64_t id);
int32_t fb_mod_dwf2_is_off4_id(uint64_t off_size);
int32_t fb_mod_dwf2_bad_cie_ver(uint32_t version);
int32_t fb_mod_dwf2_is_z_aug(int32_t ch, int32_t z_char);
int32_t fb_mod_dwf2_append_at_end(uint64_t idx, uint64_t n_ent);
int32_t fb_mod_dwf2_reg_eq(int32_t entry_reg, int32_t target_reg);
int32_t fb_mod_pbe2_is_modern_kind(int32_t kind, int32_t legacy_limit);
int32_t fb_mod_pbe2_event_too_old(double ev_time, double since_time);
int32_t fb_mod_pbe2_event_is_error(int32_t kind, int32_t err_kind);
int32_t fb_mod_pbe2_event_is_fn_enter(int32_t kind, int32_t enter_kind);
int32_t fb_mod_pbe2_shape_gap(uint32_t shape_id, uint32_t expected_id);
int32_t fb_mod_pbe2_can_write_key_ch(uint64_t idx, uint64_t max_len);
int32_t fb_mod_pbe2_has_tmpl_dyn(int32_t first_char, int32_t has_dyn);
int32_t fb_mod_pbe2_sample_too_old(double sample_time, double since_time);
int32_t fb_mod_pbe2_kind_is_run_times(int32_t kind, int32_t run_times_kind);
int32_t fb_mod_pbe2_kind_is_unresp(int32_t kind, int32_t unresp_kind);
int32_t fb_mod_xcx2_is_active(int32_t state, int32_t active_state);
int32_t fb_mod_xcx2_need_assoc_win(int32_t has_win, int32_t is_chrome);
int32_t fb_mod_xcx2_accum_timeout(int32_t is_chrome, int32_t accumulated);
int32_t fb_mod_xcx2_is_kill_script(int32_t resp, int32_t kill_val);
int32_t fb_mod_xcx2_reset_checkpoint(int32_t resp, int32_t keep_notify_val);
int32_t fb_mod_xcx2_always_continue(int32_t resp, int32_t always_val);
int32_t fb_mod_xcx2_last_instance(uint64_t remaining);
int32_t fb_mod_xcx2_is_oom(uint32_t rv, uint32_t oom_err);
int32_t fb_mod_xcx2_hang_over_limit(double hang_dur, double limit);
int32_t fb_mod_wn3_is_jscx_param(uint32_t idx, uint32_t jscx_idx);
int32_t fb_mod_wn3_missing_opt_arg(uint32_t idx, uint32_t argc);
int32_t fb_mod_wn3_has_in_arg(uint32_t idx, uint32_t argc);
int32_t fb_mod_wn3_dump_proto(uint32_t depth, int32_t has_proto);
int32_t fb_mod_wn3_dump_set(uint32_t depth, int32_t has_set);
int32_t fb_mod_wn3_is_oom(uint32_t rv, uint32_t oom_err);
int32_t fb_mod_bp2_is_expanded_inner(int32_t state, int32_t target_state);
int32_t fb_mod_bp2_attrs_differ(int32_t attrs_eq);
int32_t fb_mod_bp2_origin_eq(int32_t eq);
int32_t fb_mod_bp2_scheme_differ(int32_t eq);

/* Wave 88: +50 O(1) helpers across 6 mega core xul files (1101 fb_mod_*) */
int32_t fb_mod_lul3_split_at_lo(uint64_t seg_lo, uint64_t addr);
int32_t fb_mod_lul3_insert_before(uint64_t new_min, uint64_t cur_max);
int32_t fb_mod_lul3_has_secmaps(uint64_t n);
int32_t fb_mod_lul3_range_disjoint(uint64_t sm_min, uint64_t sm_max, uint64_t q_min, uint64_t q_max);
int32_t fb_mod_lul3_smap_bs_done(int64_t lo, int64_t hi);
int32_t fb_mod_lul3_smap_bs_lt(uint64_t ia, uint64_t min_addr);
int32_t fb_mod_lul3_smap_bs_gt(uint64_t ia, uint64_t max_addr);
int32_t fb_mod_lul3_stats_ready(uint32_t n_new);
int32_t fb_mod_lul3_valid_map_size(uint64_t sz);
int32_t fb_mod_lul3_frames_full(int32_t used, int32_t avail);
int32_t fb_mod_dwf3_is_cie_v4plus(uint32_t version);
int32_t fb_mod_dwf3_need_two_bytes(int64_t remain);
int32_t fb_mod_dwf3_nonzero_seg_size(uint32_t seg_size);
int32_t fb_mod_dwf3_is_cie_v1(uint32_t version);
int32_t fb_mod_dwf3_is_terminator(int32_t kind, int32_t term_kind);
int32_t fb_mod_dwf3_not_fde(int32_t kind, int32_t fde_kind);
int32_t fb_mod_dwf3_cie_ptr_oob(uint64_t fde_id, uint64_t buf_len);
int32_t fb_mod_dwf3_not_cie(int32_t kind, int32_t cie_kind);
int32_t fb_mod_dwf3_is_unknown_kind(int32_t kind, int32_t unk_kind);
int32_t fb_mod_dwf3_ra_in_bounds(uint64_t ra_reg, uint64_t num_regs);
int32_t fb_mod_pbe3_no_stack_yet(int32_t state, int32_t none_state);
int32_t fb_mod_pbe3_sample_old(double sample_time, double since_time);
int32_t fb_mod_pbe3_is_same_sample(int32_t kind, int32_t same_kind);
int32_t fb_mod_pbe3_diff_thread(int32_t eq);
int32_t fb_mod_pbe3_is_compact_stack(int32_t kind, int32_t cs_kind);
int32_t fb_mod_pbe3_is_marker_kind(int32_t kind, int32_t marker_kind);
int32_t fb_mod_pbe3_no_overheads_env(int32_t has_ptr, int32_t first_ch);
int32_t fb_mod_pbe3_time_in_window(double t, double since_t);
int32_t fb_mod_pbe3_is_first_time(double first_time);
int32_t fb_mod_pbe3_has_intervals(uint64_t n);
int32_t fb_mod_elf2_endian_mismatch(int32_t dbg_be, int32_t obj_be);
int32_t fb_mod_elf2_is_class32(int32_t cls, int32_t cls32);
int32_t fb_mod_elf2_is_class64(int32_t cls, int32_t cls64);
int32_t fb_mod_elf2_section_nonempty(int32_t has_sec, uint64_t sh_size);
int32_t fb_mod_elf2_seg_type_eq(uint32_t p_type, uint32_t target_type);
int32_t fb_mod_elf2_buildid_class32(int32_t cls, int32_t cls32);
int32_t fb_mod_elf2_guid_needs_dash(int32_t idx);
int32_t fb_mod_xsh2_bad_err_num(uint32_t err_num, uint32_t limit);
int32_t fb_mod_xsh2_is_shebang_hash(int32_t ch);
int32_t fb_mod_xsh2_is_eol(int32_t ch);
int32_t fb_mod_xsh2_not_flag_arg(int32_t c0, int32_t c1);
int32_t fb_mod_xsh2_skip_paired_arg(int32_t is_paired, int32_t pos, int32_t argc);
int32_t fb_mod_xsh2_arg_at_end(int32_t next_i, int32_t argc);
int32_t fb_mod_xsh2_should_process(int32_t has_file, int32_t is_interactive);
int32_t fb_mod_obfs2_is_pragma_op(int32_t op, int32_t pragma_op);
int32_t fb_mod_obfs2_is_vfsname_ok(int32_t rc, int32_t ok_val, int32_t op, int32_t vfsname_op);
int32_t fb_mod_obfs2_status_unset(int32_t st, int32_t unset_val);
int32_t fb_mod_obfs2_disk_err(int32_t disk, int32_t err_val);
int32_t fb_mod_obfs2_disk_encrypted(int32_t disk, int32_t enc_val);
int32_t fb_mod_obfs2_no_key_passthrough(int32_t key_ready, int32_t has_key);

/* ---------- GARGO Wave 1: gfx/, image/, layout/ (FINAL_LIBRARY = "xul") ---------- */

#define FB_GFX_MIME_NONE 0
#define FB_GFX_MIME_GIF  1
#define FB_GFX_MIME_PNG  2
#define FB_GFX_MIME_JPEG 3
#define FB_GFX_MIME_ART  4
#define FB_GFX_MIME_BMP  5
#define FB_GFX_MIME_ICO  6
#define FB_GFX_MIME_WEBP 7
#define FB_GFX_MIME_JXL  8

#define FB_EXIF_HAS_RES_X    1u
#define FB_EXIF_HAS_RES_Y    2u
#define FB_EXIF_HAS_PIXEL_X  4u
#define FB_EXIF_HAS_PIXEL_Y  8u
#define FB_EXIF_HAS_RES_UNIT 16u

typedef struct FbExifResult {
    uint8_t orientation;
    uint8_t res_unit;
    uint8_t has_flags;
    uint8_t pad;
    float res_x;
    float res_y;
    uint32_t pixel_x;
    uint32_t pixel_y;
} FbExifResult;

int32_t fb_gfx_image_sniff_mime(
    const uint8_t *data_ptr,
    uint64_t len);

uint8_t fb_gfx_image_decoder_type(
    const uint8_t *mime_ptr,
    uint64_t len,
    int32_t jxl_enabled);

int32_t fb_gfx_exif_parse(
    const uint8_t *data_ptr,
    uint64_t len,
    int32_t expect_exif_id,
    FbExifResult *out_ptr);

int32_t fb_gfx_stride_for_bpp_width(
    int32_t bpp,
    int32_t width);

int32_t fb_gfx_buffer_size_stride_height(
    int32_t stride,
    int32_t height,
    int32_t extra_bytes);

int32_t fb_gfx_buffer_size_dims(
    int32_t width,
    int32_t height,
    int32_t depth,
    int32_t extra_bytes);

int32_t fb_gfx_blur_radius(
    float std_x,
    float std_y,
    int32_t *out_x,
    int32_t *out_y);

float fb_gfx_blur_sigma(
    int32_t blur_radius);

int32_t fb_gfx_primaries_plausible(
    double rx,
    double ry,
    double gx,
    double gy,
    double bx,
    double by,
    double wx,
    double wy);

int32_t fb_gfx_rect_overflows(
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h);

int32_t fb_gfx_dash_match_u16(
    const uint16_t *attr_ptr,
    uint64_t attr_len,
    const uint16_t *sel_ptr,
    uint64_t sel_len,
    int32_t ignore_case);

int32_t fb_gfx_value_includes_u16(
    const uint16_t *list_ptr,
    uint64_t list_len,
    const uint16_t *val_ptr,
    uint64_t val_len,
    int32_t ignore_case);

float fb_gfx_color_component_to_float(
    uint8_t alpha);

/* ---------- GARGO Wave 2: gfx/, layout/ (13 more zero-alloc xul exports) ---------- */

int32_t fb_gfx_special_3d_colors(
    uint32_t border_color,
    uint32_t *out_dark,
    uint32_t *out_light);

int32_t fb_gfx_get_luminosity(
    uint32_t color);

int32_t fb_gfx_get_brightness(
    uint8_t r,
    uint8_t g,
    uint8_t b);

int32_t fb_gfx_rgb_to_hsv(
    uint32_t color,
    uint16_t *out_h,
    uint16_t *out_s,
    uint16_t *out_v,
    uint8_t *out_a);

uint32_t fb_gfx_hsv_to_rgb(
    uint16_t h_in,
    uint16_t sat,
    uint16_t val,
    uint8_t alpha);

int32_t fb_gfx_color_matrix_interp_identity(
    const float *to_mat,
    float amount,
    float *out_mat);

int32_t fb_gfx_compute_color_matrix(
    uint8_t matrix_type,
    const float *values_ptr,
    uint64_t values_len,
    float *out_mat);

int32_t fb_gfx_bezier_point(
    const float *pts_ptr,
    float t,
    float *out_x,
    float *out_y);

int32_t fb_gfx_bezier_diff(
    const float *pts_ptr,
    float t,
    float *out_x,
    float *out_y);

int32_t fb_gfx_bezier_diff2(
    const float *pts_ptr,
    float t,
    float *out_x,
    float *out_y);

float fb_gfx_bezier_length(
    const float *pts_ptr,
    float a,
    float b);

int32_t fb_gfx_is_valid_overflow_rect(
    int32_t w,
    int32_t h);

int32_t fb_gfx_shape_orthogonal_dist(
    int32_t is_farthest,
    int32_t center,
    int32_t pos_min,
    int32_t pos_max);

/* ---------- GARGO Wave 3: gfx/2d, gfx/layers/apz, layout/generic (13 more -> 39 total) ---------- */

float fb_gfx_quarter_ellipse_arc_len(
    float a,
    float b);

float fb_gfx_dist_to_elliptic_arc(
    float px,
    float py,
    float nx,
    float ny,
    float ox,
    float oy,
    float width,
    float height);

int32_t fb_gfx_bezier_points_for_corner(
    uint8_t corner,
    float cx,
    float cy,
    float cw,
    float ch,
    float *out_pts);

int32_t fb_gfx_sub_bezier(
    const float *pts_ptr,
    float t1,
    float t2,
    float *out_pts);

double fb_gfx_android_fling_decel(
    float dpi);

double fb_gfx_android_fling_duration_s(
    float velocity,
    double tuning_coeff,
    float inflexion,
    float friction);

float fb_gfx_android_fling_distance(
    float velocity,
    double tuning_coeff,
    float inflexion,
    float friction);

int32_t fb_gfx_apz_is_stuck_bottom(
    double translation,
    float inner_y,
    float outer_y);

int32_t fb_gfx_apz_is_stuck_top(
    double translation,
    float inner_ymost,
    float outer_ymost);

int32_t fb_gfx_apz_overscroll_side_bits(
    float ox,
    float oy);

int32_t fb_gfx_fling_same_direction(
    float v1,
    float v2);

int32_t fb_gfx_column_intrinsic_isize(
    uint32_t col_count,
    int32_t col_gap,
    int32_t col_isize);

int32_t fb_gfx_clamp_used_column_width(
    int32_t app_units_per_px,
    int32_t col_width);

/* ---------- GARGO Wave 4: gfx/2d, gfx/layers/apz, gfx/src, layout (13 more -> 52 total) ---------- */

uint32_t fb_gfx_avg_2x2_rgba(
    uint32_t a,
    uint32_t b,
    uint32_t c,
    uint32_t d);

uint32_t fb_gfx_avg_2_rgba(
    uint32_t a,
    uint32_t b);

int32_t fb_gfx_edge_pad_clamp(
    int32_t x,
    int32_t lo,
    int32_t hi);

uint32_t fb_gfx_checkerboard_severity(
    uint64_t total_pixel_ms);

float fb_gfx_fling_accelerate(
    float base,
    float supp,
    float base_mult,
    float supp_mult);

int32_t fb_gfx_drag_starts(
    int32_t is_left_btn,
    int32_t is_mouse_down);

int32_t fb_gfx_drag_ends(
    int32_t is_left_btn,
    int32_t is_mouse_up,
    int32_t is_drag_end);

int32_t fb_gfx_scroll_bezier_duration_ms(
    int32_t events_delta_ms,
    double interval_ratio,
    int32_t min_ms,
    int32_t max_ms);

int32_t fb_gfx_baseline_bstart_offset(
    int32_t is_first,
    int32_t bsize,
    int32_t margin_bstart);

int32_t fb_gfx_baseline_bend_offset(
    int32_t is_first,
    int32_t bsize,
    int32_t margin_bend);

uint64_t fb_gfx_quote_css_string_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t quote_ch);

int32_t fb_gfx_quote_css_string(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t quote_ch,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_gfx_transform2d_coord(
    float m00,
    float m11,
    float m20,
    float m21,
    int32_t *pt_x,
    int32_t *pt_y);

/* Wave 5 gfx/image/layout zero-alloc Pure-Blood replacements */
uint16_t fb_gfx_bmp_bytes_per_pixel(
    uint16_t bpp);

uint32_t fb_gfx_bmp_padding_bytes(
    uint16_t bpp,
    uint32_t width);

uint64_t fb_gfx_surface_compute_cost(
    int32_t w,
    int32_t h,
    uint32_t bytes_per_pixel);

int64_t fb_gfx_area_int_size(
    int32_t w,
    int32_t h);

float fb_gfx_exif_to_dppx(
    float resolution,
    int32_t is_dpcm);

double fb_gfx_matrix_flush_to_zero(
    double val);

double fb_gfx_matrix_safe_tangent(
    double theta);

uint32_t fb_gfx_svg_to_edge_mode(
    uint8_t svg_edge_mode);

int32_t fb_gfx_apz_clamp_scroll_duration(
    int32_t min_ms,
    int32_t max_ms,
    int32_t *out_min,
    int32_t *out_max);

double fb_gfx_apz_clamp_interval_ratio(
    int32_t ratio_pref);

float fb_gfx_android_fling_clamp_inflexion(
    float inflexion);

int32_t fb_gfx_rect_intersect(
    int32_t ax,
    int32_t ay,
    int32_t aw,
    int32_t ah,
    int32_t bx,
    int32_t by,
    int32_t bw,
    int32_t bh,
    int32_t *out_x,
    int32_t *out_y,
    int32_t *out_w,
    int32_t *out_h);

int32_t fb_gfx_rect_intersect_nonempty(
    int32_t ax,
    int32_t ay,
    int32_t aw,
    int32_t ah,
    int32_t bx,
    int32_t by,
    int32_t bw,
    int32_t bh,
    int32_t *out_x,
    int32_t *out_y,
    int32_t *out_w,
    int32_t *out_h);

int32_t fb_gfx_text_is_space_tab_break(
    uint16_t ch);

/* Wave 6 gfx/image/layout zero-alloc Pure-Blood replacements */
float fb_gfx_vec_dot_f32(
    const float *a_ptr,
    const float *b_ptr,
    uint32_t m);

float fb_gfx_vec_norm_f32(
    const float *a_ptr,
    uint32_t m);

float fb_gfx_autoscroll_accelerate(
    float curr,
    float start,
    float widget_scale,
    int32_t speed_mult);

int32_t fb_gfx_apz_redistribute_dp_excess(
    float *dp_w,
    float *dp_h,
    float sr_w,
    float sr_h);

int32_t fb_gfx_apz_expand_dp_danger_zone(
    float dp_w,
    float dp_h,
    float comp_w,
    float comp_h,
    float dz_x,
    float dz_y,
    float sx,
    float sy,
    float *out_w,
    float *out_h);

int32_t fb_gfx_apz_allows_over_one_page(
    int32_t allow_pref,
    double multiplier,
    double min_mult);

int32_t fb_gfx_blur_inflate_stddev(
    float std_dev,
    float max_std_dev);

int32_t fb_gfx_dotted_is_single_curve(
    float min_r,
    float max_r,
    float min_br,
    float max_br);

int32_t fb_gfx_dotted_rotate_ccw90(
    float x,
    float y,
    float *out_x,
    float *out_y);

float fb_gfx_dotted_square(
    float x);

int32_t fb_gfx_surface_contains_point(
    int32_t px,
    int32_t py,
    int32_t w,
    int32_t h);

uint32_t fb_gfx_ico_and_mask_row_size(
    uint32_t width);

uint32_t fb_gfx_ico_and_mask_size(
    uint32_t width,
    uint32_t height);

int32_t fb_gfx_text_is_segment_break(
    uint16_t ch);

int32_t fb_gfx_text_is_space_or_tab(
    uint16_t ch);

/* Wave 7 gfx/image/layout zero-alloc Pure-Blood replacements */
int32_t fb_gfx_font_is_valid_sfnt_version(
    uint32_t version);

int32_t fb_gfx_font_dir_entry_cmp(
    int32_t key_tag,
    int32_t entry_tag);

double fb_gfx_bmp_fixed_2_30_to_f64(
    uint32_t fixed);

float fb_gfx_bmp_fixed_16_16_to_f32(
    uint32_t fixed);

int32_t fb_gfx_bmp_cal_rgb_endpoint(
    uint32_t mx,
    uint32_t my,
    uint32_t mz,
    uint32_t mgamma,
    double *out_x,
    double *out_y,
    double *out_big_y,
    float *out_gamma);

int32_t fb_gfx_textrun_is_pua(
    uint32_t usv);

int32_t fb_gfx_grad_line_end_from_angle(
    float sx,
    float sy,
    double angle,
    float bw,
    float bh,
    float *out_x,
    float *out_y);

float fb_gfx_grad_interpolate_f32(
    float f1,
    float f2,
    float frac);

int32_t fb_gfx_grad_find_tile_start(
    int32_t dirty,
    int32_t tile_pos,
    int32_t tile_dim);

double fb_gfx_grad_linear_stop_pos(
    double sx,
    double sy,
    double ex,
    double ey,
    double px,
    double py);

int32_t fb_gfx_radial_closest_side(
    float ld,
    float rd,
    float td,
    float bd,
    int32_t is_circle,
    float *out_rx,
    float *out_ry);

int32_t fb_gfx_radial_closest_corner(
    float ld,
    float rd,
    float td,
    float bd,
    int32_t is_circle,
    float *out_rx,
    float *out_ry);

int32_t fb_gfx_radial_farthest_side(
    float ld,
    float rd,
    float td,
    float bd,
    int32_t is_circle,
    float *out_rx,
    float *out_ry);

int32_t fb_gfx_radial_farthest_corner(
    float ld,
    float rd,
    float td,
    float bd,
    int32_t is_circle,
    float *out_rx,
    float *out_ry);

int32_t fb_gfx_dashed_perfect_count_len(
    float border_r,
    float border_w,
    float dot_len,
    float dash_len,
    uint64_t *out_count,
    float *out_dash_len);

/* Wave 8 gfx/image/layout zero-alloc Pure-Blood replacements */
int32_t fb_gfx_swizzle_collapse_size(
    int32_t w,
    int32_t h,
    int32_t src_gap,
    int32_t dst_gap,
    int32_t *out_w,
    int32_t *out_h);

int32_t fb_gfx_swizzle_stride_gap(
    int32_t width,
    int32_t bpp,
    int32_t stride);

int32_t fb_gfx_border_is_zero_size(
    float w,
    float h);

uint8_t fb_gfx_border_horiz_side(
    uint8_t corner);

uint8_t fb_gfx_border_vert_side(
    uint8_t corner);

uint8_t fb_gfx_border_cw_corner(
    uint8_t side);

int32_t fb_gfx_border_is_single_side(
    uint32_t side_bits);

int32_t fb_gfx_border_is_horiz_side(
    uint8_t side);

float fb_gfx_border_length(
    uint8_t side,
    float sx,
    float sy,
    float ex,
    float ey);

int32_t fb_gfx_border_intersect_radius(
    float cx,
    float cy,
    float rw,
    float rh,
    float ix,
    float iy,
    float dx,
    float dy,
    float *out_x,
    float *out_y);

int32_t fb_gfx_border_corner_skirt_size(
    float alpha1,
    float alpha2,
    float slope_y_in,
    float slope_x_in,
    float *out_size,
    float *out_slope);

int32_t fb_gfx_border_maybe_move_midpoint(
    float p0x,
    float p0y,
    float *p1x,
    float *p1y,
    float mx,
    float my);

int32_t fb_gfx_avif_dims_valid(
    uint32_t width,
    uint32_t height);

/* Wave 9 gfx/image/layout zero-alloc Pure-Blood replacements */
int32_t fb_gfx_css_spaced_repeat_size(
    int32_t img_dim,
    int32_t avail,
    int32_t *out_repeat);

int32_t fb_gfx_css_border_spaced_repeat_size(
    int32_t img_dim,
    int32_t avail,
    int32_t *out_space);

int32_t fb_gfx_css_round_int_to_pixel(
    int32_t val,
    int32_t one_dev_px,
    int32_t round_down);

int32_t fb_gfx_css_round_float_to_pixel(
    float val,
    int32_t one_dev_px,
    int32_t round_down);

int32_t fb_gfx_css_get_dash_info(
    int32_t border_len,
    int32_t dash_len,
    int32_t one_dev_px,
    int32_t *out_num_spaces,
    int32_t *start_dash,
    int32_t *end_dash);

int32_t fb_gfx_css_compute_blur_stddev(
    int32_t blur_radius,
    int32_t app_units_per_px,
    double scale_x,
    double scale_y,
    double max_blur,
    double *out_x,
    double *out_y);

int32_t fb_gfx_css_bevel_color_idx(
    uint8_t side,
    int32_t flip);

uint16_t fb_gfx_dl_table_per_frame_key(
    uint16_t index,
    uint8_t table_type,
    uint8_t shift_bits);

int32_t fb_gfx_font_union_range(
    double x,
    double *dest_min,
    double *dest_max);

uint8_t fb_gfx_font_is_boundary_space_u8(
    uint8_t ch);

int32_t fb_gfx_font_is_invalid_ctrl_char(
    uint32_t ch);

double fb_gfx_font_round_to_multiple(
    double val,
    double fraction);

double fb_gfx_font_synth_vert_metric(
    double h_max_descent,
    double h_max_height,
    double v_max_descent,
    double v_max_height,
    double h_value);

/* Wave 10 gfx/image/layout zero-alloc Pure-Blood replacements */
int32_t fb_gfx_imap_is_space(
    uint8_t ch);

int32_t fb_gfx_imap_rect_contains(
    int32_t x,
    int32_t y,
    int32_t x1,
    int32_t y1,
    int32_t x2,
    int32_t y2);

int32_t fb_gfx_imap_circle_contains(
    int32_t x,
    int32_t y,
    int32_t cx,
    int32_t cy,
    int32_t radius);

int32_t fb_gfx_imap_poly_contains(
    const int32_t *coords_ptr,
    uint64_t len,
    int32_t wx,
    int32_t wy);

int32_t fb_gfx_imap_poly_bbox(
    const int32_t *coords_ptr,
    uint64_t len,
    int32_t *out_x1,
    int32_t *out_y1,
    int32_t *out_x2,
    int32_t *out_y2);

int32_t fb_gfx_page_row_col_from_idx(
    uint32_t idx,
    uint32_t num_cols,
    uint32_t *out_row,
    uint32_t *out_col);

float fb_gfx_page_offset_to_center(
    uint32_t pref_mode,
    int32_t content_sz,
    int32_t sheet_sz,
    float scale,
    float app_units_per_px);

int32_t fb_gfx_grid_clamp_max_bsize(
    int32_t size,
    int32_t max_size,
    int32_t unconstrained);

int32_t fb_gfx_grid_clamp_max_bsize_status(
    int32_t size,
    int32_t max_size,
    int32_t unconstrained,
    int32_t *out_incomplete);

int32_t fb_gfx_interval_overlaps(
    int32_t a_begin,
    int32_t a_end,
    int32_t b_begin,
    int32_t b_end);

int32_t fb_gfx_interval_contains(
    int32_t a_begin,
    int32_t a_end,
    int32_t b_begin,
    int32_t b_end);

uint32_t fb_gfx_image_half_scale_steps(
    int32_t orig_dim,
    int32_t target_dim,
    int32_t *out_final_dim);

/* Wave 11 gfx/image/layout zero-alloc Pure-Blood replacements */
uint16_t fb_gfx_ico_num_colors(uint16_t bpp);

uint64_t fb_gfx_ico_first_resource_offset(uint16_t num_icons);

uint32_t fb_gfx_ico_mask_row_size(int32_t width);

int32_t fb_gfx_ico_choose_desired(
    int32_t has_cur,
    uint16_t cand_bpp,
    uint16_t cur_bpp,
    int32_t cand_w,
    int32_t cand_h,
    int32_t desired_w,
    int32_t desired_h,
    int32_t best_delta,
    int32_t *out_delta);

int32_t fb_gfx_is_png_signature(const uint8_t *data, uint64_t len);

uint8_t fb_gfx_gif_header_version(const uint8_t *data, uint64_t len);

uint8_t fb_gfx_gif_normalize_disposal(uint8_t packed_field);

int32_t fb_gfx_gif_is_netscape_app_id(const uint8_t *data, uint64_t len);

uint16_t fb_gfx_gif_real_depth(uint16_t depth, uint8_t tpixel);

int32_t fb_gfx_gif_loop_count(uint16_t raw_count);

int32_t fb_gfx_png_apng_frame_delay_ms(uint16_t delay_num, uint16_t delay_den);

int32_t fb_gfx_webp_scaled_decode_size(
    int32_t full_w,
    int32_t full_h,
    int32_t target_w,
    int32_t target_h,
    float min_factor_in,
    int32_t *out_w,
    int32_t *out_h);

void fb_gfx_max_stroke_extents(
    float line_width,
    float miter_limit,
    int32_t is_square_cap,
    int32_t is_miter_join,
    float m11,
    float m12,
    float m21,
    float m22,
    float *out_dx,
    float *out_dy);

int32_t fb_gfx_snap_line_for_stroking(
    float p1x,
    float p1y,
    float p2x,
    float p2y,
    float tx,
    float ty,
    float line_width,
    float *out_p1x,
    float *out_p1y,
    float *out_p2x,
    float *out_p2y);

int32_t fb_gfx_block_available_space_shrunk(
    int32_t old_istart,
    int32_t old_isize,
    int32_t new_istart,
    int32_t new_isize);

/* Wave 12 gfx/layout zero-alloc Pure-Blood replacements */
int32_t fb_gfx_filter_ns_lround(double x);

int32_t fb_gfx_filter_format_is_a8(float r, float g, float b);

float fb_gfx_filter_clamp_std_dev(float sigma, float max_sigma);

int32_t fb_gfx_filter_clamp_non_neg(int32_t a);

float fb_gfx_filter_max_result_abs(const float *data, uint64_t len, float bias);

int32_t fb_gfx_filter_translate_double_to_shifts(
    double val,
    int32_t *out_l,
    int32_t *out_r);

float fb_gfx_filter_normalize_angle(float angle);

int32_t fb_gfx_filter_pow_cache_pre_squares(float exponent);

uint32_t fb_gfx_filter_pow_cache_index(uint16_t base_q15, int32_t pre_squares);

float fb_gfx_filter_spot_cone_angle(float val);

float fb_gfx_filter_spot_specular_focus(float val);

void fb_gfx_filter_diffuse_light_rgb(
    float nx,
    float ny,
    float nz,
    float lx,
    float ly,
    float lz,
    float diffuse_const,
    uint8_t r_in,
    uint8_t g_in,
    uint8_t b_in,
    uint8_t *out_r,
    uint8_t *out_g,
    uint8_t *out_b);

void fb_gfx_filter_kernel_unit_len(
    float in_w,
    float in_h,
    float *out_w,
    float *out_h);

int32_t fb_gfx_css_is_custom_prop_name(const uint8_t *data, uint64_t len);

int32_t fb_gfx_apz_fuzzy_equals_coord(
    float v1,
    float v2,
    float add_eps,
    float mul_eps);

/* Wave 13 gfx/image/layout zero-alloc Pure-Blood replacements */
int32_t fb_gfx_import_rule_kind_u16(const uint16_t *src, uint64_t len);

int32_t fb_gfx_import_url_step(uint64_t cur_len, uint16_t ch);

int32_t fb_gfx_media_contrast_pref(float ratio);

int32_t fb_gfx_media_color_depth(int32_t is_mono, int32_t depth);

double fb_gfx_pet_dist_from_rect(
    int32_t px,
    int32_t py,
    int32_t rx,
    int32_t ry,
    int32_t rw,
    int32_t rh);

int32_t fb_gfx_pet_should_subtract_region(
    uint32_t new_rects,
    uint64_t new_area,
    uint64_t old_area);

uint8_t fb_gfx_layer_inc_mutation_count(uint8_t count);

int32_t fb_gfx_layer_is_style_animated_counts(
    uint8_t restyle_count,
    uint8_t repaint_count,
    int32_t has_scale_anim);

int32_t fb_gfx_img_saturate_i32(int64_t val);

uint32_t fb_gfx_img_content_size_hint(int64_t val);

int32_t fb_gfx_script_latin_punct_kind(uint32_t ch);

int32_t fb_gfx_script_stack_inc(int32_t sp, int32_t count, int32_t depth);

int32_t fb_gfx_script_stack_dec(int32_t sp, int32_t count, int32_t depth);

int32_t fb_gfx_script_limit_inc(int32_t sp, int32_t depth);

int32_t fb_gfx_script_can_merge(
    int32_t script_code,
    int32_t inherited_code,
    int32_t unknown_code);

/* Wave 14 gfx/layout zero-alloc Pure-Blood replacements */
float fb_gfx_comp_wrap_tex_coord(float v);

uint64_t fb_gfx_comp_decompose_rects(
    float rx,
    float ry,
    float rw,
    float rh,
    float tx_in,
    float ty_in,
    float tw_in,
    float th_in,
    float *out_layers,
    float *out_tex);

int32_t fb_gfx_tel_is_feature_failure(
    uint8_t status,
    uint8_t unused_val,
    uint8_t avail_val,
    uint8_t force_val);

int32_t fb_gfx_tel_is_feature_success(
    uint8_t status,
    uint8_t avail_val,
    uint8_t force_val);

uint32_t fb_gfx_mathml_to_codepoint(uint16_t u0, uint16_t u1, uint64_t len);

int32_t fb_gfx_mathml_bool_prop_kind_u16(const uint16_t *src, uint64_t len);

int32_t fb_gfx_mathml_prop_kind_u16(const uint16_t *src, uint64_t len);

int32_t fb_gfx_mathml_dir_kind_u16(const uint16_t *src, uint64_t len);

int32_t fb_gfx_mathml_decode_u_escapes(
    const uint8_t *src,
    uint64_t len,
    uint16_t *out_u16,
    uint64_t out_cap,
    uint64_t *out_len);

float fb_gfx_mathml_space_em(float raw);

int32_t fb_gfx_fontloader_is_75pct_done(int64_t content_len, uint32_t bytes_read);

uint32_t fb_gfx_fontloader_retry_delay_ms(uint32_t delay_ms);

int32_t fb_gfx_fontloader_fallback_timed_out(
    uint32_t download_ms,
    uint32_t timeout_ms,
    int32_t is_loading_slowly);

int32_t fb_gfx_anim_scroll_progress(
    double offset,
    double range,
    double *out_progress);

/* Wave 15 gfx/layout zero-alloc Pure-Blood replacements */
int32_t fb_gfx_fm_round_to_twips(double x, int32_t p2a);

int32_t fb_gfx_fm_ceil_to_twips(double x, int32_t p2a);

double fb_gfx_fm_compute_max_descent(
    double underline_offset,
    double underline_size,
    double max_descent);

double fb_gfx_fm_compute_max_ascent(double max_ascent);

int32_t fb_gfx_fm_x_middle_baseline(int32_t alpha_baseline, int32_t x_height);

int32_t fb_gfx_fm_calc_normal_line_height(
    double internal_leading,
    double external_leading,
    double em_height,
    int32_t has_override,
    double factor,
    int32_t p2a);

int32_t fb_gfx_fm_trimmed_edge(
    double max_edge,
    double internal_leading,
    int32_t p2a);

int32_t fb_gfx_fm_max_height(
    double max_ascent,
    double underline_offset,
    double underline_size,
    double max_descent,
    int32_t p2a);

int32_t fb_gfx_fm_max_string_length(double max_advance);

double fb_gfx_fm_inter_script_spacing(
    double ideographic_w,
    double em_height,
    float autospace_size);

int32_t fb_gfx_svg_filter_source_kind_u16(const uint16_t *src, uint64_t len);

int32_t fb_gfx_svg_filter_prims_within_limit(uint64_t count, uint32_t limit);

float fb_gfx_svg_filter_user_to_filter(float val, double axis_scale);

int32_t fb_gfx_svg_filter_bounds_valid(double w, double h);

/* Wave 16 gfx/layout zero-alloc Pure-Blood replacements (208..222) */
int32_t fb_gfx_dc_apd_for_scale(double scale, int32_t au_per_css_px);

int32_t fb_gfx_dc_apply_full_zoom_apd(int32_t unzoomed_au, float full_zoom);

uint32_t fb_gfx_table_ensure_diff_colors(uint32_t color_a, uint32_t color_b);

int32_t fb_gfx_table_divide_bc_border(int32_t pixel_size,
                                      int32_t* out_small,
                                      int32_t* out_large);

int32_t fb_gfx_table_is_repeatable(int32_t frame_bsize, int32_t page_bsize);

int32_t fb_gfx_svg_linear_grad_ortho(double x1, double y1,
                                     double x2, double y2,
                                     double m11, double m12,
                                     double m21, double m22);

int32_t fb_gfx_svg_radial_grad_wr_radii(double r,
                                        double m11, double m12,
                                        double m21, double m22,
                                        int32_t non_axis_aligned,
                                        double* out_rx,
                                        double* out_ry);

float fb_gfx_utils_clamp_scale_factor(float val, int32_t round_down);

int32_t fb_gfx_utils_rect_exact_i32(double x, double y, double w, double h,
                                    int32_t* ox, int32_t* oy,
                                    int32_t* ow, int32_t* oh);

int32_t fb_gfx_utils_condition_rect(double* x_ptr, double* y_ptr,
                                    double* w_ptr, double* h_ptr);

int32_t fb_gfx_mathml_is_size_ok(int32_t a, int32_t b,
                                 uint32_t flags, int32_t shortfall_au);

int32_t fb_gfx_mathml_is_size_better(int32_t a, int32_t olda,
                                     int32_t b, uint32_t flags);

int32_t fb_gfx_mathml_can_mirror_scale(uint32_t ch);

int32_t fb_gfx_mathml_inter_frame_spacing(int32_t first_type,
                                          int32_t second_type);

int32_t fb_gfx_table_bc_perpendicular(int32_t side1_inline,
                                      int32_t side2_inline);

/* Wave 17 gfx/layout zero-alloc Pure-Blood replacements (223..236) */
int32_t fb_gfx_svg_geom_has_skew(double m11, double m12,
                                 double m21, double m22);

float fb_gfx_svg_geom_marker_stroke_w(float stroke_w,
                                      double m11, double m12,
                                      double m21, double m22);

int32_t fb_gfx_svg_stroke_expansion_xy(double style_exp,
                                       double m11, double m12,
                                       double m21, double m22,
                                       double* out_dx, double* out_dy);

double fb_gfx_svg_stroke_exp_factor(int32_t has_corners,
                                    int32_t affected_by_miter,
                                    int32_t is_miter_join,
                                    double miter_limit);

int32_t fb_gfx_svg_rect_contains_pt(float rx, float ry, float rw, float rh,
                                    float px, float py);

float fb_gfx_slider_thumb_ratio(float ratio_au, int32_t au_per_css_px);

int32_t fb_gfx_slider_only_sys_group(int32_t is_move_msg,
                                     int32_t dragging_thumb,
                                     int32_t in_nat_anon);

int32_t fb_gfx_splitter_resize_type(int32_t attr_idx, int32_t is_resize_after);

int32_t fb_gfx_splitter_apply_margin(int32_t w, int32_t h,
                                     int32_t unconstrained,
                                     int32_t lr, int32_t tb,
                                     int32_t* out_w, int32_t* out_h);

uint32_t fb_gfx_mathml_mo_stretch_flags(int32_t is_mutable,
                                        int32_t is_normal_style,
                                        int32_t is_large_op,
                                        int32_t is_stretchy,
                                        int32_t is_vertical);

int32_t fb_gfx_blur_min_shadow_size(float corner_w, float corner_h,
                                    int32_t blur_w, int32_t blur_h,
                                    int32_t rect_w, int32_t rect_h,
                                    int32_t* out_min_w, int32_t* out_min_h,
                                    int32_t* out_sl_t, int32_t* out_sl_r,
                                    int32_t* out_sl_b, int32_t* out_sl_l);

int32_t fb_gfx_blur_margin_ceil(float corner_w, float corner_h,
                                int32_t blur_w, int32_t blur_h,
                                int32_t* out_mw, int32_t* out_mh);

int32_t fb_gfx_blur_inset_use_dest(float clip_w, float clip_h,
                                   float inner_lr, float inner_tb);

int32_t fb_gfx_blur_inset_whitespace_wh(float inner_lr, float inner_tb,
                                        float* out_w, float* out_h);

/* Wave 18 gfx/layout zero-alloc Pure-Blood replacements (237..251) */
int32_t fb_gfx_gl_guess_divisors(int32_t yw, int32_t yh,
                                 int32_t uvw, int32_t uvh,
                                 int32_t* out_dw, int32_t* out_dh);

uint32_t fb_gfx_gl_push_unorm(uint32_t cur, float in_val, uint32_t bits);

uint32_t fb_gfx_gl_to_rgb10a2(float r, float g, float b, float a);

int32_t fb_gfx_float_clear_continues(int32_t pushed_l, int32_t split_l,
                                     int32_t pushed_r, int32_t split_r,
                                     int32_t clear_kind);

int32_t fb_gfx_float_poly_x_intercept(int32_t ay,
                                      int32_t p1x, int32_t p1y,
                                      int32_t p2x, int32_t p2y);

int32_t fb_gfx_float_ellipse_x_intercept(int32_t ay, int32_t rx, int32_t ry);

int32_t fb_gfx_float_ellipse_line_diff(int32_t box_bstart, int32_t box_bend,
                                       int32_t start_rl, int32_t start_rb,
                                       int32_t end_rl, int32_t end_rb,
                                       int32_t band_bstart, int32_t band_bend);

uint32_t fb_gfx_imgr_to_draw_flags(int32_t is_sync, int32_t is_hq,
                                   uint32_t flag_async, uint32_t flag_sync,
                                   uint32_t flag_sync_fast, uint32_t flag_hq);

int32_t fb_gfx_imgr_requires_scaling(int32_t fill_w, int32_t fill_h,
                                     int32_t unit_w, int32_t unit_h,
                                     int32_t h_not_stretch,
                                     int32_t v_not_stretch);

float fb_gfx_insp_relative_luminance(float r, float g, float b);

uint8_t fb_gfx_insp_to_servo_css_type(int32_t kind);

int32_t fb_gfx_snap_needs_target_wm(int32_t area_w, int32_t area_h,
                                    int32_t port_w, int32_t port_h);

int32_t fb_gfx_snap_inflate_intersect(int32_t tx, int32_t ty,
                                      int32_t tw, int32_t th,
                                      int32_t mt, int32_t mr,
                                      int32_t mb, int32_t ml,
                                      int32_t sx, int32_t sy,
                                      int32_t sw, int32_t sh,
                                      int32_t* ox, int32_t* oy,
                                      int32_t* ow, int32_t* oh);

int32_t fb_gfx_frameset_border_au(int32_t no_border,
                                  int32_t has_attr,
                                  int32_t has_int_attr,
                                  int32_t attr_val,
                                  int32_t parent_border_au,
                                  int32_t default_px,
                                  int32_t au_per_px);

int32_t fb_gfx_frameset_start_idx(int32_t is_vertical,
                                  int32_t is_left,
                                  int32_t num_rows,
                                  int32_t num_cols);

/* Wave 19 gfx/layout zero-alloc Pure-Blood replacements (252..266) */
int32_t fb_gfx_gl_parse_version(const uint8_t* ptr, uint64_t len,
                                uint32_t* out_major, uint32_t* out_minor);

uint32_t fb_gfx_gl_bytes_per_texel(uint32_t format, uint32_t gl_type);

int32_t fb_gfx_gl_list_has_ext(const uint8_t* exts_ptr, uint64_t exts_len,
                               const uint8_t* ext_ptr, uint64_t ext_len);

int32_t fb_gfx_gl_word_match(const uint8_t* str_ptr, uint64_t str_len,
                             const uint8_t* want_ptr, uint64_t want_len);

int32_t fb_gfx_gl_substr_match(const uint8_t* str_ptr, uint64_t str_len,
                               const uint8_t* want_ptr, uint64_t want_len);

int32_t fb_gfx_gl_offscreen_size_ok(int32_t w, int32_t h,
                                    int32_t max_rb, int32_t max_tex);

int32_t fb_gfx_gl_use_tls_current(int32_t pref_val);

int32_t fb_gfx_gl_calc_row_stride(int32_t width, int32_t pixel_size,
                                  int32_t alignment);

int32_t fb_gfx_gl_guess_alignment(int32_t width, int32_t pixel_size,
                                  int32_t row_stride);

int32_t fb_gfx_trg_update_bsizes(int32_t add, int32_t has_style_bsize,
                                 int32_t* bsize_ptr, int32_t* total_ptr,
                                 int32_t* unconstr_ptr);

int32_t fb_gfx_trg_line_in_range(int32_t line_num, int32_t row_count);

int32_t fb_gfx_brs_trim_bstart(int32_t style_trims, int32_t flag_trim,
                               int32_t is_root);

int32_t fb_gfx_brs_trim_bend(int32_t style_trims, int32_t flag_inherited);

int32_t fb_gfx_brs_float_margin_isize(int32_t computed_isize,
                                      int32_t unconstrained,
                                      int32_t with_mbp);

int32_t fb_gfx_subdoc_pointer_events(int32_t pe_none,
                                     int32_t in_obj_or_embed,
                                     int32_t is_synth_img);

/* Milestone Wave 20 gfx/image zero-alloc Pure-Blood replacements (267..281) */
int32_t fb_gfx_png_enc_is_hdr(uint32_t fmt);

int32_t fb_gfx_png_enc_has_alpha(uint32_t fmt);

int32_t fb_gfx_png_enc_is_valid(uint32_t fmt);

uint32_t fb_gfx_png_enc_bpp(uint32_t fmt);

uint32_t fb_gfx_gl_upload_data_offset(int32_t px, int32_t py,
                                      int32_t stride, int32_t bpp);

int32_t fb_gfx_gl_upload_bounds_ok(int32_t dst_w, int32_t dst_h,
                                   int32_t src_w, int32_t src_h,
                                   int32_t off_x, int32_t off_y);

int32_t fb_gfx_gl_addr_alignment(uint64_t addr);

float fb_gfx_color_tf_from_linear(int32_t tf_type,
                                  float a, float b, float g, float k,
                                  float ref_white, float linear);

float fb_gfx_color_linear_from_tf(int32_t tf_type,
                                  float a, float b, float g, float k,
                                  float ref_white, float tf);

int32_t fb_gfx_color_cie_xyz_from_xyy(float x, float y, float lum_y,
                                      float* ox, float* oy, float* oz);

int32_t fb_gfx_feat_get_value(int32_t init, int32_t rt, int32_t user,
                              int32_t env, int32_t def_s,
                              int32_t unused_s, int32_t force_s);

int32_t fb_gfx_feat_is_enabled(int32_t init, int32_t status_ok);

int32_t fb_gfx_feat_disabled_by_default(int32_t def_s, int32_t avail_s);

int32_t fb_gfx_feat_is_forced_on(int32_t user_s, int32_t force_s);

int32_t fb_gfx_feat_maybe_failed(int32_t ok);

/* Wave 21 gfx/layout zero-alloc O(1) Pure-Blood replacements (282..307) */
int32_t fb_gfx_svgt_intersect_interval(uint32_t a_start, uint32_t a_len,
                                       uint32_t b_start, uint32_t b_len,
                                       uint32_t* out_start, uint32_t* out_len);

uint8_t fb_gfx_svgt_anchor_to_phys(uint8_t anchor, int32_t is_rtl);

float fb_gfx_svgt_au_to_css_px(int32_t val_au, int32_t au_per_px);

int32_t fb_gfx_to_clip_marker(int32_t cx, int32_t cw,
                              int32_t mx, int32_t my, int32_t mw, int32_t mh,
                              int32_t* ox, int32_t* oy,
                              int32_t* ow, int32_t* oh);

int32_t fb_gfx_to_inflate_istart(int32_t istart, int32_t isize, int32_t delta,
                                 int32_t* out_start, int32_t* out_size);

int32_t fb_gfx_to_inflate_iend(int32_t isize, int32_t delta);

int32_t fb_gfx_to_is_overflow_visible(int32_t ov_val, int32_t visible_val);

uint32_t fb_gfx_tps_pack_40pct(uint32_t fore_color);

int32_t fb_gfx_tps_resolve_fore(uint32_t color, uint32_t same_sentinel,
                                uint32_t p40_sentinel);

int32_t fb_gfx_line_clear_float_edges(int32_t min_val,
                                      int32_t* out_start, int32_t* out_end);

int32_t fb_gfx_line_set_float_edges(int32_t a_start, int32_t a_end,
                                    int32_t* out_start, int32_t* out_end);

int32_t fb_gfx_prog_long_axis(int32_t base, int32_t is_progress);

int32_t fb_gfx_prog_use_native(int32_t has_native,
                               int32_t has_author_bg_border);

float fb_gfx_chk_default_size(int32_t has_native, float pref_size,
                              float default_px);

int32_t fb_gfx_chk_intrinsic_isize(int32_t has_native, int32_t default_size);

int32_t fb_gfx_touch_convert_to_ptr(int32_t is_start, int32_t is_move_or_raw,
                                    int32_t is_registered, int32_t info_convert,
                                    int32_t touch_equals);

int32_t fb_gfx_touch_single_tap_ok(int32_t has_start_ts, uint64_t num_touches,
                                   double elapsed_ms, double max_tap_ms);

uint32_t fb_gfx_glfeat_profile_ver(int32_t is_gles, uint32_t gl_ver,
                                   uint32_t gles_ver);

int32_t fb_gfx_glfeat_in_profile(uint32_t profile_ver, uint32_t cur_ver);

int32_t fb_gfx_dcg_enabled(int32_t is_gpu_or_rdd, int32_t is_nightly,
                           int32_t is_wmf_vpx, int32_t force_nightly,
                           int32_t disable_env);

int32_t fb_gfx_dcg_feature_enabled(int32_t has_info, int32_t default_val,
                                   int32_t succeeded, int32_t status,
                                   int32_t ok_status);

int32_t fb_gfx_grad_beyond_edge(double tl, double tr, double bl, double br,
                                double first_pos, double last_pos);

int32_t fb_gfx_grad_stops_all_outside(uint64_t count, double first_pos,
                                      double last_pos);

int32_t fb_gfx_grad_crosses_one(double prev_pos, double cur_pos);

int32_t fb_gfx_grad_crosses_zero(double prev_pos, double cur_pos);

int32_t fb_gfx_fb_has_attachment(int32_t has_ds_buf, int32_t has_rb);

/* Wave 22 gfx/image/layout zero-alloc O(1) Pure-Blood replacements (308..338) */
int32_t fb_gfx_ds_size_valid(int32_t orig_w, int32_t orig_h, int32_t max_dim);

uint32_t fb_gfx_ds_clear_bytes(int32_t orig_w, uint32_t start_col);

int32_t fb_gfx_ds_has_invalidation(int32_t cur_out, int32_t prev_inv);

int32_t fb_gfx_ds_invalid_y(int32_t flip_v, int32_t target_h, int32_t cur_out,
                            int32_t prev_inv);

int32_t fb_gfx_ds_out_line(int32_t flip_v, int32_t target_h, int32_t cur_out);

int32_t fb_gfx_spipe_invalid_y(int32_t flip_v, int32_t height, uint32_t row);

uint32_t fb_gfx_spipe_row_clamp(uint32_t row, int32_t height);

uint32_t fb_gfx_spipe_row_index(int32_t flip_v, int32_t height, uint32_t row);

int32_t fb_gfx_oimg_swap_dims(int32_t swaps, int32_t w, int32_t h,
                              int32_t* out_w, int32_t* out_h);

int32_t fb_gfx_oimg_rot_translate(int32_t rot_idx, int32_t w, int32_t h,
                                  int32_t* out_x, int32_t* out_y);

double fb_gfx_oimg_rot_angle_rad(int32_t rot_idx);

int32_t fb_gfx_clip_needs_redraw(int32_t draw_result, int32_t success_val,
                                 int32_t bad_image_val);

int32_t fb_gfx_clip_matches(int32_t w1, int32_t h1, int32_t w2, int32_t h2,
                            float f1, float f2, uint32_t fl1, uint32_t fl2);

uint64_t fb_gfx_afb_clamp_threshold(uint64_t threshold, uint64_t batch);

int32_t fb_gfx_afb_should_stop_reset(uint64_t pending, uint64_t size,
                                     uint64_t batch);

int32_t fb_gfx_afb_need_more_retained(uint64_t pending, uint64_t frames_len,
                                      uint64_t get_idx, uint64_t batch);

int32_t fb_gfx_afb_need_more_discarding(uint64_t disp_len, uint64_t pending,
                                        uint64_t batch);

int32_t fb_gfx_fa_next_loop_remaining(int32_t loop_rem, int32_t loop_count);

int32_t fb_gfx_fa_should_finish(uint16_t anim_mode, uint16_t loop_once_mode,
                                int32_t loop_rem);

int32_t fb_gfx_fa_can_advance_time(int32_t pref_on, int32_t cur_ge_time);

int32_t fb_gfx_bsp_reverse_order(float normal_z);

int32_t fb_gfx_bsp_classify_poly(uint64_t pos, uint64_t neg);

int32_t fb_gfx_conv_valid_resize(int32_t src_size, int32_t dst_size);

int32_t fb_gfx_conv_valid_scale_dims(int32_t has_src, int32_t has_dst,
                                     int32_t src_w, int32_t src_h,
                                     int32_t dst_w, int32_t dst_h);

int32_t fb_gfx_ssrd_zero_mem(int32_t clear_mem, uint8_t clear_val);

int32_t fb_gfx_ssrd_needs_memset(int32_t has_arr, int32_t clear_mem,
                                 uint8_t clear_val);

int32_t fb_gfx_mspace_is_default(int32_t is_invalid, int32_t is_percent);

int32_t fb_gfx_mspace_clamped_dims(int32_t width, int32_t height, int32_t depth,
                                   int32_t* out_w, int32_t* out_h);

int32_t fb_gfx_imgctl_resolve_cursor(int32_t kind, int32_t auto_kind,
                                     int32_t pointer_kind);

int32_t fb_gfx_dimg_size_matches(int32_t w1, int32_t h1, int32_t w2,
                                 int32_t h2);

int32_t fb_gfx_fimg_is_non_anim(int32_t succeeded, int32_t animated);

/* Wave 23 gfx/image/layout zero-alloc O(1) Pure-Blood replacements (339..369) */
uint32_t fb_gfx_icon_bytes_per_row(uint8_t width);

int32_t fb_gfx_icon_is_finished(int32_t write_state, int32_t finished_val);

int32_t fb_gfx_webp_valid_stride(uint32_t fmt_bpp, uint32_t width,
                                 uint32_t stride);

int32_t fb_gfx_webp_clamp_quality(int32_t parsed_ok, int32_t q,
                                  int32_t default_q);

uint32_t fb_gfx_webp_argb_to_rgba(uint32_t pixel);

uint32_t fb_gfx_webp_max_read(uint32_t used, uint32_t read_pt,
                              uint32_t req_count);

uint32_t fb_gfx_webp_notify_threshold(uint32_t req_count);

int32_t fb_gfx_yuv_paddsw(int32_t x, int32_t y);

uint32_t fb_gfx_yuv_pack_bgra(int32_t b, int32_t g, int32_t r, int32_t a);

int32_t fb_gfx_yuv_lerp_u8(int32_t a, int32_t b, int32_t frac);

uint32_t fb_gfx_skip_clamp_offset(int32_t offset, uint32_t char_count);

int32_t fb_gfx_skip_range_idx(uint64_t idx, uint32_t range_count,
                              int32_t lt_start);

int32_t fb_gfx_skip_orig_to_skipped(uint32_t offset, uint32_t end,
                                    uint32_t skipped_off, int32_t next_delta);

int32_t fb_gfx_skip_skipped_to_orig(uint32_t end, uint32_t offset,
                                    uint32_t skipped_off);

int32_t fb_gfx_skip_is_at_end(uint32_t char_count, uint32_t orig_off);

int32_t fb_gfx_glyph_is_heap_block(uint64_t bits);

uint32_t fb_gfx_glyph_block_index(uint32_t glyph_id, uint32_t block_bits);

uint32_t fb_gfx_glyph_offset(uint32_t glyph_id, uint32_t block_size);

int32_t fb_gfx_sc_in_gamut(float c0, float c1, float c2, float min_v,
                           float max_v);

float fb_gfx_sc_clamp_channel(float v, float min_v, float max_v);

int32_t fb_gfx_sc_maybe_transparent(int32_t is_abs, float alpha);

int32_t fb_gfx_snap_has_snapping(int32_t sx, int32_t sy, int32_t none_val);

int32_t fb_gfx_snap_target_active(int32_t has_x, int32_t sx, int32_t has_y,
                                  int32_t sy, int32_t none_val);

int32_t fb_gfx_snap_axes_flags(int32_t axis_idx, int32_t is_vertical);

int32_t fb_gfx_snap_nearest(int32_t dest, int32_t start, int32_t end,
                            int32_t port_size, int32_t tol);

int32_t fb_gfx_dlcs_both_null(int32_t has_content, int32_t has_cb);

int32_t fb_gfx_dlcs_can_intersect_inplace(int32_t has_mod, int32_t same_asr,
                                          int32_t is_dp);

int32_t fb_gfx_glsb_should_reuse(int32_t not_empty, uint64_t pool_limit,
                                 uint64_t pool_size);

int32_t fb_gfx_glsb_can_store_recycled(uint64_t pool_limit, int32_t has_factory,
                                       int32_t same_gl);

int32_t fb_gfx_vsync_should_replace(int32_t has_ret, int32_t new_lt_cur);

int32_t fb_gfx_vsync_status_mismatch(int32_t is_enabled, int32_t want_enabled);

/* Wave 24 gfx/image/layout zero-alloc O(1) Pure-Blood replacements (370..401) */
uint8_t fb_gfx_fps_erode(uint8_t a, uint8_t b);

uint8_t fb_gfx_fps_dilate(uint8_t a, uint8_t b);

uint8_t fb_gfx_fps_opacity_mul(uint8_t src, uint8_t alpha);

int32_t fb_gfx_sfnt_table_in_bounds(uint32_t data_len, uint32_t offset,
                                    uint32_t length);

int32_t fb_gfx_sfnt_ttc_fits(uint32_t data_len, uint64_t hdr_sz,
                             uint32_t num_fonts);

int32_t fb_gfx_sfnt_offset_table_fits(uint32_t rem_len, uint64_t hdr_sz,
                                      uint16_t num_tables, uint64_t entry_sz);

int32_t fb_gfx_math_is_percent_const(int32_t c, int32_t c0, int32_t c1,
                                     int32_t c2);

int32_t fb_gfx_math_variant_dir(int32_t is_vert, int32_t is_rtl);

int32_t fb_gfx_math_part_count_ok(uint32_t ret_count, uint32_t max_parts,
                                  uint32_t count);

uint8_t fb_gfx_math_next_state_ext(uint8_t state);

int32_t fb_gfx_pat_is_gradient(int32_t pat_type, int32_t lin, int32_t rad,
                               int32_t con);

int32_t fb_gfx_pat_stops_need_update(int32_t has_list, int32_t has_stops,
                                     int32_t same_backend);

int32_t fb_gfx_pat_is_opaque_surface(int32_t is_surface, int32_t is_bgrx);

int32_t fb_gfx_align_space_to_fill(int32_t cb_size, int32_t size,
                                   int32_t margin);

int32_t fb_gfx_align_abspos_normal(int32_t has_replaced, int32_t start_val,
                                   int32_t stretch_val);

int32_t fb_gfx_align_lr_to_logical(int32_t is_left, int32_t is_ltr,
                                   int32_t start_val, int32_t end_val);

int32_t fb_gfx_align_auto_margin(int32_t space, int32_t has_start,
                                 int32_t has_end, int32_t is_same_side,
                                 int32_t start_val, int32_t end_val,
                                 int32_t center_val);

uint32_t fb_gfx_tcol_extract_type(uint64_t state_bits, uint64_t mask,
                                  uint32_t shift);

int32_t fb_gfx_tcol_bc_recalc_needed(int32_t has_old, int32_t is_bc,
                                     int32_t needed);

int32_t fb_gfx_dt_border_box_bsize(int32_t content_bsize, int32_t bp_bsize);

int32_t fb_gfx_dt_center_offset(int32_t content_bsize, int32_t child_bsize);

uint64_t fb_gfx_quote_auto_index(int32_t depth, int32_t is_open);

int32_t fb_gfx_quote_clamp_depth(int32_t depth, uint64_t len);

int32_t fb_gfx_quote_should_update_text(int32_t new_depth, int32_t old_depth,
                                        int32_t has_text, int32_t is_real);

int32_t fb_gfx_jpeg_high_quality(int32_t quality);

int32_t fb_gfx_jpeg_needs_row_buf(uint32_t fmt, uint32_t rgba_fmt,
                                  uint32_t argb_fmt);

int32_t fb_gfx_img_exceeds_max(uint64_t len, uint64_t max_len);

int32_t fb_gfx_img_valid_anim_mode(uint16_t mode, uint16_t normal,
                                   uint16_t dont, uint16_t loop_once);

int32_t fb_gfx_img_eval_anim_action(int32_t is_anim, int32_t should_anim);

int32_t fb_gfx_mask_resolve_type(int32_t mode_is_match, int32_t mode_is_lum,
                                 int32_t style_type, int32_t lum_val,
                                 int32_t alpha_val);

int32_t fb_gfx_mask_is_linear_interp(int32_t interp, int32_t linear_val);

int32_t fb_gfx_sb_should_skip_event(int32_t eff_vis, int32_t disp_on_move);

/* Wave 25 gfx/image/layout zero-alloc O(1) Pure-Blood replacements (402..431) */
double fb_gfx_msd_clamp_vel(double vel, double init_pos, double dest,
                            double spring_k);

int32_t fb_gfx_msd_past_max_delta(double delta_ms, double max_ms);

int32_t fb_gfx_msd_should_slowdown(int32_t has_prev, double delta_ms,
                                   double min_ms, double prev_ms,
                                   double min_ratio);

int32_t fb_gfx_msd_should_simulate(int32_t has_last, int32_t a_gt_last);

int32_t fb_gfx_msd_is_finished(int32_t fx, int32_t fy);

int32_t fb_gfx_clipp_fill_rule(int32_t is_nonzero, int32_t winding,
                               int32_t even_odd);

float fb_gfx_clipp_px_ratio(int32_t au_css, int32_t au_dev);

int32_t fb_gfx_mcrop_fits(int32_t str_w, int32_t max_w);

int32_t fb_gfx_mcrop_ellipsis_only(int32_t ellipsis_w, int32_t max_w);

int32_t fb_gfx_mcrop_overflows(int32_t total_w, int32_t char_w, int32_t max_w);

int32_t fb_gfx_ffu_need_restyle(int32_t has_fm, int32_t uses_root,
                                int32_t is_root);

int32_t fb_gfx_ffu_recurse_kids(int32_t already_sched, int32_t uses_metrics);

int32_t fb_gfx_ffu_check_parent_fm(int32_t depends_inh, int32_t has_self_fm);

int32_t fb_gfx_mtok_is_single_char(int32_t len, int32_t is_high_surrogate);

int32_t fb_gfx_mtok_is_italic_mi(int32_t is_none, int32_t is_italic_style,
                                 int32_t is_single_mi, int32_t is_italic_var);

int32_t fb_gfx_mtok_child_dy(int32_t child_h, int32_t parent_ascent,
                             int32_t child_ascent, int32_t margin_top);

int32_t fb_gfx_mtok_token_height(int32_t bm_asc, int32_t fm_asc, int32_t bm_desc,
                                 int32_t fm_desc, int32_t* out_asc,
                                 int32_t* out_h);

int32_t fb_gfx_sbbtn_direction(int32_t idx);

int32_t fb_gfx_sbbtn_should_repeat(int32_t action);

int32_t fb_gfx_sbbtn_skip_prevented(int32_t is_anon, int32_t is_consumed);

int32_t fb_gfx_draw_emulate_source(int32_t is_op_source, double opacity);

int32_t fb_gfx_draw_is_repeating(int32_t ext_mode, int32_t rep, int32_t rep_x,
                                 int32_t rep_y);

int32_t fb_gfx_draw_need_surface(int32_t is_rep, double opacity,
                                 int32_t is_op_over, int32_t has_surf);

int32_t fb_gfx_iops_len_valid(int32_t succeeded, uint64_t len);

int32_t fb_gfx_iops_decode_ok(int32_t done, int32_t has_err);

uint32_t fb_gfx_dp_clamp_cores(int32_t n_procs);

int32_t fb_gfx_dp_is_render_blocking(int32_t is_low);

int32_t fb_gfx_ph_can_continue_run(int32_t has_oof, int32_t oof_can_cont);

int32_t fb_gfx_dto_shift_coord(int32_t a, int32_t b);

float fb_gfx_dto_neg_origin(int32_t v);

/* Wave 26 gfx/image/layout zero-alloc O(1) Pure-Blood replacements (432..461) */
int32_t fb_gfx_svgm_skip_paint(int32_t in_use, int32_t valid_dims,
                               int32_t vb_empty, int32_t vb_finite);

int32_t fb_gfx_svgv_non_positive(float w, float h);

float fb_gfx_svgv_clamp_nonneg(float v);

int32_t fb_gfx_svgv_need_transform_flag(int32_t has_tm, int32_t xy_pct,
                                        int32_t wh_pct, int32_t has_vb);

int32_t fb_gfx_svgv_clear_coord_ctx(int32_t has_vb, int32_t wh_pct);

int32_t fb_gfx_mframe_rule_invalid(int32_t thickness, int32_t x_height);

int32_t fb_gfx_mframe_axis_height(int32_t ascent, int32_t descent);

int32_t fb_gfx_mframe_radical_gap(int32_t rule_t, int32_t is_display,
                                  int32_t x_height);

int32_t fb_gfx_mframe_extra_ascender(int32_t em);

int32_t fb_gfx_gcl_pseudo_cmp_type(int32_t is_marker, int32_t is_before,
                                   int32_t is_after);

int32_t fb_gfx_gcl_same_content_after(int32_t p1, int32_t p2);

uint32_t fb_gfx_gcl_bsearch_mid(uint32_t first, uint32_t last);

int32_t fb_gfx_gcl_should_map_node(int32_t is_first, int32_t prev_diff);

int32_t fb_gfx_spd_is_valid_generic(int32_t is_serif, int32_t is_sans);

int32_t fb_gfx_spd_should_copy_var_size(int32_t is_var, int32_t is_mono);

int32_t fb_gfx_spd_override_size(int32_t size);

int32_t fb_gfx_sanim_eq_null(int32_t has_a, int32_t has_b);

double fb_gfx_sanim_clamp_dist(double dist);

int32_t fb_gfx_sanim_any_null(int32_t has_a, int32_t has_b);

uint32_t fb_gfx_ppt_start_delay(int32_t use_delay, uint32_t base_delay,
                                uint32_t firing_count);

int32_t fb_gfx_ppt_watchdog_exceeded(uint32_t count, uint32_t max_count);

int32_t fb_gfx_ppt_should_dispatch(int32_t done_preprint,
                                   int32_t waiting_remote);

uint64_t fb_gfx_sbuf_cap_remaining(uint64_t rem, uint64_t req);

int32_t fb_gfx_sbuf_compact_noop(uint64_t n_chunks, uint64_t first_len,
                                 uint64_t first_cap);

int32_t fb_gfx_sbuf_last_chunk_action(uint64_t last_len, uint64_t last_cap);

uint64_t fb_gfx_sbuf_next_read_len(uint64_t avail, uint64_t rem,
                                   uint64_t size_max);

int32_t fb_gfx_fcache_should_flush(int32_t idx, int32_t max_entries,
                                   int32_t pending);

int32_t fb_gfx_fcache_flush_count(int32_t req_count, int32_t len);

int32_t fb_gfx_fcache_fp_window_hit(int64_t now_t, int64_t window_ns,
                                    int64_t entry_t);

int32_t fb_gfx_svgsw_should_reflow_text(int32_t is_container, int32_t is_fo,
                                        int32_t is_svg);

/* Wave 27 gfx/image/layout zero-alloc O(1) Pure-Blood replacements (462..501) */
int32_t fb_gfx_svq_max_offset(int32_t max_vel, float sens);

int32_t fb_gfx_svq_sample_action(uint32_t dur_ms, uint32_t rel_ms);

int32_t fb_gfx_svq_expired(uint32_t time_delta, uint32_t rel_ms);

int32_t fb_gfx_svq_vel_component(int32_t acc, uint32_t dur_ms);

double fb_gfx_apm_lerp(double v1, double v2, double blend);

double fb_gfx_apm_rk4_deriv(double a, double b, double c, double d);

double fb_gfx_apm_step_advance(double cur, double rate, double dt);

int32_t fb_gfx_apm_progress_should_step(double progress);

int32_t fb_gfx_scs_use_array(int32_t span, int32_t base, int32_t size);

int32_t fb_gfx_scs_span_to_idx(int32_t span, int32_t base);

int32_t fb_gfx_scs_idx_to_span(int32_t idx, int32_t base);

double fb_gfx_svs_clamp_delay_ms(double delay_ms);

int32_t fb_gfx_svs_need_clamp_delay(double delay_ms);

int32_t fb_gfx_svs_should_toggle(int32_t enabled, int32_t want_enable);

int32_t fb_gfx_dicc_eq_null(int32_t same_ptr, int32_t has_a, int32_t has_b);

int32_t fb_gfx_dicc_should_hash_rect(int32_t has_clip, int32_t is_empty);

int32_t fb_gfx_dicc_has_rounded(uint32_t count, int32_t has_parent);

int32_t fb_gfx_svgu_dim_invalidate(int32_t attr_used, int32_t had_valid,
                                   int32_t has_valid);

int32_t fb_gfx_svgu_need_coord_transform(int32_t coord_chg, int32_t tm_chg,
                                         int32_t x_pct, int32_t y_pct);

int32_t fb_gfx_svgu_pos_changed(int32_t same_x, int32_t same_y);

int32_t fb_gfx_svgic_has_any_paint(int32_t fill, int32_t stroke, int32_t fo,
                                   int32_t so);

int32_t fb_gfx_svgic_skip_raster(int32_t is_vector, int32_t has_ctx);

int32_t fb_gfx_svgic_has_ctx_bit(uint32_t bits, uint32_t mask, int32_t kind_ok);

int32_t fb_gfx_ick_fields_eq(uint64_t ctrl_a, uint64_t ctrl_b, int32_t cors_a,
                             int32_t cors_b, int32_t app_a, int32_t app_b);

int32_t fb_gfx_ick_uri_match(int32_t ok, int32_t eq);

int32_t fb_gfx_fdi_notif_action(int32_t type_id, int32_t load_c,
                                int32_t frame_u, int32_t frame_c,
                                int32_t decode_c);

int32_t fb_gfx_fdi_has_explicit_size(int32_t w, int32_t h);

int32_t fb_gfx_shpart_is_token_stop(uint16_t ch, int32_t is_space);

int32_t fb_gfx_shpart_is_colon(uint16_t ch);

int32_t fb_gfx_grul_insert_oob(uint32_t idx, uint32_t count);

int32_t fb_gfx_grul_delete_oob(uint32_t idx, uint32_t count);

int32_t fb_gfx_grul_is_leaf(int32_t base_leaf, int32_t has_list);

int32_t fb_gfx_rule_can_skip_in_cc(int32_t is_leaf, int32_t known_live,
                                   int32_t nothing_to_trace);

int32_t fb_gfx_rule_is_readonly(int32_t has_sheet, int32_t sheet_ro);

uint32_t fb_gfx_rule_containing_bit(uint32_t mask, uint32_t type_val);

int32_t fb_gfx_mql_should_flush(int32_t vp_dep, int32_t dep_parent);

int32_t fb_gfx_mql_changed(int32_t cur, int32_t prev);

int32_t fb_gfx_svgvf_is_override_attr(int32_t ns_none, int32_t is_par,
                                      int32_t is_vb);

int32_t fb_gfx_svgvf_should_notify(int32_t match_attr, int32_t is_overridden);

int32_t fb_gfx_ccf_should_update_color(int32_t is_color_ctrl, int32_t ns_none,
                                       int32_t is_value_attr);

/* Wave 28 gfx/image/layout zero-alloc O(1) Pure-Blood replacements (502..541) */
double fb_gfx_apmsd_spring_sqrt_2(double k);

double fb_gfx_apmsd_accel(double dest, double pos, double vel, double k,
                          double damp, double sqrt_k2);

double fb_gfx_apmsd_finish_vel(double inc);

int32_t fb_gfx_apmsd_is_finished(double dest, double pos, double vel,
                                 double inc, double finish_vel);

int32_t fb_gfx_slg_eq(uint64_t l1, uint32_t p1, uint64_t s1, uint64_t l2,
                      uint32_t p2, uint64_t s2);

int32_t fb_gfx_slg_lt(uint64_t l1, uint32_t p1, uint64_t s1, uint64_t l2,
                      uint32_t p2, uint64_t s2);

int32_t fb_gfx_slg_eq_ignore_ps(uint64_t l1, uint64_t s1, uint64_t l2,
                                uint64_t s2);

int32_t fb_gfx_lff_contains(int32_t start, int32_t end, int32_t pos);

int32_t fb_gfx_lff_edge_flags(int32_t is_rev, int32_t has_start,
                              int32_t has_end);

int32_t fb_gfx_lff_pick_between(int32_t pos, int32_t start_end,
                                int32_t end_start);

int32_t fb_gfx_lff_pick_null(int32_t same_ptr, int32_t has_start,
                             int32_t has_end);

int32_t fb_gfx_coafi_cmp_i32(int32_t o1, int32_t o2, int32_t rev);

int32_t fb_gfx_coafi_cmp_u32(uint32_t o1, uint32_t o2, int32_t rev);

int32_t fb_gfx_coafi_can_use(int32_t is_flex_grid, int32_t is_xul_tree);

uint64_t fb_gfx_sarena_align8(uint64_t sz);

int32_t fb_gfx_sarena_need_next_block(uint64_t pos, uint64_t sz,
                                      uint64_t max_usable);

uint32_t fb_gfx_sarena_new_mark_len(uint32_t top, uint32_t inc);

int32_t fb_gfx_sarena_pop_action(uint32_t top, uint32_t mark_len);

int32_t fb_gfx_scl_can_coalesce(int32_t non_empty, int32_t has_frame,
                                int32_t same_frame);

uint32_t fb_gfx_scl_merge_hint(uint32_t prev, uint32_t next);

int32_t fb_gfx_hti_view_id_src(int32_t has_scroll_target, int32_t has_fixed,
                               int32_t has_asr);

int32_t fb_gfx_hti_is_visible(int32_t not_invisible);

int32_t fb_gfx_hti_should_init(int32_t build_flag);

int32_t fb_gfx_svgff_is_geometry_attr(int32_t ns_none, int32_t is_geom);

int32_t fb_gfx_svgff_is_href_attr(int32_t ns_ok, int32_t is_href);

int32_t fb_gfx_svgff_use_template(int32_t has_frame, int32_t is_filter);

int32_t fb_gfx_svgsf_is_offset_attr(int32_t ns_none, int32_t is_offset);

int32_t fb_gfx_spu_gen_eq(int32_t eq);

int32_t fb_gfx_spu_has_dest(int32_t is_abs, int32_t is_rel);

int32_t fb_gfx_spu_is_smooth(int32_t is_sm, int32_t is_msd);

int32_t fb_gfx_lhs_has_states(uint32_t count);

int32_t fb_gfx_lhs_should_strip_state(int32_t has_state, int32_t scroll_only);

uint32_t fb_gfx_lhs_get_rv(int32_t found, uint32_t ok_rv, uint32_t fail_rv);

int32_t fb_gfx_crec_avail_ok(int32_t ok, uint64_t sz64);

int32_t fb_gfx_crec_read_ok(int32_t ok, uint32_t bytes_read);

int32_t fb_gfx_crule_is_single_cond(uint64_t n);

int32_t fb_gfx_crule_can_query(int32_t has_doc);

int32_t fb_gfx_dofl_single_frame(uint32_t count);

int32_t fb_gfx_dofl_is_match(int32_t same_ptr);

int32_t fb_gfx_rtf_collapsed_isize(int32_t is_collapsed, int32_t isize);

/* Wave 29 gfx/image/layout zero-alloc O(1) Pure-Blood replacements (542..581) */
float fb_gfx_sgrab_scale_factor(float bw, float bh, float ww, float wh);

int32_t fb_gfx_sgrab_scaled_dim(int32_t v, float scale);

int32_t fb_gfx_sgrab_need_downscale_step(int32_t src_w, int32_t dst_w);

int32_t fb_gfx_sgrab_level_dim(int32_t base, uint32_t level);

int32_t fb_gfx_rtc_is_span(int32_t has_prev, int32_t has_next,
                           int32_t only_pseudo);

int32_t fb_gfx_rtc_bad_block_coord(int32_t min_b, int32_t max_b);

int32_t fb_gfx_rtc_block_size(int32_t min_b, int32_t max_b);

int32_t fb_gfx_rtc_skip_child(int32_t is_ortho, int32_t is_ph);

int32_t fb_gfx_ruby_use_level_frame(int32_t at_ilws, int32_t has_frame,
                                    int32_t is_ilws);

int32_t fb_gfx_ruby_advance_level(int32_t has_frame, int32_t at_ilws,
                                  int32_t is_ilws);

int32_t fb_gfx_ibtn_should_trim_spaces(uint32_t len, uint16_t first,
                                       uint16_t last);

int32_t fb_gfx_ibtn_default_label_kind(int32_t is_reset, int32_t is_submit);

int32_t fb_gfx_ibtn_is_value_attr(int32_t eq);

int32_t fb_gfx_mvm_toolbar_offset(int32_t has_tb, int32_t max_h, int32_t cur_h);

int32_t fb_gfx_mvm_skip_displayport(int32_t has_dp, float res);

int32_t fb_gfx_mvm_app_units(float px, int32_t au_per_px);

int32_t fb_gfx_imrep_is_nonheap(int32_t for_comp, int32_t same_proc);

uint64_t fb_gfx_imrep_surface_bytes(int32_t h, int32_t stride);

int32_t fb_gfx_imrep_has_ext_id(uint64_t ext_id);

int32_t fb_gfx_idtask_can_sync_notify(int32_t is_main, uint32_t flags,
                                      uint32_t async_bit);

int32_t fb_gfx_idtask_can_async_notify(int32_t shutting_down);

int32_t fb_gfx_idtask_should_resume(int32_t resumable);

int32_t fb_gfx_flu_is_local_scheme(int32_t is_file, int32_t is_res,
                                   int32_t is_chrome);

int32_t fb_gfx_flu_is_woff_format(int32_t is_woff, int32_t is_woff2);

uint32_t fb_gfx_flu_policy_type(int32_t is_preload, uint32_t preload_ty,
                                uint32_t font_ty);

int32_t fb_gfx_mlist_is_readonly(int32_t has_sheet, int32_t sheet_ro);

int32_t fb_gfx_mlist_should_void(int32_t found);

int32_t fb_gfx_mlist_is_empty_medium(int32_t empty);

int32_t fb_gfx_cmarg_is_dirty_op(int32_t is_read);

int32_t fb_gfx_cmarg_is_leaf(int32_t base_leaf, int32_t preserving);

int32_t fb_gfx_cnest_is_dirty_op(int32_t is_read);

int32_t fb_gfx_cnest_is_leaf(int32_t base_leaf, int32_t preserving);

int32_t fb_gfx_cpage_is_dirty_op(int32_t is_read);

int32_t fb_gfx_cpage_is_leaf(int32_t base_leaf, int32_t preserving);

int32_t fb_gfx_cptry_is_dirty_op(int32_t is_read);

int32_t fb_gfx_cptry_is_leaf(int32_t base_leaf, int32_t preserving);

int32_t fb_gfx_ckf_is_leaf(int32_t base_leaf, int32_t has_decl);

int32_t fb_gfx_ckf_is_dirty_op(int32_t is_read, int32_t has_rule);

int32_t fb_gfx_cff_is_leaf(int32_t base_leaf, int32_t preserving);

int32_t fb_gfx_cff_can_mutate(int32_t is_readonly);

/* Milestone Wave 30 gfx/image/layout zero-alloc O(1) exports (582..621) */
float fb_gfx_fmet_scroll_range_dim(float scroll_dim, float port_dim);

float fb_gfx_fmet_composited_dim(float bound_dim, float zoom);

int32_t fb_gfx_fmet_dyn_tb_visible(int32_t has_tb, float bottom_margin);

float fb_gfx_fmet_axis_shift(float lv_start, float lv_end, float vv_start,
                             float vv_end, int32_t lv_smaller);

int32_t fb_gfx_fmet_should_use_no_tb(int32_t tb_vis, int32_t kbd_vis,
                                     int32_t resizes_visual);

float fb_gfx_cfilt_clamp_factor(float f);

float fb_gfx_cfilt_contrast_intercept(float v);

float fb_gfx_cfilt_clamp_std_dev(float r, float max_std);

int32_t fb_gfx_cfilt_last_result_idx(uint32_t n, int32_t src_graphic_idx);

float fb_gfx_cfilt_invert_compl(float v);

int32_t fb_gfx_nsfont_no_fallback_variant(int32_t caps_normal,
                                          int32_t pos_normal);

int32_t fb_gfx_nsfont_kerning_val(int32_t is_none, int32_t is_normal);

uint32_t fb_gfx_nsfont_variant_width_tag(uint32_t vw, uint32_t tag_full,
                                         uint32_t tag_half, uint32_t tag_third,
                                         uint32_t tag_quarter);

int32_t fb_gfx_nsfont_need_delimiter(int32_t has_feat, int32_t has_font_feat);

uint32_t fb_gfx_gcache_norm_float_bits(float f, uint32_t bits);

int32_t fb_gfx_gcache_should_evict(uint32_t count, uint32_t max_entries,
                                   int32_t removing);

int32_t fb_gfx_gcache_evict_no_progress(uint32_t after_count,
                                        uint32_t before_count);

int32_t fb_gfx_brf_should_size_line(int32_t line_empty, int32_t full_std);

int32_t fb_gfx_brf_peek_no_amount(int32_t forward, int32_t offset);

int32_t fb_gfx_brf_skip_baseline(int32_t is_last);

int32_t fb_gfx_vputil_expand_empty_hit(int32_t in_empty, int32_t out_empty);

float fb_gfx_vputil_inv_scale(float res);

int32_t fb_gfx_vputil_need_enclosing_scale(float sx, float sy);

int32_t fb_gfx_zcc_allow_zoom(int32_t vp_allow, int32_t doc_allow);

int32_t fb_gfx_zcc_allow_dt_zoom(int32_t allow_zoom, int32_t pref_dt);

int32_t fb_gfx_zcc_disable_dt_for_width(float vp_w, float scale,
                                        int32_t screen_w);

int32_t fb_gfx_sssd_dims_valid(int32_t w, int32_t h, int32_t stride,
                               int32_t bpp);

int32_t fb_gfx_sssd_can_map_read(int32_t is_read);

int32_t fb_gfx_sssd_should_track_unmap(int32_t map_count, int32_t consumers);

int32_t fb_gfx_sssd_can_keep_old_buf(int32_t map_count, int32_t has_old);

uint32_t fb_gfx_bsp_render_flags(uint32_t img_flags, uint32_t sync_bit,
                                 uint32_t hq_bit, uint32_t base_flag,
                                 uint32_t async_out, uint32_t hq_out);

double fb_gfx_bsp_scale_ratio(int32_t sz, float vp_sz);

int32_t fb_gfx_bsp_reuse_key(int32_t owns_key, int32_t dirty);

int32_t fb_gfx_errr_should_report(int32_t pref_on, int32_t sheet_ok,
                                  int32_t loader_ok);

int32_t fb_gfx_errr_should_schedule_cleanup(int32_t has_cache, int32_t in_use,
                                            int32_t pending);

int32_t fb_gfx_errr_is_empty(int32_t empty);

int32_t fb_gfx_scrl_is_oob(uint32_t idx, uint32_t len);

int32_t fb_gfx_scrl_can_mutate(int32_t has_raw, int32_t is_ro);

int32_t fb_gfx_cswf_is_min_type(int32_t is_min);

uint32_t fb_gfx_cswf_col_count(int32_t is_auto, uint32_t count);
/* Wave 31 gfx/image/layout zero-alloc O(1) Pure-Blood exports (622..661 -> 661 total) */
uint32_t fb_gfx_ids_ycbcr_buf_len(uint32_t y_sz, uint32_t cbcr_sz);
int32_t fb_gfx_ids_plane_ends_ok(uint32_t y_off, uint32_t y_len, uint32_t cb_off, uint32_t cb_len, uint32_t cr_off, uint32_t cr_len, uint32_t min_len);
int32_t fb_gfx_ids_min_stride_ok(int32_t bpp, int32_t w, int32_t stride);
uint32_t fb_gfx_ids_offset_u16(uint32_t off_bytes);
int32_t fb_gfx_ftls_alloc_unassigned(int32_t space, float share);
int32_t fb_gfx_ftls_span_col_isize(int32_t cell_sz, int32_t spacing, int32_t col_span);
int32_t fb_gfx_ftls_clamp_nonneg(int32_t v);
int32_t fb_gfx_ftls_should_reduce_pct(int32_t unassigned, float pct_total);
int32_t fb_gfx_mroot_clamp_kern_before(int32_t k);
int32_t fb_gfx_mroot_clamp_kern_after(int32_t idx_w, int32_t k);
int32_t fb_gfx_mroot_round_psi(int32_t psi, int32_t one_px);
int32_t fb_gfx_mroot_min_rule(int32_t t, int32_t one_px);
int32_t fb_gfx_mfrac_clamp_thickness(int32_t t, int32_t min_t);
int32_t fb_gfx_mfrac_half_gap(int32_t min_c, int32_t actual_c);
int32_t fb_gfx_mfrac_min_clearance(int32_t display_style, int32_t def_t, int32_t one_px);
int32_t fb_gfx_mfrac_clearance_shift(int32_t min_c, int32_t actual_c);
int32_t fb_gfx_mpad_apply_sign(int32_t sign, int32_t cur, int32_t amt);
int32_t fb_gfx_mpad_clamp_nonneg(int32_t v);
float fb_gfx_mpad_pct_val(float pct);
int32_t fb_gfx_fid_text_threshold(int32_t nca_isize, uint32_t line_thresh);
int32_t fb_gfx_fid_need_rescan(int32_t old_thresh, int32_t text_amt, int32_t new_thresh);
int32_t fb_gfx_fid_usable_isize(int32_t iframe_sz, int32_t nca_sz);
int32_t fb_gfx_psf_should_swap_orient(int32_t sheet_port, int32_t page_port, int32_t ortho_pps);
int32_t fb_gfx_psf_should_push_cont(uint32_t num_pages, uint32_t desired_pages, int32_t skipped);
uint32_t fb_gfx_psf_track_cols(int32_t portrait, uint32_t smaller, uint32_t larger);
uint32_t fb_gfx_psf_track_rows(int32_t portrait, uint32_t smaller, uint32_t larger);
int32_t fb_gfx_svgcp_should_zero_opacity(int32_t is_none);
float fb_gfx_svgcp_scale_alpha(float a, float opacity);
float fb_gfx_svgcp_inv_unit(float val, float dev_per_svg);
int32_t fb_gfx_svgdw_is_animated(int32_t has_css_anim, int32_t has_smil_ctrl, int32_t has_smil_anim);
int32_t fb_gfx_svgdw_time_changed(float cur_t, float new_t);
int32_t fb_gfx_svgdw_can_flush(int32_t changed);
uint32_t fb_gfx_mpimg_filter_progress(uint32_t progress, uint32_t err_bit);
uint32_t fb_gfx_mpimg_add_last_part(uint32_t base, int32_t last_part, uint32_t last_bit);
int32_t fb_gfx_mpimg_skip_vector_frame(int32_t is_vec, int32_t has_load);
int32_t fb_gfx_splitf_clamp_bsize(int32_t bsize, int32_t consumed, int32_t unconstrained);
int32_t fb_gfx_splitf_should_skip_bstart(int32_t has_prev);
int32_t fb_gfx_splitf_should_skip_bend(int32_t has_span_sib, int32_t after_reflow, int32_t has_nif_non_ovf);
int32_t fb_gfx_ckfs_is_oob(uint32_t idx, uint32_t len);
int32_t fb_gfx_ckfs_is_leaf(int32_t base_leaf, int32_t has_list);
/* Milestone Wave 32 gfx/image/layout zero-alloc O(1) Pure-Blood exports (662..701 -> 701 total) */
int32_t fb_gfx_scr_needs_non_premult(int32_t is_opaque, int32_t is_alpha_premult);
uint32_t fb_gfx_scr_base_flags(uint32_t imm_bit, int32_t y_down, uint32_t obl_bit, int32_t is_opaque, uint32_t opaq_bit, int32_t has_prov, uint32_t prov_bit);
int32_t fb_gfx_scr_is_remote_tex(int32_t has_desc, int32_t is_remote);
int32_t fb_gfx_scr_should_clear_fb(int32_t tc_ne_fb);
int32_t fb_gfx_tfe_should_reject(int32_t failed);
int32_t fb_gfx_tfe_is_invalid_get_default(int32_t no_res, int32_t no_lang, int32_t no_gen);
int32_t fb_gfx_dcad_can_create_decl(int32_t has_decl, int32_t is_modify);
int32_t fb_gfx_dcad_should_notify_scroll(int32_t in_bounds, int32_t has_flag);
int32_t fb_gfx_dcad_should_skip_mutation(int32_t was_called);
int32_t fb_gfx_cssm_should_use_root(int32_t has_last, int32_t is_after);
int32_t fb_gfx_cssm_skip_node(int32_t has_elem, int32_t is_disp_contents, int32_t has_style);
uint32_t fb_gfx_frec_clamp_buf_size(uint32_t req_sz, uint32_t min_sz, uint32_t max_sz);
int32_t fb_gfx_frec_should_pause(uint32_t next_idx, uint32_t latest_start, uint32_t buf_len);
uint32_t fb_gfx_frec_cyclic_pos(uint32_t idx, uint32_t buf_len);
int32_t fb_gfx_frec_is_valid_len(int32_t is_paused, uint32_t length, uint32_t buf_len, uint32_t start_idx, uint32_t run_start);
int32_t fb_gfx_prefsh_chrome_kind(int32_t in_chrome_ds, int32_t is_img, int32_t chrome_rules, int32_t is_static);
int32_t fb_gfx_prefsh_must_light_set(int32_t use_pref, int32_t use_doc);
int32_t fb_gfx_prefsh_color_mode(int32_t is_chrome, int32_t use_doc, int32_t use_standins, int32_t use_pref);
int32_t fb_gfx_prefsh_override_scheme(int32_t pref_val);
uint32_t fb_gfx_sl_bom_copy_len(uint32_t bom_len, uint32_t count);
int32_t fb_gfx_sl_is_bom_ready(uint32_t bom_len);
int32_t fb_gfx_sl_is_valid_utf8_len(uint32_t validated, uint32_t total_len);
int32_t fb_gfx_sl_should_stop_omt(int32_t is_main, int32_t record_errs);
int32_t fb_gfx_fil_skip_start(int32_t delay_zero, int32_t state_timer_off, int32_t state_async);
int32_t fb_gfx_fil_can_finalize(int32_t is_async, int32_t same_info);
int32_t fb_gfx_pswl_is_paint_suppressed(int32_t pref_on, int32_t has_ps, int32_t suppressed);
int32_t fb_gfx_pswl_should_enable_dnd(int32_t is_invisible);
int32_t fb_gfx_ccbf_clamp_max_len(uint32_t max_len);
int32_t fb_gfx_ccbf_display_isize(int32_t comp_isize, int32_t btn_isize, int32_t iend_pad);
int32_t fb_gfx_ccbf_bump_option_isize(int32_t max_sz);
int32_t fb_gfx_ssss_is_valid_type(uint32_t t, uint32_t a, uint32_t u, uint32_t au);
int32_t fb_gfx_ssss_is_found(int32_t idx);
int32_t fb_gfx_ff_can_create_promise(int32_t has_loaded, int32_t has_impl, int32_t has_global);
int32_t fb_gfx_ff_should_resolve_now(int32_t is_loaded);
int32_t fb_gfx_sssc_can_insert(int32_t failed, int32_t already_done, int32_t has_uri);
int32_t fb_gfx_sssc_need_tree_insert(int32_t has_doc, int32_t is_preload, int32_t is_constructed, int32_t is_child, int32_t had_owner, int32_t has_owner);
int32_t fb_gfx_sssc_parent_ready(uint32_t pending_after, int32_t being_parsed);
int32_t fb_gfx_tcf_internal_padding(int32_t char_max_adv, int32_t char_w, int32_t px1, int32_t px4);
int32_t fb_gfx_tcf_should_calc_fixed_bsize(int32_t is_unconstrained, int32_t is_content_sized);
int32_t fb_gfx_tcf_clamp_baseline(int32_t baseline, int32_t bsize);
/* Wave 33 gfx/image/layout zero-alloc O(1) Pure-Blood exports (702..741 -> 741 total) */
int32_t fb_gfx_gfxcfg_use_fallback(uint64_t bits, uint32_t idx);
uint64_t fb_gfx_gfxcfg_set_fallback_bit(uint64_t bits, uint32_t idx);
int32_t fb_gfx_gfxcm_wr_partial_enabled(int32_t max_rects);
int32_t fb_gfx_gfxcm_should_block_wr_hw(int32_t wr_enabled, int32_t disable_no_wr, int32_t hw_enabled);
int32_t fb_gfx_gfxcm_should_disable_no_stretch(int32_t layer_comp, int32_t fully_supported, int32_t scaled_res);
int32_t fb_gfx_iff_has_kind_bit(uint32_t kind, uint32_t bit);
int32_t fb_gfx_iff_is_nonlocal_user_font(int32_t is_user, int32_t is_local);
uint32_t fb_gfx_iff_tag_char(uint32_t tag, uint32_t shift);
int32_t fb_gfx_dtw_edge_index(int32_t is_front, uint32_t len);
int32_t fb_gfx_dtw_can_prev_sib(int32_t has_cur, int32_t cur_idx);
int32_t fb_gfx_dtw_can_next_sib(int32_t has_cur, int32_t cur_idx, int32_t len);
int32_t fb_gfx_dtw_should_skip_doc(int32_t show_docs, int32_t is_doc);
int32_t fb_gfx_cdlf_is_known_view_source(int32_t not_vs, int32_t in_html, int32_t is_plain, int32_t in_xml, int32_t in_svg);
int32_t fb_gfx_cdlf_is_doc_ready(int32_t has_html, int32_t has_head, int32_t has_body);
int32_t fb_gfx_csssv_is_type(int32_t actual, int32_t expected);
int32_t fb_gfx_csssv_is_unknown_prop(int32_t is_unknown);
int32_t fb_gfx_spm_requires_list_valued(int32_t is_append, uint32_t val_len);
int32_t fb_gfx_spm_is_valid_list_item(int32_t has_block, int32_t has_wide_kw, int32_t has_unparsed);
int32_t fb_gfx_spmro_is_noncustom_idx(uint32_t idx, uint32_t noncustom_cnt);
uint32_t fb_gfx_spmro_total_size(uint32_t noncustom_cnt, uint32_t custom_cnt);
int32_t fb_gfx_acaret_contains(int32_t visible, int32_t is_img_area, int32_t in_img, int32_t in_overlay);
int32_t fb_gfx_acaret_intersects(int32_t vis_a, int32_t vis_b, int32_t rects_hit);
float fb_gfx_acaret_zoom_level(float full_zoom, float res);
int32_t fb_gfx_acaret_pos_result(int32_t same_pos, int32_t same_zoom);
int32_t fb_gfx_ftrav_is_done(int32_t off_edge);
int32_t fb_gfx_ftrav_should_stop_parent(int32_t has_res, int32_t is_root, int32_t lock_scroll, int32_t is_scroll);
int32_t fb_gfx_ftrav_should_skip_popup(int32_t skip_checks, int32_t has_frame, int32_t is_popup);
int32_t fb_gfx_lcf_display_rows(int32_t comp_bsize, int32_t row_bsize);
int32_t fb_gfx_lcf_fallback_display_rows(int32_t sel_sz);
int32_t fb_gfx_lcf_intrinsic_bsize(int32_t rows, int32_t row_bsize);
int32_t fb_gfx_lcf_should_use_contain_bsize(int32_t auto_bsize, int32_t has_contain, int32_t not_uncon);
int32_t fb_gfx_dcssd_should_remove_on_set(int32_t is_empty);
int32_t fb_gfx_dcssd_is_read_only_gate(int32_t is_ro);
int32_t fb_gfx_dcssd_needs_clone(int32_t is_immut);
int32_t fb_gfx_svgcf_is_nondisplay_skip(int32_t has_nondisplay);
int32_t fb_gfx_svgcf_should_schedule_bounds(int32_t has_dirty_or_nondisp);
int32_t fb_gfx_svgcf_should_reflow_svg_text(int32_t has_dirty);
int32_t fb_gfx_riph_clamp_max_dim(int32_t size_dim, int32_t has_intr, int32_t intr_dim);
int32_t fb_gfx_riph_can_stretch(int32_t stretch, int32_t is_empty);
int32_t fb_gfx_riph_needs_scale(int32_t has_surf, int32_t size_ne);
/* Wave 34 gfx/image/layout zero-alloc O(1) Pure-Blood exports (742..781 -> 781 total) */
int32_t fb_gfx_tcgf_should_reset_start(int32_t cur_idx, int32_t first_idx, int32_t start_idx, int32_t has_start);
int32_t fb_gfx_tcgf_calc_insert_col_idx(int32_t has_prev, int32_t prev_idx, int32_t start_idx);
int32_t fb_gfx_tcgf_should_reset_subseq(int32_t do_reset, int32_t is_synth);
float fb_gfx_svgfo_clamp_dim(float v);
int32_t fb_gfx_svgfo_should_reflow(int32_t need_reflow, int32_t reflow_locked);
int32_t fb_gfx_svgfo_skip_reflow(int32_t is_disabled, int32_t is_first_reflow);
float fb_gfx_pcf_min_ratio(float cur, float cand);
int32_t fb_gfx_pcf_remaining_overflow(int32_t ovf_bsize, int32_t page_bsize, int32_t prev_ovf);
int32_t fb_gfx_pcf_clamp_nonneg(int32_t v);
int32_t fb_gfx_pcf_ovf_slice_bsize(int32_t remaining, int32_t page_bsize);
int32_t fb_gfx_brc_trim_flag(uint32_t mask, uint32_t bit);
int32_t fb_gfx_brc_clamp_avail(int32_t avail, int32_t margin, int32_t clearance);
int32_t fb_gfx_brc_fits_end(int32_t frag_bstart, int32_t bsize, int32_t space_bend);
int32_t fb_gfx_flist_is_neg_index(int32_t idx);
int32_t fb_gfx_flist_prev_line_ok(int32_t this_line);
int32_t fb_gfx_flist_next_line_ok(int32_t this_line, int32_t num_lines);
int32_t fb_gfx_ruby_delta_isize(int32_t seg_isize, int32_t base_isize);
int32_t fb_gfx_ruby_clamp_leading(int32_t v);
int32_t fb_gfx_ruby_interchar_offset(int32_t offset_bsize, int32_t text_bsize);
int32_t fb_gfx_ruby_alt_side(int32_t is_alt_over, int32_t has_last, int32_t last_is_over);
int32_t fb_gfx_diclip_inside_ellipse(int32_t xr, int32_t xc, int32_t xp, int32_t yr, int32_t yc, int32_t yp);
int32_t fb_gfx_diclip_has_clip_empty(int32_t has_clip, int32_t is_empty);
int32_t fb_gfx_diclip_diff_mismatch(int32_t have_a, int32_t have_b, uint32_t len_a, uint32_t len_b);
uint32_t fb_gfx_diclip_clamp_end(uint32_t end, uint32_t len);
int32_t fb_gfx_flf_tight_bounds_pref(int32_t v);
int32_t fb_gfx_flf_line_height_shift(int32_t line_h, int32_t kid_bsize);
int32_t fb_gfx_flf_is_last_baseline(int32_t is_last);
int32_t fb_gfx_hcf_invalid_size(int32_t w, int32_t h);
int32_t fb_gfx_hcf_axis_size(int32_t is_vert, int32_t w, int32_t h);
int32_t fb_gfx_hcf_needs_y_flip(int32_t y_is_down);
int32_t fb_gfx_svgcp2_is_simple_scale(int32_t is_rrect, int32_t non_axis_aligned, float m11, float m22);
float fb_gfx_svgcp2_scale_radius(float r, float s);
int32_t fb_gfx_svgcp2_is_valid_kid_type(int32_t is_geom, int32_t is_text);
int32_t fb_gfx_fcf_can_drop_count(uint32_t list_len, int32_t supports_multi);
int32_t fb_gfx_fcf_is_valid_drop(int32_t has_dt, int32_t has_file);
int32_t fb_gfx_fcf_is_disabled_state(int32_t has_disabled);
int32_t fb_gfx_csssr_is_cc_leaf(int32_t grp_leaf, int32_t has_map, int32_t pres_wrap);
int32_t fb_gfx_csssr_decls_changed(int32_t ne_ptr);
int32_t fb_gfx_csssr_should_dirty_on_op(int32_t is_read);
int32_t fb_gfx_csssr_has_scopes(int32_t is_empty);
/* Wave 35 gfx/image/layout zero-alloc O(1) Pure-Blood exports (782..821 -> 821 total) */
int32_t fb_gfx_ptpdf_origin_index(int32_t rot_idx, int32_t flipped);
int32_t fb_gfx_ptpdf_encode_fmt(int32_t is_bgra, int32_t is_rgba);
int32_t fb_gfx_ptpdf_can_write_buf(int32_t has_buf, uint32_t size);
int32_t fb_gfx_spwl_recycle_gl_ok(int32_t has_gl_res, int32_t res_matches, int32_t gl_is_null);
int32_t fb_gfx_spwl_over_limit(uint64_t len, uint64_t limit);
int32_t fb_gfx_spwl_needs_fb(int32_t has_res, int32_t needs_depth, int32_t has_depth);
int32_t fb_gfx_dt2d_clamp_min_dim(int32_t is_empty, int32_t dim);
int32_t fb_gfx_dt2d_is_bgra_lum_fmt(int32_t is_bgra);
int32_t fb_gfx_dt2d_shadow_aa_none(int32_t blur_radius);
int32_t fb_gfx_glti_needs_tiled(int32_t w, int32_t h, int32_t max_tex);
int32_t fb_gfx_glti_src_y(int32_t needs_flip, int32_t img_h, int32_t rect_h, int32_t rect_y);
uint32_t fb_gfx_glti_grid_count(int32_t dim, int32_t tile_size);
int32_t fb_gfx_svgg_cmp_range(uint32_t key, uint32_t start_g, uint32_t end_g);
int32_t fb_gfx_svgg_is_gzip(uint32_t buf_len, uint8_t b0, uint8_t b1);
uint32_t fb_gfx_svgg_gzip_orig_len(uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3);
int32_t fb_gfx_svgg_valid_digit(uint32_t ch, int32_t is_first);
int32_t fb_gfx_cas_has_anims(int32_t is_empty);
int32_t fb_gfx_cas_delay_action(int32_t in_new, int32_t is_scroll_delay);
double fb_gfx_cas_dev_per_css(double scale, double au_per_px);
int32_t fb_gfx_cder_buf_fits(uint64_t rem, uint64_t size);
int32_t fb_gfx_cder_is_default_cap(uint64_t cap, uint64_t def_sz);
int32_t fb_gfx_cder_should_drop_free(uint64_t recycled_len, int64_t front_evt, int64_t processed);
int32_t fb_gfx_ffsw_bypass_cache(uint32_t load_type, uint32_t load_flags, uint32_t nav_bypass, uint32_t req_bypass);
int32_t fb_gfx_ffsw_load_gate(int32_t use_origin, int32_t has_worker);
int32_t fb_gfx_ffsw_is_empty_families(uint64_t len);
uint32_t fb_gfx_ffs_clamp_size(uint64_t total, uint64_t max_i32);
int32_t fb_gfx_ffs_is_author_origin(int32_t is_author);
int32_t fb_gfx_ffs_should_fire_load_evt(int32_t is_unloaded, int32_t is_loading);
int32_t fb_gfx_cs_cb_may_change(int32_t pos_diff, int32_t old_fixed, int32_t new_fixed, int32_t tf_diff, int32_t clp_diff);
int32_t fb_gfx_cs_visited_idx(int32_t is_visited, uint32_t alpha);
int32_t fb_gfx_cs_needs_theme_reflow(int32_t has_diff, int32_t not_none, int32_t disables);
int32_t fb_gfx_cs_is_anchor_center(uint32_t val, uint32_t flag_bits, uint32_t anchor_center);
int32_t fb_gfx_crend_data_valid(int32_t same_ctx);
int32_t fb_gfx_crend_do_callback(int32_t do_cb, int32_t has_ctx);
int32_t fb_gfx_crend_use_dmabuf(int32_t not_sw_wr, int32_t dmabuf_en);
int32_t fb_gfx_crend_use_egl_img(int32_t is_oop, int32_t not_angle, int32_t egl_en);
int32_t fb_gfx_lt_is_remote_id_free(uint64_t id, uint64_t remote_bit);
int32_t fb_gfx_lt_can_get_fence_id(int32_t is_gpu, int32_t is_parent);
int32_t fb_gfx_pst_is_empty_req(int32_t is_null, int32_t is_empty);
int32_t fb_gfx_pst_anon_ok(int32_t ignore_en, int32_t is_pe);
/* Wave 36 gfx/image/layout zero-alloc O(1) Pure-Blood exports (822..861 -> 861 total) */
int32_t fb_gfx_fsu_has_flag(int32_t succeeded, int32_t val);
int32_t fb_gfx_fsu_need_spec_init(int32_t has_simple);
int32_t fb_gfx_fsu_eq_path(int32_t this_simple, int32_t other_simple);
int32_t fb_gfx_shs_dmabuf_ok(int32_t is_egl, int32_t dmabuf_en);
int32_t fb_gfx_shs_ahb_ok(int32_t is_gpu);
int32_t fb_gfx_shs_egl_img_ok(int32_t is_parent, int32_t gpu_en, int32_t is_gpu);
int32_t fb_gfx_cmr_is_cc_leaf(int32_t base_leaf, int32_t has_list);
int32_t fb_gfx_cmr_has_list(int32_t has_list);
double fb_gfx_cssv_scale_factor(int32_t unit_kind);
float fb_gfx_cssv_px_length(float val, int32_t unit_kind);
int32_t fb_gfx_cssv_is_self_neq(int32_t is_self);
int32_t fb_gfx_cssv_eq_unit(int32_t u1, int32_t u2);
double fb_gfx_ft2_fixed_to_double(int64_t v);
int32_t fb_gfx_ft2_is_old_internals_ver(int32_t major, int32_t minor, int32_t patch);
int32_t fb_gfx_ft2_need_unicode_cmap(int32_t has_cmap, int32_t is_unicode, int32_t is_symbol);
int32_t fb_gfx_ft2_is_symbol_fallback(uint32_t gid, int32_t has_cmap, int32_t is_symbol);
int32_t fb_gfx_it_magic_ok(uint32_t magic, uint32_t expected);
int32_t fb_gfx_it_major_ok(uint16_t major, uint16_t expected);
int32_t fb_gfx_it_minor_ok(uint16_t minor, uint16_t max_minor);
int32_t fb_gfx_it_has_ext_surfs(int32_t has_map);
uint64_t fb_gfx_nl_read_bytes(int32_t w, int32_t h);
int32_t fb_gfx_nl_src_stride(int32_t w);
int32_t fb_gfx_nl_can_map_gl(int32_t has_gl, int32_t is_cur);
int32_t fb_gfx_ps_at_surface_limit(uint32_t live_count, uint32_t limit);
int32_t fb_gfx_ps_has_url(uint64_t len);
int32_t fb_gfx_ps_has_win_id(uint32_t id);
int32_t fb_gfx_ccmr_is_cc_leaf(int32_t base_leaf, int32_t has_list);
int32_t fb_gfx_ccmr_use_cached_list(int32_t has_list);
int32_t fb_gfx_cmdr_len_diff(uint32_t host_len, uint32_t pat_len);
int32_t fb_gfx_cmdr_is_exact_domain(int32_t len_diff);
int32_t fb_gfx_cmdr_is_subdomain_dot(int32_t len_diff, int32_t ends_with, uint32_t ch);
int32_t fb_gfx_cmdr_match_plain_text(int32_t is_html, int32_t is_plain);
int32_t fb_gfx_cwp_matrix_eq_2x2(float a11, float a12, float a21, float a22, float b11, float b12, float b21, float b22);
float fb_gfx_cwp_grid_delta(float cur, float base);
int32_t fb_gfx_cwp_stroke_width_valid(float w, int32_t is_finite);
float fb_gfx_cwp_stroke_reach(int32_t is_miter, float miter_lim, int32_t is_square);
float fb_gfx_wpr_total_outset(float outset, float aa_outset);
float fb_gfx_wpr_outset_valid(float rounded, int32_t is_finite);
int32_t fb_gfx_wpr_all_finite(int32_t prev, int32_t fx, int32_t fy);
int32_t fb_gfx_wpr_empty_line_to_move(int32_t is_empty);
/* Wave 37 gfx/image/layout zero-alloc O(1) Pure-Blood exports (862..901 -> 901 total) */
int32_t fb_gfx_ssc_clamp_pos(int32_t pos, int32_t stick_min, int32_t stick_max, int32_t contain_min, int32_t contain_max);
int32_t fb_gfx_ssc_clamp_edge_delta(int32_t box_dim, int32_t view_dim);
int32_t fb_gfx_ssc_can_be_sticky(int32_t has_nondisp_or_svg);
int32_t fb_gfx_ssc_should_flatten(int32_t in_vt, int32_t async_scroll);
int32_t fb_gfx_ssc_is_stuck_delta(int32_t pos_y, int32_t norm_y);
int32_t fb_gfx_vpf_max_dim(int32_t cur, int32_t fixed_dim);
int32_t fb_gfx_vpf_avail_bsize(int32_t comp_bsize, int32_t kid_bsize, int32_t unconstr);
int32_t fb_gfx_vpf_should_cover_sb(int32_t is_none_top, int32_t is_fixed, int32_t is_fs);
int32_t fb_gfx_vpf_backdrop_valid(uint64_t len, int32_t is_fixed, int32_t has_asr_or_clip);
int32_t fb_gfx_rng_fraction_clamp(int32_t pos, int32_t start, int32_t end);
int32_t fb_gfx_rng_traversable(int32_t range_dim, int32_t thumb_dim);
double fb_gfx_rng_orient_frac(double frac, int32_t flip);
double fb_gfx_rng_thumb_offset(double frac, int32_t trav);
int32_t fb_gfx_rng_center_offset(int32_t range_dim, int32_t item_dim);
int32_t fb_gfx_svgpat_include_bbox(int32_t has_vb, int32_t content_is_obb, int32_t pat_is_obb);
double fb_gfx_svgpat_max_expansion(double a, double b, double c, double d);
int32_t fb_gfx_svgpat_scale_invalid(float scale);
int32_t fb_gfx_svgpat_surf_invalid(int32_t w, int32_t h);
int32_t fb_gfx_svgpat_vp_invalid(float vw, float vh);
int32_t fb_gfx_pt_has_flag(uint32_t progress, uint32_t flag);
uint32_t fb_gfx_pt_map_flag(uint32_t progress, uint32_t src_flag, uint32_t dst_flag);
int32_t fb_gfx_pt_should_notify(int32_t has_obs, int32_t deferred);
int32_t fb_gfx_pt_emulate_finish(uint32_t progress, uint32_t load_flag);
int32_t fb_gfx_imgu_fits_size(int32_t ow, int32_t oh, int32_t mw, int32_t mh);
int32_t fb_gfx_imgu_has_anim_frames(uint32_t frame_count, int32_t already_anim);
int32_t fb_gfx_imgu_want_more_frames(uint64_t want, uint64_t got);
int32_t fb_gfx_imgu_meta_valid(int32_t w, int32_t h);
int32_t fb_gfx_dec_alloc_valid(int32_t has_err, uint32_t frame_num, uint32_t frame_count, int32_t w, int32_t h);
uint8_t fb_gfx_dec_choose_tc(uint8_t tc, uint8_t bt709, uint8_t bt601, uint8_t bt2020_10, uint8_t bt2020_12, uint8_t srgb, int32_t r709_srgb, int32_t r2020_709);
int32_t fb_gfx_dec_send_partial(int32_t send_partial, uint32_t frame_count);
int32_t fb_gfx_dec_is_upscale(int32_t ow, int32_t oh, int32_t mw, int32_t mh);
int32_t fb_gfx_dec_record_full_meta(int32_t is_first_frame);
uint64_t fb_gfx_asp_calc_threshold(uint64_t kb, int32_t w, int32_t h);
uint64_t fb_gfx_asp_logical_bytes(int32_t w, int32_t h);
int32_t fb_gfx_asp_should_recreate(int32_t has_redecode_err, int32_t may_discard);
int32_t fb_gfx_asp_is_fully_decoded(int32_t size_known, int32_t may_discard);
int32_t fb_gfx_twf_reduce_size(int32_t style_size, int32_t reduce);
int32_t fb_gfx_twf_final_bsize(int32_t inner_b, int32_t cap_b, int32_t cap_m);
int32_t fb_gfx_twf_clamp_avail(int32_t avail, int32_t occ, int32_t unconstr);
int32_t fb_gfx_twf_caption_b_origin(int32_t is_bottom, int32_t inner_b, int32_t cap_m_start);
/* Wave 38 gfx/image/layout zero-alloc O(1) Pure-Blood exports (902..951 -> 951 total) */
float fb_gfx_path_quad_to_cubic_cp(float p0, float cp1);
double fb_gfx_path_discriminant(double a, double b, double c);
int32_t fb_gfx_path_inflection_count(double disc);
int32_t fb_gfx_path_should_reset_cursor(float len, float cursor_len);
double fb_gfx_path_bezier_t_step(double tol, double s3inv_abs);
int32_t fb_gfx_bt_use_mem_tex(int32_t has_alloc, int32_t is_same_proc);
int32_t fb_gfx_bt_supports_moz2d(int32_t is_yuv420, int32_t is_unknown);
int32_t fb_gfx_bt_size_invalid(int32_t w, int32_t h);
int32_t fb_gfx_bt_clear_xrgb_flag(int32_t is_bgrx);
int32_t fb_gfx_bt_is_clear(int32_t alloc_clear, int32_t is_opaque);
int32_t fb_gfx_canvf_is_single_fixed_bg(uint64_t layer_cnt, int32_t is_fixed, int32_t is_raster);
int32_t fb_gfx_canvf_suppress_bg(int32_t paint_img, int32_t forcing_colors, int32_t pref_suppress);
int32_t fb_gfx_canvf_hide_default_bg(int32_t css_spec, int32_t has_bg_item, int32_t need_blend, int32_t has_blend);
int32_t fb_gfx_canvf_layout_ovf(int32_t kid_bsize, int32_t sum_bsize);
int32_t fb_gfx_canvf_avail_bsize_after_ovf(int32_t avail, int32_t off);
float fb_gfx_psf_fit_scale(float scale, int32_t scaled_dim, int32_t port_dim);
double fb_gfx_psf_center_margin(int32_t container_w, int32_t child_w, float scale);
int32_t fb_gfx_psf_clamp_edge(int32_t val, int32_t min_v, int32_t max_v);
int32_t fb_gfx_psf_inflated_max(int32_t cur, int32_t dim, int32_t margin);
int32_t fb_gfx_psf_is_pps_match(int32_t a, int32_t b);
int32_t fb_gfx_psf_should_center(int32_t old_w, int32_t old_h, int32_t new_w, int32_t new_h);
int32_t fb_gfx_osvg_clamp_intrinsic(int32_t val);
int32_t fb_gfx_osvg_use_fallback_isize(int32_t explicit_set, int32_t has_pct, int32_t has_ratio);
int32_t fb_gfx_osvg_vert_sb_not_needed(int32_t is_pct, float base_val);
int32_t fb_gfx_osvg_zoom_changed(float old_z, float new_z);
int32_t fb_gfx_osvg_clip_root_or_scroll(int32_t is_root, int32_t is_scrollable);
int32_t fb_gfx_imgt_buf_too_large(uint64_t len, uint64_t max_i32);
int32_t fb_gfx_imgt_scaled_dim(int32_t req, int32_t orig);
int32_t fb_gfx_imgt_crop_offset_ok(int32_t ox, int32_t oy, int32_t w, int32_t h);
int32_t fb_gfx_imgt_crop_in_bounds(int32_t ox, int32_t oy, int32_t w, int32_t h, int32_t fw, int32_t fh);
int32_t fb_gfx_imgt_can_direct_encode(int32_t size_eq, int32_t fmt_ok);
double fb_gfx_cssapi_norm_zero(double v);
int32_t fb_gfx_cssapi_enabled(int32_t is_worker_or_worklet, int32_t pref_on);
int32_t fb_gfx_cssapi_has_doc(int32_t has_doc);
int32_t fb_gfx_cssapi_is_worker_ctx(int32_t is_worker, int32_t is_worklet);
int32_t fb_gfx_sac_block_offset(int32_t is_vert, int32_t px, int32_t py);
int32_t fb_gfx_sac_can_anchor(int32_t pref_on, int32_t disabled, int32_t is_auto, int32_t block_off, int32_t has_persp);
int32_t fb_gfx_sac_heuristic_should_disable(uint32_t count, uint32_t max_cnt, uint32_t limit, double avg_abs, double min_avg);
int32_t fb_gfx_sac_timeout_expired(double timeout_ms, double elapsed_ms);
int32_t fb_gfx_sac_should_skip_reset(int32_t is_applying, int32_t apz_in_prog);
int32_t fb_gfx_svginf_is_invisible(int32_t is_visible, float opacity, int32_t can_opt);
int32_t fb_gfx_svginf_native_dim_invalid(int32_t nw, int32_t nh);
int32_t fb_gfx_svginf_skip_transparent(int32_t is_vis, int32_t is_trans, int32_t can_opt);
int32_t fb_gfx_svginf_need_blend_group(float opacity, int32_t has_mix);
int32_t fb_gfx_svginf_need_sync_decode(int32_t force_sync, int32_t style_sync);
int32_t fb_gfx_fsf_legend_border_off(int32_t start_m, int32_t leg_b, int32_t border);
int32_t fb_gfx_fsf_clamp_border_off(int32_t off, int32_t start_m, int32_t leg_b, int32_t end_m, int32_t border);
int32_t fb_gfx_fsf_legend_clip_h(int32_t leg_h, int32_t border_top);
int32_t fb_gfx_fsf_intrinsic_max(int32_t leg_w, int32_t content_w);
int32_t fb_gfx_fsf_should_paint(int32_t is_ovf, int32_t is_vis);
/* Wave 39 gfx/image/layout zero-alloc O(1) Pure-Blood exports (952..1001 -> 1001 total) */
int32_t fb_gfx_skc_clamp_to_8(int32_t a);
int32_t fb_gfx_skc_round_shift(int32_t accum, int32_t shift_bits);
int32_t fb_gfx_skc_premul_alpha(int32_t alpha, int32_t r, int32_t g, int32_t b);
float fb_gfx_skc_clamped_scale(float scale);
int32_t fb_gfx_skc_filter_count_invalid(int32_t count);
int32_t fb_gfx_skc_reserve_invalid(int32_t dst_size, int32_t filter_val_cnt, int32_t max_allowed);
int32_t fb_gfx_prec_is_uniform_scale(float m11, float m12, float m21, float m22);
int32_t fb_gfx_prec_is_full_circle_angle(double start, double end_ang);
int32_t fb_gfx_prec_axis_aligned(float dx, float dy);
int32_t fb_gfx_prec_axis_orthogonal(float ax, float ay, float bx, float by);
int32_t fb_gfx_prec_rect_lossless(float x, float y, float w, float h, float right, float bottom);
int32_t fb_gfx_sffc_use_subpixel(int32_t force_disabled, int32_t aa_is_none, int32_t is_scalable, int32_t hint_none_or_light, int32_t force_enabled);
int32_t fb_gfx_sffc_may_use_bitmaps(int32_t has_embedded, int32_t is_scalable);
int32_t fb_gfx_sffc_allow_bitmaps_pre(int32_t aa, int32_t has_bitmap, int32_t hinting);
int32_t fb_gfx_sffc_allow_bitmaps_outline(int32_t is_outline, int32_t is_scalable);
int32_t fb_gfx_sffc_is_subpixel_rgba(int32_t is_rgb, int32_t is_bgr, int32_t is_vrgb, int32_t is_vbgr);
int32_t fb_gfx_pbp_can_create_ipc(int32_t has_kc, int32_t has_fwd, int32_t ipc_open);
uint32_t fb_gfx_pbp_alloc_flags(uint32_t base, int32_t read_freq, int32_t use_remote, uint32_t no_accel, uint32_t force_remote);
int32_t fb_gfx_pbp_need_unlock(int32_t has_dt);
uint32_t fb_gfx_pbp_max_textures_inc(uint32_t cur, int32_t triple_buf);
int32_t fb_gfx_pbp_at_max_textures(uint64_t len, uint64_t max_allowed);
int32_t fb_gfx_sgl_need_state_change(int32_t new_state, int32_t old_state);
int32_t fb_gfx_sgl_same_fb(uint32_t read_fb, uint32_t draw_fb);
int32_t fb_gfx_sgl_fb_complete(uint32_t status, uint32_t complete_val);
int32_t fb_gfx_sgl_pack_row_len_needed(int32_t width, int32_t stride);
int32_t fb_gfx_sgl_pack_row_len(int32_t stride);
int32_t fb_gfx_btls_is_dirty(int32_t val, int32_t unknown);
int32_t fb_gfx_btls_pref_select(int32_t computing_size, int32_t pct_expand, int32_t pref);
int32_t fb_gfx_btls_box_offset(int32_t is_content_box, int32_t padding, int32_t border);
int32_t fb_gfx_btls_quirk_nowrap_min(int32_t is_cell, int32_t c, int32_t min_c, int32_t is_quirks, int32_t has_nowrap);
int32_t fb_gfx_btls_col_needs_group(int32_t min_c, int32_t pref_c, float pref_pct);
float fb_gfx_trm_clamp_dur(float ms);
int32_t fb_gfx_trm_skip_zero(float delay, float dur);
double fb_gfx_trm_reverse_portion(double cur_portion, double rev_portion);
float fb_gfx_trm_scale_neg_delay(float delay, int32_t is_finite, double portion);
float fb_gfx_trm_scale_dur(float dur, int32_t is_finite, double portion);
int32_t fb_gfx_trm_is_simple_effect(uint64_t prop_len, uint64_t seg_len, int32_t prop_eq);
int32_t fb_gfx_tlm_should_destroy(int32_t has_style, int32_t is_display_none);
int32_t fb_gfx_tlm_both_missing(int32_t has_scroll, int32_t has_view);
int32_t fb_gfx_tlm_pick_scroll(int32_t cmp);
int32_t fb_gfx_tlm_scope_empty(uint64_t len);
int32_t fb_gfx_anm_should_stop(int32_t has_style, int32_t display_anim_on, int32_t is_display_none);
int32_t fb_gfx_anm_timeline_changed(int32_t ptr_eq, int32_t name_eq);
int32_t fb_gfx_anm_should_defer(int32_t has_deferred_set, int32_t has_new, int32_t is_unresolved);
int32_t fb_gfx_anm_has_deferred_work(int32_t has_pending, int32_t deferred_empty);
int32_t fb_gfx_vidf_is_rot_90_270(int32_t deg);
double fb_gfx_vidf_rot_origin_x(double w, double h, int32_t deg);
double fb_gfx_vidf_rot_origin_y(double w, double h, int32_t deg);
double fb_gfx_vidf_angle_rad(int32_t deg);
int32_t fb_gfx_vidf_hide_poster(int32_t played_or_seeked, int32_t has_video_data, int32_t has_container, int32_t has_cur_img);
/* Wave 40 gfx/image/layout zero-alloc O(1) Pure-Blood exports (1002..1051 -> 1,051 total) */
int32_t fb_gfx_mml_check_var(int32_t var_val, int32_t normal, int32_t stretched);
int32_t fb_gfx_mml_ascii_upper_base(uint32_t ch);
int32_t fb_gfx_mml_ascii_lower_base(uint32_t ch, uint32_t lower_off);
int32_t fb_gfx_mml_ascii_digit_base(uint32_t ch);
int32_t fb_gfx_mml_greek_upper_base(uint32_t ch);
int32_t fb_gfx_mml_greek_lower_base(uint32_t ch, uint32_t lower_off);
int32_t fb_gfx_mml_is_arabic_block(uint32_t ch);
uint8_t fb_gfx_mml_ssty_level(float scaling, float mult);
int32_t fb_gfx_fac_size_nonpos(int32_t w, int32_t h);
int32_t fb_gfx_fac_exceeds_extent(int32_t w, int32_t h, int32_t limit);
int32_t fb_gfx_fac_exceeds_alloc(int32_t alloc_limit, int32_t num_bytes);
int32_t fb_gfx_fac_use_cfg_limits(int32_t has_cfg);
int32_t fb_gfx_fac_can_create_pb(int32_t is_skia, int32_t is_webgl, int32_t is_rec);
uint32_t fb_gfx_dts_grad_shift(float first_off);
uint32_t fb_gfx_dts_grad_count(uint32_t num_stops, float first_off, float last_off);
int32_t fb_gfx_dts_need_pre_stop(float first_off);
int32_t fb_gfx_dts_need_post_stop(float last_off);
int32_t fb_gfx_dts_skip_rgbx_write(int32_t is_bgrx, int32_t is_empty);
int32_t fb_gfx_dts_has_surf(int32_t has_surf);
int32_t fb_gfx_imgc_rect_invalid(int32_t is_empty, int32_t x, int32_t y);
int32_t fb_gfx_imgc_addr_size_ok(int32_t is_valid, int32_t is_empty, int32_t has_end, int32_t end_w, int32_t w, int32_t end_h, int32_t h);
int32_t fb_gfx_imgc_recycle_mismatch(int32_t is_empty, uint32_t sz, uint32_t rec_sz);
int32_t fb_gfx_imgc_get_buf_miss(int32_t is_empty, uint32_t sz, uint32_t rec_sz);
int32_t fb_gfx_imgc_has_open_client(int32_t has_client, int32_t ipc_open);
int32_t fb_gfx_imgc_sdb_invalid(int32_t stride_none, int32_t len_none);
int32_t fb_gfx_rimg_init_ok(int32_t initialized, int32_t has_err);
int32_t fb_gfx_rimg_should_lock(int32_t discardable);
int32_t fb_gfx_rimg_need_notify(int32_t dirty_empty, int32_t advanced);
uint64_t fb_gfx_rimg_native_sizes_len(int32_t has_err, int32_t has_size, int32_t is_empty, uint64_t len);
int32_t fb_gfx_rimg_res_mismatch(float rx, float ry);
int32_t fb_gfx_rimg_init_flag(uint32_t flags, uint32_t mask);
int32_t fb_gfx_vimg_honor_inval(int32_t honoring, int32_t ignore);
int32_t fb_gfx_vimg_frame_destroying(int32_t has_frame, int32_t is_destroying);
double fb_gfx_vimg_scale_ratio(int32_t dst_dim, float vp_dim);
int32_t fb_gfx_vimg_need_async(int32_t sync_flag);
int32_t fb_gfx_vimg_need_hq(int32_t hq_flag);
int32_t fb_gfx_trf_clamp_nonneg(int32_t val);
int32_t fb_gfx_trf_fixup_size(int32_t avail, int32_t bp);
int32_t fb_gfx_trf_fixed_bsize_upd(int32_t has_fixed, int32_t cur, int32_t next_val);
int32_t fb_gfx_trf_pct_bsize_upd(int32_t has_pct, int32_t cur, int32_t next_val, int32_t force);
int32_t fb_gfx_trf_is_append_insert(int32_t is_empty, int32_t has_prev, int32_t has_next);
int32_t fb_gfx_fsel_idx_offset(int32_t sel_type);
int32_t fb_gfx_fsel_limiter_match(int32_t same_self, int32_t same_parent);
int32_t fb_gfx_fsel_single_range_skip(uint64_t range_len);
int32_t fb_gfx_fsel_clear_generated(int32_t user_init, int32_t multi_sel);
int32_t fb_gfx_fsel_in_ancestor(int32_t has_limiter, int32_t is_desc);
uint64_t fb_gfx_gssc_round_up_page(uint64_t len, uint64_t page_size);
int32_t fb_gfx_gssc_is_ua_origin(int32_t is_ua);
uint64_t fb_gfx_gssc_addr_offset(uint64_t base_addr, uint64_t offset);
int32_t fb_gfx_gssc_skip_unshared(int32_t is_not_shared);
/* Wave 41 gfx/image/layout zero-alloc O(1) Pure-Blood exports (1052..1101 -> 1,101 total) */
int32_t fb_gfx_crot_angle_invalid(int32_t matches_angle);
int32_t fb_gfx_crot_axis_invalid(int32_t matches_num);
int32_t fb_gfx_crot_is_2d(int32_t is_2d);
double fb_gfx_crot_axis_val(int32_t is_2d, double axis_val, double fallback);
int32_t fb_gfx_crot_need_prefix_3d(int32_t is_2d);
int32_t fb_gfx_cmv_is_sum(int32_t t, int32_t sum_t);
int32_t fb_gfx_cmv_is_product(int32_t t, int32_t prod_t);
int32_t fb_gfx_cmv_is_negate(int32_t t, int32_t neg_t);
int32_t fb_gfx_cmv_is_invert(int32_t t, int32_t inv_t);
int32_t fb_gfx_cmv_is_min(int32_t t, int32_t min_t);
int32_t fb_gfx_cmv_is_max(int32_t t, int32_t max_t);
int32_t fb_gfx_cmv_is_clamp(int32_t t, int32_t clamp_t);
int32_t fb_gfx_ufft_file_size_invalid(int64_t sz);
int32_t fb_gfx_ufft_can_read_vars(int32_t has_face, int32_t has_mm_flag);
float fb_gfx_ufft_coord_to_float(int32_t fixed_coord);
int32_t fb_gfx_ufft_float_to_fixed(float val);
int32_t fb_gfx_ufft_var_changed(int32_t cur, int32_t def_val);
int32_t fb_gfx_pskia_is_winding(int32_t fill_rule, int32_t winding);
int32_t fb_gfx_pskia_need_moveto(int32_t point_cnt);
int32_t fb_gfx_pskia_path_unusable(int32_t is_finite);
uint64_t fb_gfx_pskia_quad_vec_len(int32_t pow2);
int32_t fb_gfx_pskia_need_shrink_quads(int32_t num_quads, int32_t pow2);
int32_t fb_gfx_pskia_is_empty(uint32_t seg_masks);
int32_t fb_gfx_rbth_is_yuv420(int32_t fmt, int32_t yuv_fmt);
uint64_t fb_gfx_rbth_plane_count(int32_t is_ycbcr);
int32_t fb_gfx_rbth_buf_size(int32_t stride, int32_t height);
int32_t fb_gfx_rbth_need_ycbcr_depth(int32_t is_ycbcr);
int32_t fb_gfx_rbth_is_locked(int32_t locked);
int32_t fb_gfx_rbth_has_buffer(int32_t has_buf);
int32_t fb_gfx_rthw_has_host(int32_t has_host);
int32_t fb_gfx_rthw_has_swgl(int32_t has_swgl);
uint64_t fb_gfx_rthw_plane_count(int32_t has_swgl, uint64_t inner_cnt);
int32_t fb_gfx_rthw_is_sw_video(int32_t has_host, int32_t is_sw);
int32_t fb_gfx_cmp_id_invalid(uint32_t id);
int32_t fb_gfx_cmp_already_init(uint32_t cur_id);
int32_t fb_gfx_cmp_can_alloc_webgl(int32_t allow_webgl);
int32_t fb_gfx_cmp_can_alloc_webgpu(int32_t allow_webgpu, int32_t pref_on);
int32_t fb_gfx_cmp_can_alloc_canvas(int32_t use_accel, uint32_t id);
int32_t fb_gfx_cmp_manager_match(int32_t cid_eq, int32_t mid_eq);
int32_t fb_gfx_cmc_should_cleanup(int32_t has_cc, int32_t should_clean);
int32_t fb_gfx_cmc_can_get_canvas(int32_t blocked, int32_t active);
int32_t fb_gfx_cmc_snap_size_invalid(uint32_t sx, uint32_t sy, uint32_t max_i32);
int32_t fb_gfx_cmc_snap_len_mismatch(int32_t valid, uint64_t len, uint64_t map_sz);
int32_t fb_gfx_cmc_snap_is_bgrx(int32_t is_opaque);
int32_t fb_gfx_cmc_snap_op_mode(int32_t yflip, int32_t premul);
int32_t fb_gfx_gph_can_handle_ready(int32_t shutdown_req, int32_t in_waiting);
int32_t fb_gfx_gph_is_complete(int32_t in_complete);
int32_t fb_gfx_gph_timeout_ms(int32_t pref_ms, int32_t has_dbg_child, int32_t has_dbg_pause);
int32_t fb_gfx_gph_is_connected(int32_t in_connected);
int32_t fb_gfx_gph_notify_listener(int32_t has_listener);
/* Wave 42 gfx/image/layout zero-alloc O(1) Pure-Blood exports (1102..1151 -> 1,151 total) */
int32_t fb_gfx_stm_break_stroke_cycle(int32_t is_stroke_or_border, int32_t has_non_scaling);
double fb_gfx_stm_accum_rotate_scale(double theta, double sin_theta, double sin_theta_coeff);
double fb_gfx_stm_clamp_unit(double w);
int32_t fb_gfx_stm_is_cached(int32_t cached);
int32_t fb_gfx_stm_is_svg_frame(int32_t is_svg);
int32_t fb_gfx_stm_translate_dim_ok(int32_t has_ref, int32_t is_empty);
double fb_gfx_mpu_sides_dist(double b, double b_prime, double sint, double cost, double eps);
float fb_gfx_mpu_ray_contain_dist(float used_dist, float ref_len);
double fb_gfx_mpu_ray_corner_hypot(double h, double v);
float fb_gfx_mpu_pick_max_side(float w, float h);
int32_t fb_gfx_mpu_offset_path_none(int32_t is_none);
int32_t fb_gfx_mpu_no_anchor_adj(int32_t is_svg, int32_t is_vb_or_bb);
int32_t fb_gfx_gctx_snap_matrix_ok(double m11, double m22, double m12, double m21, double eps);
int32_t fb_gfx_gctx_axis_aligned_quad(double p1x, double p1y, double p2x, double p2y, double p3x, double p3y);
double fb_gfx_gctx_snap_round(double v);
int32_t fb_gfx_gctx_is_op_source(int32_t is_source);
int32_t fb_gfx_gctx_is_wr_text(int32_t is_wr_text);
int32_t fb_gfx_gctx_has_dash(uint64_t dash_len);
float fb_gfx_mvm_clamp_zoom(float zoom, float min_z, float max_z);
float fb_gfx_mvm_scale_zoom_width(float zoom, float disp_ratio, float new_w, float old_w);
float fb_gfx_mvm_restore_width_ratio(int32_t comp_w, int32_t restore_w);
int32_t fb_gfx_mvm_intrinsic_empty(int32_t is_empty);
int32_t fb_gfx_mvm_save_restore_res(int32_t painted, int32_t is_restore_origin, int32_t is_test_origin);
int32_t fb_gfx_mvm_initial_on_meta(int32_t painted, int32_t is_loading);
int32_t fb_gfx_crt_is_cjk_char(uint16_t ch);
int32_t fb_gfx_crt_clip_overflow(int32_t pos, int32_t size, int32_t clip_pos, int32_t clip_size);
int32_t fb_gfx_crt_bidi_ind_size(int32_t caret_w, int32_t min_px);
int32_t fb_gfx_crt_inline_dir_off(int32_t rev_match, int32_t sideways_l, int32_t is_bidi_ltr, int32_t caret_w);
int32_t fb_gfx_crt_is_visible(int32_t vis, uint32_t hide_cnt);
int32_t fb_gfx_crt_rtl_offset(int32_t offset, int32_t is_rtl, int32_t caret_w);
int32_t fb_gfx_imgf_aligned_stride(int32_t width, int32_t bpp);
int32_t fb_gfx_imgf_refresh_clamp(int32_t def_ms);
int32_t fb_gfx_imgf_wait_interval(int32_t refresh_ms);
int32_t fb_gfx_imgf_is_argb_xrgb(int32_t is_argb, int32_t is_xrgb);
uint32_t fb_gfx_imgf_buf_word_len(int32_t stride, int32_t height);
int32_t fb_gfx_jpgd_embeddable_cs(int32_t prec, int32_t arith_code, int32_t is_gray, int32_t is_ycbcr);
int32_t fb_gfx_jpgd_force_done(int32_t not_done, int32_t not_sink, int32_t not_err, int32_t not_meta);
int32_t fb_gfx_jpgd_is_recoverable(int32_t is_illegal_val);
uint64_t fb_gfx_jpgd_max_mem(uint64_t cap, uint64_t long_max);
int32_t fb_gfx_jpgd_want_frame_cnt(int32_t wants);
int32_t fb_gfx_cnv_all_numbers(int32_t valid, int32_t has_non_num);
int32_t fb_gfx_cnv_one_non_number(int32_t valid, int32_t has_non_num);
double fb_gfx_cnv_mul_accum(double acc, double val);
int32_t fb_gfx_cnv_unit_mismatch(int32_t same_unit);
int32_t fb_gfx_cnv_is_unit_val(int32_t is_unit);
int32_t fb_gfx_trt_hyphen_break(int32_t prev_hyphen, int32_t is_alnum);
int32_t fb_gfx_trt_prev_hyphen(int32_t is_hyphen, uint32_t pos, int32_t prev_alnum);
int32_t fb_gfx_trt_copy_simple(int32_t is_simple, uint64_t glyph_len);
int32_t fb_gfx_trt_merge_at_end(uint32_t offset, uint32_t dest_len);
int32_t fb_gfx_trt_need_letter_space(uint64_t glyph_len, int32_t all_nonzero);
uint32_t fb_gfx_fmg_orient_key(int32_t m11_zero, int32_t m12_neg, int32_t m21_neg, int32_t m11_neg, int32_t m22_neg);
uint32_t fb_gfx_fmg_hex_digit(uint32_t ch, uint32_t shift);
int32_t fb_gfx_fmg_glyph_box_width(uint32_t ch);
int32_t fb_gfx_fmg_min_box_width(uint32_t ch);
int32_t fb_gfx_fmg_fits_digits(uint32_t ch, double rect_w, double rect_h);
int32_t fb_gfx_fmg_int_scale(double rect_w, double rect_h, double box_w, double box_h);
uint32_t fb_gfx_cnm_bidi_mark(int32_t is_rtl);
int32_t fb_gfx_cnm_need_bidi_marks(int32_t is_bidi_rtl, int32_t is_text_rtl);
int32_t fb_gfx_cnm_uninit_inc_val(int32_t is_reversed);
int32_t fb_gfx_cnm_negate_inc(int32_t val);
int32_t fb_gfx_cnm_has_counters(int32_t inc_empty, int32_t reset_empty, int32_t set_empty);
int32_t fb_gfx_cnm_requires_list_item_inc(int32_t is_list_item, int32_t is_anon_box);
double fb_gfx_cpp_clamp_scale(double scale, double min_scale);
int32_t fb_gfx_cpp_size_invalid(int32_t w, int32_t h, int32_t size_ok);
uint32_t fb_gfx_cpp_render_doc_flags(int32_t draw_view, int32_t reset_scroll, int32_t hq_scale, int32_t for_print);
int32_t fb_gfx_cpp_frag_is_empty(int32_t has_data, uint64_t len, int32_t w, int32_t h);
int32_t fb_gfx_cpp_invalid_frag(uint32_t pending, int32_t contains, int32_t is_empty);
int32_t fb_gfx_cpp_cannot_resolve(int32_t is_cleared, uint32_t pending);
uint64_t fb_gfx_m2d_ring_next(uint64_t next_entry, uint64_t max_entries);
uint64_t fb_gfx_m2d_ring_prev(uint64_t offset, uint64_t max_entries);
int32_t fb_gfx_m2d_size_valid(int32_t w, int32_t h);
int32_t fb_gfx_m2d_stride(int32_t w, int32_t bpp);
int32_t fb_gfx_m2d_output_ok(uint64_t out_len, int32_t h, int32_t stride);
int32_t fb_gfx_m2d_index_offset_ok(uint64_t index_offset, uint64_t blob_len, uint64_t footer_size);
int32_t fb_gfx_icu_pos_or_default(int32_t val, int32_t def_val);
int32_t fb_gfx_icu_path_len(int32_t spec_len, int32_t scheme_len, int32_t qmark_pos);
int32_t fb_gfx_icu_path_too_short(int32_t path_len);
int32_t fb_gfx_icu_fname_too_long(uint64_t fname_len, uint64_t max_len);
int32_t fb_gfx_icu_dark_flag(int32_t dark_val);
uint64_t fb_gfx_par_bitmap_words(uint64_t bits);
uint64_t fb_gfx_par_align_up(uint64_t size, uint64_t align);
uint64_t fb_gfx_par_page_owner_idx(uint64_t ptr_addr, uint64_t sb_addr, uint64_t gran);
uint64_t fb_gfx_par_superblock_addr(uint64_t ptr_addr, uint64_t sb_size);
uint64_t fb_gfx_par_slab_slots(uint64_t slab_size, uint64_t entry_size);
uint64_t fb_gfx_par_max_entry_size(uint64_t sb_size, uint64_t page_size, uint64_t min_slots);
int32_t fb_gfx_mme_round_up_px(int32_t val, int32_t one_px);
int32_t fb_gfx_mme_rule_thickness_clamp(int32_t thickness, int32_t one_px);
int32_t fb_gfx_mme_circle_pad(int32_t extent);
int32_t fb_gfx_mme_skip_notation(int32_t is_visible, int32_t rect_empty, int32_t thickness);
double fb_gfx_mme_arrow_scale(double w, double h, double head_size, double stroke_w);
int32_t fb_gfx_iml_skip_async_decode(uint32_t status, uint32_t frame_complete_flag, uint32_t error_flag);
int32_t fb_gfx_iml_sorted_found(uint64_t index, int32_t eq_prev);
int32_t fb_gfx_iml_effective_cors_anon(int32_t mode_is_none, int32_t is_resource_scheme);
int32_t fb_gfx_iml_render_no_images(uint32_t flags, uint32_t flag_mask);
int32_t fb_gfx_iml_unblock_on_error(uint32_t status, uint32_t error_flag);
int32_t fb_gfx_ffi_load_state_status(int32_t load_state);
int32_t fb_gfx_ffi_skip_load(int32_t is_buffer_source, int32_t is_unloaded);
int32_t fb_gfx_ffi_status_regresses(int32_t new_status, int32_t cur_status);
int32_t fb_gfx_ffi_keep_owner_alive(int32_t is_loading, int32_t has_parent);
int32_t fb_gfx_ffi_full_unicode_range(uint64_t len, uint32_t start, uint32_t end);
int32_t fb_gfx_gmu_is_2d_point(double z, double w);
int32_t fb_gfx_gmu_same_root_or_disjoint(int32_t same_root, int32_t diff_top);
int32_t fb_gfx_gmu_can_skip_origin_check(int32_t same_doc, int32_t is_system);
int32_t fb_gfx_gmu_same_browsing_ctx(int32_t same_pc, int32_t is_system, int32_t same_top);
double fb_gfx_gmu_ld2css_ratio(int32_t au_per_dev_px, int32_t au_per_css_px);
int32_t fb_gfx_sbf_reserved_space(int32_t is_slider, int32_t consumed, int32_t inset_start, int32_t inset_end);
int32_t fb_gfx_sbf_avail_minus_reserved(int32_t total, int32_t reserved);
uint32_t fb_gfx_sbf_btn_key_flags(int32_t is_vert, int32_t is_bottom, int32_t is_down);
int32_t fb_gfx_sbf_state_changed(int32_t cur, int32_t next);
int32_t fb_gfx_sbf_has_arrow(int32_t buttons, int32_t arrow_flag);
int32_t fb_gfx_trc_align_resolve(int32_t is_start, int32_t is_end, int32_t is_rtl);
uint32_t fb_gfx_trc_crop_style(int32_t attr_idx);
int32_t fb_gfx_trc_can_be_last_vis(int32_t is_cycler, int32_t width);
int32_t fb_gfx_trc_is_checkbox(int32_t attr_idx);
int32_t fb_gfx_trc_index_matches(int32_t col_idx, uint32_t target_idx);
uint32_t fb_gfx_grs_lang_tag_trim(uint32_t tag);
int32_t fb_gfx_grs_lang_char_ok(uint32_t ch);
int32_t fb_gfx_grs_lang_len_ok(int32_t len);
int32_t fb_gfx_grs_is_surrogate_pair(uint32_t hi, uint32_t lo);
int32_t fb_gfx_grs_glyph_count_ok(uint32_t glyph_start, uint32_t glyph_end);
int32_t fb_gfx_rog_need_full_render(int32_t req_full, int32_t partial_present, int32_t has_readback, int32_t prof_enabled);
int32_t fb_gfx_rog_trim_flags(uint32_t trim_mode);
uint64_t fb_gfx_rog_swapchain_bytes(int32_t w, int32_t h, int32_t bpp, int32_t triple_buf);
int32_t fb_gfx_rog_accum_rasterized(int32_t prev, int32_t did_rast);
int32_t fb_gfx_rog_can_record(int32_t has_recorder, int32_t has_renderer, int32_t has_info);
int32_t fb_gfx_ach_move_is_large(int32_t dx, int32_t dy, double threshold);
int32_t fb_gfx_ach_active_touch_id(int32_t active_id, int32_t invalid_id, int32_t fallback_id);
int32_t fb_gfx_ach_should_set_input_src(int32_t is_down, int32_t is_up, int32_t is_click, int32_t is_dbl, int32_t is_long);
int32_t fb_gfx_ach_touch_matches(int32_t touch_id, int32_t target_id);
int32_t fb_gfx_ach_should_drag(int32_t is_real, int32_t is_large);
uint32_t fb_gfx_mms_script_inc(int32_t is_first_child, int32_t is_mprescripts);
int32_t fb_gfx_mms_sup_style(int32_t math_depth, int32_t is_normal_style, int32_t compressed);
int32_t fb_gfx_mms_clamp_positive_shift(int32_t shift, int32_t user_shift);
int32_t fb_gfx_mms_min_gap_adjust(int32_t gap, int32_t min_gap);
int32_t fb_gfx_mms_invalid_child_count(int32_t count, int32_t is_msub_or_msup, int32_t is_msubsup);
int32_t fb_gfx_xtl_within_tolerance(int32_t old_x, int32_t old_y, int32_t new_x, int32_t new_y, int32_t tol);
int32_t fb_gfx_xtl_hide_on_keydown(int32_t pref, int32_t is_modifier);
int32_t fb_gfx_xtl_should_open_or_replace(int32_t has_tooltip, int32_t shown_once, int32_t same_target);
int32_t fb_gfx_xtl_tree_cell_changed(int32_t row, int32_t last_row, int32_t same_col);
int32_t fb_gfx_xtl_allow_cross_popup(int32_t no_parent, int32_t has_inherit_attr);
int32_t fb_gfx_ffd_bypass_cache(uint32_t load_type, uint32_t bypass_flag, uint32_t def_flags, uint32_t req_bypass_flag);
int32_t fb_gfx_ffd_allow_clone_copy(int32_t is_system, int32_t is_pdfjs);
int32_t fb_gfx_ffd_rule_modified(uint64_t idx, uint64_t new_len);
int32_t fb_gfx_ffd_need_local_rebuild(int32_t local_used, int32_t rebuild_local);
int32_t fb_gfx_ffd_might_have_pending(int32_t ps_pending, int32_t did_dcl, int32_t has_css_pending);
int32_t fb_gfx_rbc_allow_line_break(int32_t suppressed, int32_t ws_can_wrap);
int32_t fb_gfx_rbc_allow_initial_break(int32_t allow_base, int32_t is_breakable);
int32_t fb_gfx_rbc_break_before_col(uint32_t col_idx, int32_t allow_line, int32_t allow_init);
int32_t fb_gfx_rbc_container_break_before(uint32_t col_idx, int32_t allow_line);
int32_t fb_gfx_rbc_clamp_delta_isize(int32_t icoord, int32_t cur_icoord);
int32_t fb_gfx_ffsi_reset_family_name(int32_t cur_empty, int32_t names_equal);
int32_t fb_gfx_ffsi_use_origin_principal(int32_t is_user, int32_t is_ua);
int32_t fb_gfx_ffsi_has_next_entry(uint64_t i, uint64_t len);
int32_t fb_gfx_ffsi_can_add_face(int32_t already_in, int32_t has_rule);
int32_t fb_gfx_ffsi_clear_noop(int32_t is_empty);
int32_t fb_gfx_trs_range_count(int32_t min_v, int32_t max_v);
int32_t fb_gfx_trs_range_contains(int32_t idx, int32_t min_v, int32_t max_v);
int32_t fb_gfx_trs_resolve_pivot(int32_t start_idx, int32_t pivot, int32_t cur_idx, int32_t end_idx);
int32_t fb_gfx_trs_single_blocks_range(int32_t has_range, int32_t start_idx, int32_t end_idx, int32_t is_single);
int32_t fb_gfx_trs_select_all_skip(int32_t row_count, int32_t is_single);
int32_t fb_gfx_mmu_subsup_display(int32_t movable_limits, int32_t is_compact);
int32_t fb_gfx_mmu_should_inc_script(int32_t is_accent, int32_t subsup_display);
int32_t fb_gfx_mmu_script_empty(int32_t ascent, int32_t descent, int32_t margin_tb);
int32_t fb_gfx_mmu_accent_delta(int32_t rule_thick, int32_t one_px);
int32_t fb_gfx_mmu_need_dtls(int32_t has_over, int32_t accent_over, int32_t movable_limits);
uint32_t fb_gfx_rcp_max_update_rects(int32_t pref_val);
int32_t fb_gfx_rcp_skip_ctx_lost(int32_t has_gl, int32_t force_chk, int32_t has_robust);
int32_t fb_gfx_rcp_reset_reason_code(uint32_t status, uint32_t no_err, uint32_t innocent, uint32_t purged, uint32_t guilty, uint32_t unknown);
int32_t fb_gfx_rcp_is_headless_sw(int32_t has_delegate, int32_t is_headless);
int32_t fb_gfx_rcp_need_robustness_chk(int32_t force_chk, int32_t has_robust);
int32_t fb_gfx_gpc_already_ready(int32_t gpu_ready, int32_t force_sync);
int32_t fb_gfx_gpc_can_gen_minidump(int32_t has_reporter, uint32_t num_created);
int32_t fb_gfx_gpc_can_del_minidump(int32_t has_reporter, int32_t created);
int32_t fb_gfx_gpc_should_launch_vr(int32_t vr_proc_enabled, int32_t vr_enabled);
int32_t fb_gfx_gpc_is_abnormal_abort(int32_t is_abnormal, int32_t unexpected_shutdown, int32_t killed_for_test);
int32_t fb_gfx_rgn_simplify_skip(uint32_t num_rects, uint32_t max_rects);
int32_t fb_gfx_rgn_area_within_thresh(uint32_t area, uint32_t threshold);
int32_t fb_gfx_rgn_edge_state_transition(int32_t old_state, int32_t top_pos, int32_t bottom_pos, int32_t top_is_left, int32_t bot_is_left);
uint64_t fb_gfx_rgn_band_area_add(uint64_t acc, int32_t right, int32_t left, uint32_t height);
int32_t fb_gfx_rgn_same_app_units(int32_t from_app, int32_t to_app);
int32_t fb_gfx_imr_insecure_redirect(int32_t is_https, int32_t is_chrome, int32_t is_local);
int32_t fb_gfx_imr_can_reuse(int32_t same_load_id, uint64_t req_win_id, uint64_t doc_win_id);
int32_t fb_gfx_imr_should_cancel_load(uint32_t progress, uint32_t last_part_flag, int32_t failed_status);
uint32_t fb_gfx_imr_new_boost_cats(uint32_t requested, uint32_t category);
int32_t fb_gfx_imr_boost_delta(uint32_t new_cats, uint32_t f_init, uint32_t f_style, uint32_t f_size, uint32_t f_display, int32_t prio_high);
int32_t fb_gfx_irp_can_cancel(int32_t canceled, int32_t cancelable);
int32_t fb_gfx_irp_cancel_forget_skip(int32_t canceled, int32_t has_listener);
int32_t fb_gfx_irp_can_add_loadgroup(int32_t in_group, int32_t has_group);
int32_t fb_gfx_irp_should_skip_remove_lg(int32_t in_group, int32_t has_group);
uint32_t fb_gfx_irp_dec_anim_count(uint32_t count);
int32_t fb_gfx_inl_peek_flip_offset(int32_t is_forward, int32_t start_offset);
int32_t fb_gfx_inl_ibsplit_empty(int32_t have_start, int32_t non_first, int32_t have_end, int32_t non_last);
int32_t fb_gfx_inl_use_start_edge(int32_t has_prev_cont, int32_t non_first_ib, int32_t bdb_clone);
int32_t fb_gfx_inl_reflow_done(int32_t is_inline_break, int32_t first_letter_ok, int32_t is_incomplete);
int32_t fb_gfx_inl_disable_neg_margin(int32_t has_neg_margin, int32_t is_incomplete, int32_t bdb_clone, int32_t can_wrap, int32_t span_isize, int32_t avail_isize);
int32_t fb_gfx_ani_discard_empty_id(int32_t is_empty, uint64_t anim_id);
int32_t fb_gfx_ani_can_async_rate(int32_t is_nan, int32_t has_start, int32_t origin_null, int32_t not_playing);
int32_t fb_gfx_ani_can_resolve_start(int32_t has_start, int32_t origin_null, int32_t not_playing);
int32_t fb_gfx_ani_clear_noop(int32_t anims_empty, int32_t data_empty);
int32_t fb_gfx_ani_needs_last_cont(int32_t is_first_cont);
int32_t fb_gfx_rdl_edge_ratio_exceeded(int32_t keep_linked, int32_t init_dag, uint64_t pred_len, uint64_t nodes_len);
int32_t fb_gfx_rdl_should_invalidate_img(int32_t has_deleted, int32_t can_reuse, int32_t is_modified, uint32_t flags, uint32_t no_images_flag);
int32_t fb_gfx_rdl_keep_agr_parent(int32_t is_stacking, int32_t is_fixed_cb);
int32_t fb_gfx_rdl_can_keep_linked(int32_t parent_keep_linked, int32_t force_descend_vis, int32_t has_force_bit);
int32_t fb_gfx_rdl_use_async_agr(int32_t same_asr, int32_t asr_is_null);
int32_t fb_gfx_apu_top_layer_cmp(uint64_t pos_idx, uint64_t anchor_idx);
int32_t fb_gfx_apu_is_tree_abiding_pseudo(int32_t is_pseudo, int32_t is_before, int32_t is_after, int32_t is_marker);
int32_t fb_gfx_apu_cb_generated_by_elem(int32_t cb_is_null, int32_t is_viewport, int32_t is_icb);
int32_t fb_gfx_apu_depth_too_shallow(uint32_t it_depth, uint32_t pos_cb_depth);
int32_t fb_gfx_apu_scope_matches(int32_t anchor_has_scope, int32_t pos_has_scope, int32_t same_content, int32_t same_scope);
int32_t fb_gfx_sss_affects_default(uint32_t reason, uint32_t mask);
int32_t fb_gfx_sss_rules_changed(int32_t doc_rules, int32_t non_doc_rules);
int32_t fb_gfx_sss_author_disabled_noop(int32_t cur_disabled, int32_t new_disabled);
int32_t fb_gfx_sss_fontset_gen_stale(uint64_t cur_gen, uint64_t cached_gen);
int32_t fb_gfx_sss_lazy_pseudo_cacheable(int32_t has_parent, int32_t is_eager, int32_t has_servo_data, int32_t is_reused);
int32_t fb_gfx_acm_reason_has_flag(int32_t reason, int32_t flag);
int32_t fb_gfx_acm_is_script_reason(int32_t reason, int32_t no_reason, int32_t js_reason);
int32_t fb_gfx_acm_script_should_show(int32_t mode, int32_t always_show, int32_t update_vis, int32_t has_vis_caret);
int32_t fb_gfx_acm_hide_for_input(int32_t hide_pref, uint32_t last_source, uint32_t mouse_src, uint32_t kbd_src, int32_t is_select_all);
int32_t fb_gfx_acm_should_haptic(int32_t pos_changed, int32_t has_active_caret);
int32_t fb_gfx_rtm_skip_recycle(int32_t recycle_enabled, int32_t has_data, int32_t is_dummy);
uint64_t fb_gfx_rtm_recycle_limit(int32_t is_shared);
int32_t fb_gfx_rtm_at_recycle_limit(uint64_t cur_count, int32_t is_shared);
int32_t fb_gfx_rtm_wait_txn_invalid(int32_t is_registered, uint32_t txn_type, uint64_t txn_id);
int32_t fb_gfx_rtm_can_cache_host(int32_t is_d3d10, int32_t is_macos, int32_t is_ahb);
int32_t fb_gfx_ufs_uri_needs_elide(uint32_t uri_len);
uint32_t fb_gfx_ufs_uri_elide_count(uint32_t uri_len);
int32_t fb_gfx_ufs_woff_meta_invalid(uint32_t meta_off, uint32_t meta_comp_len, uint32_t meta_orig_len, uint32_t total_len);
int32_t fb_gfx_ufs_unicode_range_eq(int32_t has_attr_ranges, int32_t has_map, int32_t map_equals);
int32_t fb_gfx_ufs_woff_hdr_too_short(uint32_t total_len, uint32_t hdr_size);
int32_t fb_gfx_ss2_parsing_mode(uint8_t origin_u8, uint8_t ua_val, uint8_t user_val);
int32_t fb_gfx_ss2_set_disabled_noop(int32_t is_readonly, int32_t new_disabled, int32_t cur_disabled);
uint8_t fb_gfx_ss2_clone_clear_mask(uint8_t state_bits, uint8_t clear_mask);
int32_t fb_gfx_ss2_unlink_is_shared(uint64_t sheet_count);
int32_t fb_gfx_ss2_should_gc_unique(uint64_t sheet_count, int32_t has_doc_or_shadow);
int32_t fb_gfx_dpu_res_is_zero(double x_scale, double y_scale);
double fb_gfx_dpu_align_or_default(double align);
int32_t fb_gfx_dpu_use_unit_align(int32_t suppressed, int32_t has_minimal);
int32_t fb_gfx_dpu_pick_rect_data(uint32_t rect_prio, uint32_t margins_prio);
int32_t fb_gfx_dpu_use_empty_margins(int32_t suppressed, int32_t disable_apz, int32_t has_minimal);
uint8_t fb_gfx_csf_normalize_rule_style(uint8_t style_u8, uint8_t inset_val, uint8_t outset_val, uint8_t ridge_val, uint8_t groove_val);
int32_t fb_gfx_csf_clamp_col_count(int32_t is_auto, int32_t count);
int32_t fb_gfx_csf_max_columns_fit(int32_t avail, int32_t gap, int32_t col_isize, int32_t cur_cols);
int32_t fb_gfx_csf_even_col_isize(int32_t avail, int32_t gap, int32_t num_cols);
int32_t fb_gfx_csf_extra_space_per_col(int32_t avail, int32_t col_isize, int32_t gap, int32_t num_cols);
int32_t fb_gfx_siu_using_effects(int32_t has_filters, int32_t has_backdrop, int32_t has_clip_path, int32_t has_mask);
int32_t fb_gfx_siu_skip_bbox_offset(int32_t has_svg_layout_bit);
int32_t fb_gfx_siu_should_snap_offset(int32_t is_svg_frame);
int32_t fb_gfx_siu_use_union_bbox(int32_t union_continuations);
int32_t fb_gfx_siu_skip_source_invalidation(int32_t has_filters, int32_t is_some_invalid);
int32_t fb_gfx_wra_gl_version_ok(int32_t is_core_300, int32_t is_compat_300, int32_t is_gles_300);
int32_t fb_gfx_wra_use_gl_ctx(int32_t has_gl, int32_t has_swgl);
int32_t fb_gfx_wra_rect_max(int32_t coord, int32_t size);
int32_t fb_gfx_wra_low_prio_pool(int32_t is_main_win, int32_t pref_enabled);
int32_t fb_gfx_wra_use_cached_gl_obj(int32_t has_obj, int32_t has_swgl);
int32_t fb_gfx_gpm_is_launching(int32_t has_process, int32_t has_gpu_child);
int32_t fb_gfx_gpm_process_stable(uint32_t attempts, int32_t delta_ms, int32_t min_uptime_ms, int32_t prev_stable);
int32_t fb_gfx_gpm_skip_pref_change(int32_t has_gpu_child, int32_t is_launching);
int32_t fb_gfx_gpm_keep_gpu_with_restart(int32_t allow_restart, int32_t want_restart);
int32_t fb_gfx_gpm_already_connected(int32_t has_process, int32_t is_connected, int32_t has_gpu_child);
int32_t fb_gfx_sou_frame_type_matches(uint32_t actual_type, uint32_t expected_type);
int32_t fb_gfx_sou_skip_batch_remove(int32_t has_batch_state, int32_t is_first);
int32_t fb_gfx_sou_uri_ref_equal(int32_t uri_eq, int32_t ref_eq);
int32_t fb_gfx_sou_observe_needed(int32_t has_target, int32_t in_observer_set);
int32_t fb_gfx_sou_self_descendant_invalid(int32_t same_doc, int32_t is_descendant);
int32_t fb_gfx_rth_should_create_pool(uint32_t pool_size);
int32_t fb_gfx_rth_pool_destroy_noop(int32_t has_pool);
uint32_t fb_gfx_rth_big_stack_size(uint32_t stack_size, int32_t supports_threadsafe_gl);
int32_t fb_gfx_rth_is_same_thread(int32_t has_rt, int32_t same_thread);
int32_t fb_gfx_rth_add_renderer_skip(int32_t has_shutdown);
uint64_t fb_gfx_csm_cyclic_index(int32_t ordinal, uint64_t n);
int64_t fb_gfx_csm_fixed_index(int32_t ordinal, int32_t start, uint64_t len);
int32_t fb_gfx_csm_symbolic_exceeds_limit(uint64_t len, uint64_t symbol_len);
int32_t fb_gfx_csm_hebrew_in_range(int32_t ordinal);
int32_t fb_gfx_csm_hebrew_special_tens(int32_t n3);
int32_t fb_gfx_hbs_fixed_to_int_round(int32_t f);
int64_t fb_gfx_hbs_clamp_hmetric_glyph(uint32_t glyph, uint32_t num_long, uint32_t num_glyphs);
int32_t fb_gfx_hbs_is_bmp_codepoint(uint32_t cp);
int32_t fb_gfx_hbs_is_hyphen_fallback(uint32_t cp);
int32_t fb_gfx_hbs_vert_cmp(uint32_t key, uint16_t elem);
int32_t fb_gfx_sfl_is_null_ptr(uint32_t block_and_offset, uint32_t null_val);
int32_t fb_gfx_sfl_ptr_in_bounds(uint32_t offset, uint64_t size, uint64_t allocated);
int32_t fb_gfx_sfl_simple_face_count_ok(uint32_t count);
uint8_t fb_gfx_sfl_simple_slot(int32_t want_bold, int32_t want_italic, uint8_t bold_mask, uint8_t italic_mask);
int32_t fb_gfx_sfl_dist_order(double dist, double min_dist);
uint8_t fb_gfx_tcv_set_flag(uint8_t flags, uint8_t mask, int32_t enable);
int32_t fb_gfx_tcv_has_flag(uint8_t flags, uint8_t mask);
int32_t fb_gfx_tcv_top_has_next_sibling(int32_t row, uint64_t row_count);
int32_t fb_gfx_tcv_child_has_next_sibling(int32_t row, int32_t last_idx);
int32_t fb_gfx_tcv_parent_valid(int32_t parent_idx);
int32_t fb_gfx_mtb_reject_multi(uint64_t cur_len, int32_t allow_multi);
uint32_t fb_gfx_mtb_line_style_index(uint32_t index, uint32_t list_len);
int32_t fb_gfx_mtb_apply_line(uint32_t index, int32_t has_list);
int32_t fb_gfx_mtb_stop_prop_search(int32_t has_prop, int32_t is_table_frame);
int32_t fb_gfx_mtb_spacing_pos(int32_t index, int32_t count);
int32_t fb_gfx_smu_invalid_node_offset(int32_t has_node, uint32_t offset);
int32_t fb_gfx_smu_no_primary_or_contents(int32_t has_primary, int32_t is_display_contents);
uint32_t fb_gfx_smu_child_index(uint32_t offset, uint32_t num_children, int32_t is_before);
int32_t fb_gfx_smu_bidi_dir_side(int32_t frame_start, int32_t frame_end, uint32_t offset);
int32_t fb_gfx_smu_should_descend(int32_t is_elem, uint32_t child_count, int32_t has_indep_sel);
int32_t fb_gfx_vrm_valid_process(int32_t is_parent, int32_t is_gpu);
int32_t fb_gfx_vrm_dispatch_update(uint8_t state_u8, uint8_t enum_state, uint8_t detect_state);
uint32_t fb_gfx_vrm_want_granular_tasks(int32_t disp_req, int32_t ctrl_req, uint32_t display_id);
int32_t fb_gfx_vrm_should_notify_vsync(int32_t is_active, uint32_t presenting_groups);
int32_t fb_gfx_vrm_should_update_delay(int32_t has_timer, uint32_t optimal_ms, uint32_t cur_ms);
int32_t fb_gfx_dtr_is_positive_radius(double radius);
int32_t fb_gfx_dtr_is_blur_attr(uint32_t index, int32_t is_gauss, int32_t is_dir);
int32_t fb_gfx_dtr_skip_surface_store(int32_t try_add_ok);
double fb_gfx_dtr_blur_std_clamp(double val, double max_val);
int32_t fb_gfx_dtr_should_send_font(int32_t wants_external, int32_t has_user_data);
int32_t fb_gfx_jxl_skip_telemetry(int32_t wants_frame_count, int32_t is_metadata, int32_t is_success);
int32_t fb_gfx_jxl_dims_overflow(uint32_t width, uint32_t height);
int32_t fb_gfx_jxl_loop_count(uint32_t num_loops);
int32_t fb_gfx_jxl_should_flush_partial(int32_t is_waiting, int32_t is_complete, int32_t has_anim, int32_t buf_empty);
int32_t fb_gfx_jxl_scanner_done_exhausted(int32_t is_need_more, uint64_t cur_len, int32_t iter_complete);
int32_t fb_gfx_ftb_clamp_char_size(double ft_size);
double fb_gfx_ftb_clamp_min_size(double size);
int32_t fb_gfx_ftb_strike_better(double dist, double best_dist);
double fb_gfx_ftb_fix_neg_descent(double descent);
int32_t fb_gfx_ftb_use_typo_metrics(uint32_t fs_selection, uint32_t mask, double max_ascent, double max_descent);
int32_t fb_gfx_gpp_should_quit_mismatch(int32_t has_channel, int32_t ids_match);
int32_t fb_gfx_gpp_needs_dispatch_main(int32_t is_main_thread);
int32_t fb_gfx_gpp_use_display_env(int32_t has_display_name, int32_t wayland_enabled);
int32_t fb_gfx_gpp_call_gtk_init_null(int32_t has_display_name, int32_t wayland_enabled);
int32_t fb_gfx_gpp_has_gradient_cache(int32_t use_remote_canvas);
int32_t fb_gfx_rcn_should_recreate_layer(int32_t has_layer, int32_t size_matches);
int32_t fb_gfx_rcn_is_color_opaque(double alpha);
int32_t fb_gfx_rcn_pct_of_window(uint64_t part, uint64_t window_px);
int32_t fb_gfx_rcn_skip_screenshot(int32_t use_native, int32_t profiler_enabled);
uint64_t fb_gfx_rcn_window_px(int32_t width, int32_t height);
int32_t fb_gfx_vdc_gen_current(uint32_t last_gen, uint32_t cur_gen);
int32_t fb_gfx_vdc_is_presenting(uint32_t presenting_groups, uint32_t content_group);
int32_t fb_gfx_vdc_mounted_transition(int32_t last_mounted, int32_t cur_mounted);
int32_t fb_gfx_vdc_should_fire_gamepad(uint32_t api_mode, uint32_t webvr_mode);
uint64_t fb_gfx_vdc_shift_btn_bit(uint64_t bits, uint64_t old_slot, uint64_t new_slot);
int32_t fb_gfx_rcl_to_sampling_linear(uint32_t image_rendering, uint32_t auto_val);
int32_t fb_gfx_rcl_resize_noop(int32_t new_w, int32_t new_h, int32_t old_w, int32_t old_h);
int32_t fb_gfx_rcl_disable_async_ss(int32_t enabled, uint64_t cur_frame, uint64_t last_used);
int32_t fb_gfx_rcl_add_gpu_fence(int32_t is_external, int32_t has_fence, int32_t is_hw_backend);
int32_t fb_gfx_rcl_should_record_frame(int32_t has_snapshotter);
int32_t fb_gfx_rco_pbo_stride(int32_t width);
int32_t fb_gfx_rco_can_use_pbo(int32_t has_gl, int32_t has_pbo_state, int32_t make_current_ok);
uint64_t fb_gfx_rco_pbo_map_offset(uint64_t stride, int32_t min_y, int32_t min_x);
uint64_t fb_gfx_rco_pbo_map_len(uint64_t stride, int32_t height, int32_t width);
int32_t fb_gfx_rco_create_skip(int32_t allow_swgl_ogl);
int32_t fb_gfx_rls_start_skip(int32_t in_frame, uint64_t num_dirty);
int32_t fb_gfx_rls_premul_copy(int32_t is_opaque, int32_t has_clip_effect);
int32_t fb_gfx_rls_tile_origin(int32_t tile_idx, int32_t tile_size);
double fb_gfx_rls_tex_coord(double rect_val, double tile_size);
int32_t fb_gfx_rls_finish_compositing(int32_t started);

int32_t fb_gfx_nlw_use_coords_scale(int32_t pref_enabled, int32_t has_fsm_v2);
int32_t fb_gfx_nlw_should_lookup_drm(int32_t use_export);
int32_t fb_gfx_nlw_gl_matches(int32_t has_gl, int32_t same_gl);
int32_t fb_gfx_nlw_can_snapshot(int32_t has_gl, int32_t sublayers_empty);
int32_t fb_gfx_nlw_has_old_format(int32_t has_old);
int32_t fb_gfx_egl_can_query_device_display(int32_t has_dev_name, int32_t has_plat_dev, int32_t has_enum);
int32_t fb_gfx_egl_can_query_sw_display(int32_t has_plat_dev, int32_t has_enum);
int32_t fb_gfx_egl_is_no_error(int32_t err, int32_t success_val);
uint32_t fb_gfx_egl_metal_id_hi(uint64_t id);
uint32_t fb_gfx_egl_metal_id_lo(uint64_t id);
int32_t fb_gfx_cpe_next_pow2(int32_t v);
int32_t fb_gfx_cpe_is_pow2(int32_t v);
int32_t fb_gfx_cpe_share_with_egl_image(int32_t has_khr_base, int32_t has_gl_tex2d, int32_t has_oes_img);
int32_t fb_gfx_cpe_swap_interval(int32_t swap_pref);
int32_t fb_gfx_cpe_needs_fallback_pbuf(int32_t has_surfaceless);
int32_t fb_gfx_pgk_use_yuv_direct(int32_t use_dmabuf, int32_t status_ok);
int32_t fb_gfx_pgk_dmabuf_ready(int32_t has_dmabuf);
int32_t fb_gfx_pgk_disable_wr_comp(int32_t comp_en, int32_t hdr_en, int32_t gpu_en);
int32_t fb_gfx_pgk_hdr_display_ok(int32_t is_hdr, int32_t has_fsm);
int32_t fb_gfx_pgk_force_zero_copy(uint32_t state);
int32_t fb_gfx_glx_version_ok(int32_t query_ok, int32_t major, int32_t minor);
int32_t fb_gfx_glx_has_create_attribs(int32_t has_ctx, int32_t has_prof, int32_t loaded);
int32_t fb_gfx_glx_skip_ensure_init(int32_t already_init, int32_t tried);
int32_t fb_gfx_glx_use_core_profile(uint32_t flags, uint32_t compat_flag);
int32_t fb_gfx_glx_has_video_sync_ext(int32_t has_ext, int32_t loaded);
int32_t fb_gfx_vrs_display_shutdown(int32_t has_shmem, int32_t shutdown);
int32_t fb_gfx_vrs_has_external(int32_t has_shmem);
int32_t fb_gfx_vrs_is_shared_created(int32_t has_shmem, int32_t has_handle);
int32_t fb_gfx_vrs_should_heap_alloc(int32_t create_on_shmem);
int32_t fb_gfx_vrs_close_non_shared(int32_t is_created_shmem);
uint32_t fb_gfx_vpc_clamp_haptic_16_16(double intensity);
int32_t fb_gfx_vpc_ctrl_valid(uint32_t ctrl_idx, uint32_t max_ctrls);
int32_t fb_gfx_vpc_haptic_valid(uint32_t ctrl_idx, uint32_t max_ctrls, uint32_t haptic_idx, uint32_t max_haptics);
int32_t fb_gfx_vpc_data_offset_ok(uint64_t offset, uint64_t struct_size);
int32_t fb_gfx_vpc_wait_elapsed(double wait_rem);
int32_t fb_gfx_vsv_is_immersive_layer(uint32_t layer_type, uint32_t stereo_type);
int32_t fb_gfx_vsv_should_stop_refresh(int32_t has_shmem, int32_t is_shutdown);
int32_t fb_gfx_vsv_should_leave_shmem(int32_t has_shmem, int32_t from_dtor, int32_t is_shared);
int32_t fb_gfx_vsv_should_shutdown_loop(int32_t should_quit, int32_t shutdown_req);
int32_t fb_gfx_vsv_has_new_frame(uint64_t new_id, uint64_t last_id);
int32_t fb_gfx_rce_clamp_dim(int32_t val, int32_t max_val);
int32_t fb_gfx_rce_begin_skip(int32_t is_linux, int32_t is_no_surface);
int32_t fb_gfx_rce_has_dirty_rects(int32_t has_surface, uint64_t rect_count);
int32_t fb_gfx_rce_partial_present_enabled(uint32_t max_rects);
int32_t fb_gfx_rce_flip_y(int32_t buf_height, int32_t bottom);
int32_t fb_gfx_vsh_need_vr_process(int32_t proc_enabled, int32_t service_req);
int32_t fb_gfx_vsh_can_direct_reset(int32_t proc_enabled, int32_t is_main_thread, int32_t past_final);
int32_t fb_gfx_vsh_should_create_proc(int32_t need_proc, int32_t started);
int32_t fb_gfx_vsh_skip_notify_started(int32_t started, int32_t child_created);
int32_t fb_gfx_vsh_is_gpu_main_ok(int32_t is_gpu, int32_t is_main);
/* Wave 5 widget/accessible/ipc zero-alloc Pure-Blood replacements */
uint8_t fb_widget_rotate_rect(
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    int32_t bw,
    int32_t bh,
    uint32_t rot,
    int32_t *out_x,
    int32_t *out_y,
    int32_t *out_w,
    int32_t *out_h);

uint32_t fb_widget_compute_keycode_from_char(uint32_t ch);

uint8_t fb_widget_latin_char_for_keycode(
    uint32_t key_code,
    uint8_t is_caps_lock,
    uint32_t *out_unshifted,
    uint32_t *out_shifted);

double fb_widget_swipe_target_value(uint32_t swipe_dir, uint32_t dir_right);

double fb_widget_swipe_clamp_range(
    double gesture_amount,
    uint32_t swipe_dir,
    uint32_t dir_left,
    uint32_t dir_right);

uint8_t fb_widget_swipe_compute_success(
    double gesture_amount,
    double velocity,
    double target_value,
    double twitch_tol,
    double vel_contrib,
    double threshold);

float fb_widget_scale_luminance(float luminance, float factor);

uint64_t fb_widget_common_prefix_u16(
    const uint16_t *a_ptr,
    uint64_t a_len,
    const uint16_t *b_ptr,
    uint64_t b_len);

uint64_t fb_widget_common_suffix_u16(
    const uint16_t *a_ptr,
    uint64_t a_len,
    const uint16_t *b_ptr,
    uint64_t b_len,
    uint64_t skip_start);

uint8_t fb_widget_levenshtein_matrix_u16(
    const uint16_t *s1_ptr,
    uint64_t n1,
    const uint16_t *s2_ptr,
    uint64_t n2,
    uint32_t *out_ptr,
    uint64_t out_cap);

uint64_t fb_widget_page_aligned_size(uint64_t minimum, uint64_t page_size);

/* Wave 6 widget/accessible/ipc zero-alloc Pure-Blood replacements */
int32_t fb_widget_snap_border_width(float width);

float fb_widget_clamp_corner_radius(float radius, float width, float height);

float fb_widget_scrollbar_button_luminance(float luminance, uint8_t is_active);

float fb_widget_scrollbar_dpi_ratio(
    float app_units_per_css_px,
    float app_units_per_dev_px,
    uint8_t is_print_preview,
    float pp_scale,
    uint8_t is_cocoa);

uint8_t fb_widget_scrollbar_arrow_mode(float luminance);

int32_t fb_widget_scrollbar_px_size(int32_t css_size, float dpi_ratio);

uint8_t fb_widget_effective_orientation_is_landscape(int32_t width, int32_t height);

uint8_t fb_widget_resample_point(
    double x1,
    double y1,
    double x2,
    double y2,
    double t,
    int32_t *out_x,
    int32_t *out_y);

uint8_t fb_widget_levenshtein_step(
    uint32_t target_dist,
    uint32_t diag,
    uint32_t up,
    uint32_t left);

uint64_t fb_widget_shmem_backoff_chunk(uint64_t chunk_size);

/* Wave 7 widget/editor zero-alloc Pure-Blood replacements */
uint8_t fb_widget_acceptable_shortcut_char(uint32_t ch);

int32_t fb_widget_frame_rate_divisor(
    int32_t max_rate,
    int32_t pref_divisor,
    double frame_duration_ms);

uint32_t fb_widget_derive_refresh_status(
    uint32_t screen_count,
    uint32_t min_rr,
    uint32_t max_rr);

uint8_t fb_widget_match_refresh_status(
    uint32_t sys_status,
    uint32_t blocked_status);

uint8_t fb_widget_cmp_i32_op(
    int32_t sys_val,
    int32_t blocked,
    int32_t blocked_max,
    uint32_t op);

uint8_t fb_widget_match_battery(uint32_t status, uint8_t has_battery);

uint8_t fb_widget_match_screen_size(uint32_t status, int64_t screen_pixels);

uint8_t fb_widget_cmp_driver_version(
    uint64_t sys_ver,
    uint64_t blocked_ver,
    uint64_t blocked_max,
    uint32_t op);

uint8_t fb_widget_format_hex_rgb_u16(
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint16_t *out_ptr,
    uint64_t out_cap);

uint8_t fb_widget_format_hex_rgb_u8(
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t *out_ptr,
    uint64_t out_cap);

/* Wave 8 editor/libeditor & widget zero-alloc Pure-Blood replacements */
uint32_t fb_widget_cite_quote_prefix_len(uint32_t level);

uint8_t fb_widget_cite_is_space_u16(uint16_t ch);

uint8_t fb_widget_cite_is_boundary_space_u16(uint16_t ch);

uint8_t fb_widget_cite_parse_line_u16(
    const uint16_t *s_ptr,
    uint64_t len,
    uint64_t line_start,
    uint32_t *out_level,
    uint64_t *out_body_start,
    uint64_t *out_body_end,
    uint8_t *out_ended_nl);

uint8_t fb_widget_cite_trim_body_u16(
    const uint16_t *s_ptr,
    uint64_t len,
    uint64_t start,
    uint64_t end,
    uint64_t *out_start,
    uint64_t *out_end);

uint64_t fb_widget_trim_trailing_crlf_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_lsb_strip_quotes_u8(
    const uint8_t *s_ptr,
    uint64_t len,
    uint64_t *out_off,
    uint64_t *out_len);

uint8_t fb_widget_lsb_split_kv_u8(
    const uint8_t *s_ptr,
    uint64_t len,
    uint64_t *out_eq);

uint8_t fb_widget_ascii_cap_first_u8(uint8_t ch);

uint8_t fb_widget_chars_ci_eq_ascii(uint32_t c1, uint32_t c2);

/* Wave 9: IPC DataPipe, ScrollbarDrawing{Win11,Cocoa,GTK}, nsCoreUtils, nsNativeTheme (Pure Blood) */
uint8_t fb_widget_datapipe_consumed_ok(
    uint32_t available,
    uint32_t capacity,
    uint32_t consumed,
    uint32_t *out_available);

uint32_t fb_widget_datapipe_segment_len(
    uint32_t remaining,
    uint32_t available,
    uint32_t capacity,
    uint32_t offset);

uint8_t fb_widget_datapipe_advance(
    uint32_t offset,
    uint32_t available,
    uint32_t capacity,
    uint32_t processed,
    uint32_t *out_offset,
    uint32_t *out_available);

uint8_t fb_widget_datapipe_validate_state(
    uint32_t capacity,
    uint32_t offset,
    uint32_t available);

float fb_widget_win11_thumb_shift_px(
    uint8_t style_kind,
    uint8_t hovered,
    uint8_t horizontal,
    uint8_t vertical_right,
    float default_track_size,
    float thumb_size_px);

float fb_widget_win11_arrow_h_offset(
    uint8_t style_kind,
    uint8_t horizontal,
    uint8_t vertical_right);

float fb_widget_cocoa_thumb_thickness(
    uint8_t is_small,
    uint8_t is_overlay,
    uint8_t is_rolled_over,
    float scale);

uint8_t fb_widget_cocoa_overlay_stroke_alpha(uint8_t face_alpha);

uint8_t fb_widget_cocoa_track_lum_scales(
    float luminance,
    float *out_inner,
    float *out_shadow,
    float *out_outer);

float fb_widget_gtk_thumb_deflate_factor(float thumb_size_pref);

uint8_t fb_widget_a11y_scroll_type_map(
    uint32_t scroll_type,
    uint8_t *out_wy,
    uint8_t *out_ny,
    uint8_t *out_wx,
    uint8_t *out_nx);

uint8_t fb_widget_a11y_is_error_page_path(
    const uint8_t *path_ptr,
    uint64_t len);

uint32_t fb_widget_anim_refresh_timeout(
    uint32_t current_timeout,
    uint32_t min_frame_rate);

/* Wave 10: WaylandSurface HDR, IdleSchedulerParent, FileDescriptorShuffle, CSSEditUtils, nsUserIdleService (Pure Blood) */
uint8_t fb_widget_wayland_cll_clamp(
    float min_lum,
    float max_lum,
    uint16_t raw_max_cll,
    uint16_t raw_max_fall,
    uint16_t *out_min_lum,
    uint16_t *out_max_cll,
    uint16_t *out_max_fall);

int32_t fb_widget_wayland_mdcv_primary(float coord);

uint8_t fb_widget_wayland_mdcv_lum(
    float min_lum,
    float max_lum,
    uint32_t *out_min,
    uint32_t *out_max);

float fb_widget_wayland_clamp_lum_10k(float lum);

int32_t fb_widget_idle_max_tasks(uint32_t num_cpus);

uint32_t fb_widget_idle_max_gcs(
    uint32_t num_cpus,
    uint32_t cpu_divisor,
    uint32_t max_gcs_pref);

uint8_t fb_widget_idle_has_spare_cycles(
    int32_t max_tasks,
    uint32_t prioritized_running,
    int32_t active_count);

uint8_t fb_widget_fd_maps_to(
    int32_t max_dst,
    int32_t fd,
    const int32_t *pairs_ptr,
    uint64_t pair_count);

uint8_t fb_widget_css_list_style_type_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_css_margin_left_is_auto_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_css_margin_right_is_auto_u16(
    const uint16_t *s_ptr,
    uint64_t len);

int32_t fb_widget_idle_daily_elapsed(
    int32_t last_daily,
    int32_t now_sec);

uint32_t fb_widget_idle_daily_trigger_wait(
    int32_t last_daily,
    int32_t now_sec,
    int32_t seconds_since_last);

/* Wave 11: GTK ImageToPixbuf/LookAndFeel/nsWindow, ContentCache, Theme (Pure Blood) */
uint8_t fb_widget_unpremultiply_u8(uint8_t color, uint8_t alpha);

uint8_t fb_widget_pixbuf_copy_dims(
    int32_t width,
    int32_t height,
    int32_t src_width,
    int32_t src_height,
    int32_t *out_cw,
    int32_t *out_ch,
    uint8_t *out_needs_clear);

uint8_t fb_widget_bgra_row_to_rgba_u8(
    const uint32_t *src_row,
    uint8_t *dst_row,
    uint32_t width,
    uint8_t is_premultiplied);

uint8_t fb_widget_gtk_dbus_setting_key(
    const uint8_t *key_ptr,
    uint64_t len);

uint8_t fb_widget_gtk_csd_button_kind(
    const uint8_t *btn_ptr,
    uint64_t len);

int32_t fb_widget_gtk_caret_blink_count(
    int32_t blink_time_ms,
    int32_t blink_timeout_s);

uint8_t fb_widget_gtk_wm_is_tiling(
    const uint8_t *desktop_ptr,
    uint64_t len);

uint8_t fb_widget_gtk_wm_needs_pointer_grab(
    const uint8_t *desktop_ptr,
    uint64_t len);

int32_t fb_widget_gtk_scale_factor(
    int32_t widget_scale,
    float res_x,
    float res_y);

uint8_t fb_widget_gtk_clamp_rect_wh(
    int32_t x,
    int32_t y,
    int32_t right,
    int32_t bottom,
    int32_t *out_w,
    int32_t *out_h);

uint8_t fb_widget_content_cache_clamp_range(
    uint32_t offset,
    uint32_t length,
    uint32_t m_start,
    uint32_t m_end,
    uint8_t round_to_existing,
    uint32_t *out_start,
    uint32_t *out_end);

int32_t fb_widget_theme_outline_radius(
    int32_t css_offset,
    int32_t two_pixels);

/* Wave 12: GTK IMContext/NativeMenu/X11, CompositionTransaction, ObjectResizer (Pure Blood) */
uint8_t fb_widget_ibus_sync_mode_parse(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_fcitx_bool_env_parse(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_gtk_im_is_xim(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_gtk_xmodifiers_im(
    const uint8_t *s_ptr,
    uint64_t len,
    uint64_t *out_off,
    uint64_t *out_len);

uint8_t fb_widget_gtk_im_context_id(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_gtk_im_is_async_flag(
    uint8_t im_id,
    uint8_t ibus_sync_mode,
    uint8_t fcitx_sync_mode);

uint8_t fb_widget_gtk_im_key_snooped_default(
    uint8_t im_id,
    uint8_t uim_key_snooper_pref);

uint8_t fb_widget_comp_clamp_first_text(
    uint32_t replace_off,
    uint32_t replace_len,
    uint32_t text_len,
    uint32_t *out_start,
    uint32_t *out_len);

uint8_t fb_widget_comp_clamp_next_text(
    uint32_t replace_off,
    uint32_t replace_len,
    uint32_t node_start,
    uint32_t node_end,
    uint32_t *out_start,
    uint32_t *out_len);

uint32_t fb_widget_comp_deletable_len(
    uint32_t text_len,
    uint32_t remaining);

int32_t fb_widget_editor_resize_pos(
    int32_t origin,
    int32_t origin_size,
    int32_t increment,
    int32_t factor);

int32_t fb_widget_editor_resize_size(
    int32_t origin_size,
    int32_t increment,
    int32_t factor);

uint8_t fb_widget_gtk_menu_icon_scale(
    int32_t width,
    int32_t height,
    int32_t target_size,
    int32_t *out_w,
    int32_t *out_h);

int32_t fb_widget_x11_clamp_titlebar_offset(
    int32_t offset,
    int32_t outer_dim,
    int32_t inner_dim);

/* Wave 13: FilePicker CI glob, BaseClipboard, CSSEditUtils, HTMLTableEditor, AbsPosition (Pure Blood) */
uint64_t fb_widget_ci_glob_len_u8(
    const uint8_t *src_ptr,
    uint64_t len);

uint8_t fb_widget_ci_glob_u8(
    const uint8_t *src_ptr,
    uint64_t len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

uint8_t fb_widget_is_web_custom_flavor(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_css_font_weight_kind_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_css_is_italic_value_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_css_is_monospace_prefix_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_css_matches_legacy_font_size_u16(
    int32_t size,
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_css_is_invert_value_u16(
    const uint16_t *s_ptr,
    uint64_t len);

int32_t fb_widget_table_delete_count(
    int32_t requested,
    int32_t total,
    int32_t start_idx);

int32_t fb_widget_table_new_rowspan(
    int32_t preceding,
    int32_t following);

int32_t fb_widget_table_prev_row_clamped(int32_t row_idx);

int32_t fb_widget_editor_zindex_clamp(
    int32_t zindex,
    int32_t delta);

uint8_t fb_widget_editor_is_absolute_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_editor_is_auto_u16(
    const uint16_t *s_ptr,
    uint64_t len);

/* Wave 14: TextRange LCA, InlineTableUI, XPLookAndFeel, EditorCommands/State/DT, PrimHelpers (Pure Blood) */
uint32_t fb_widget_a11y_ancestor_diff_u64(
    const uint64_t *p1_ptr,
    uint32_t len1,
    const uint64_t *p2_ptr,
    uint32_t len2,
    uint32_t *out_pos1,
    uint32_t *out_pos2,
    uint8_t *out_found_diff);

uint8_t fb_widget_table_ui_action_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_lnf_is_dark_theme_pref(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_lnf_is_text_scale_pref(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_editor_is_empty_or_normal_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_editor_is_font_size_default_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_prim_is_cstring_flavor(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_prim_is_custom_flavor(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_editor_css_align_kind_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_editor_text_align_kind_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_dt_is_file_mime(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_dt_is_image_mime(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_dt_is_native_html_mime(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_dt_is_text_insert_mime(
    const uint8_t *s_ptr,
    uint64_t len);

/* Wave 15: EditorBase/DocCmd/DeleteHandler, LocalAccessible, PrintSettingsGTK, PrinterCUPS (Pure Blood) */
uint32_t fb_widget_editor_clamp_insert_offset(
    uint32_t offset,
    uint32_t data_len);

uint8_t fb_widget_editor_clamp_delete_range(
    uint32_t offset,
    uint32_t count,
    uint32_t data_len,
    uint32_t *out_offset,
    uint32_t *out_count);

uint8_t fb_widget_editor_is_plaintext_mime_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_editor_is_valid_charset(
    const uint8_t *s_ptr,
    uint64_t len);

int32_t fb_widget_editor_clamp_wrap_width(int32_t wrap_width);

uint8_t fb_widget_editor_para_sep_kind_ci(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_editor_clamp_edit_ctx_offsets(
    uint32_t sel_start,
    uint32_t sel_end,
    uint32_t text_len,
    uint32_t *out_start,
    uint32_t *out_end);

uint8_t fb_widget_a11y_is_aria_attr_prefix_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_a11y_is_true_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_gtk_is_cups_prefix(
    const uint8_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_gtk_printer_name_changed(
    const uint8_t *old_ptr,
    uint64_t old_len,
    const uint8_t *new_ptr,
    uint64_t new_len);

int32_t fb_widget_cups_paper_set_cap(int32_t paper_count);

/* Wave 16: ChangeStyle/DeleteText/DeleteRange, InputStreamUtils, ScreenManager, DMABuf/WidgetUtilsGtk, TextAttrs (Pure Blood) */
uint8_t fb_widget_editor_css_list_includes_ci(
    const uint8_t *list_ptr,
    uint64_t list_len,
    const uint8_t *val_ptr,
    uint64_t val_len);

uint32_t fb_widget_editor_text_dec_flags_ci(
    const uint8_t *list_ptr,
    uint64_t list_len);

uint32_t fb_widget_editor_text_dec_combine(
    uint32_t cur_flags,
    uint32_t delta_flags,
    uint8_t is_remove);

uint8_t fb_widget_editor_prev_char_step_u16(
    const uint16_t *data_ptr,
    uint32_t len,
    uint32_t offset,
    uint32_t *out_offset,
    uint32_t *out_len);

uint32_t fb_widget_editor_next_char_step_u16(
    const uint16_t *data_ptr,
    uint32_t len,
    uint32_t offset);

uint8_t fb_widget_editor_delete_text_span(
    uint32_t offset,
    uint32_t text_len,
    uint8_t is_next,
    uint32_t *out_start,
    uint32_t *out_count);

int64_t fb_widget_ipc_pipe_clamp_capacity(
    int64_t length,
    uint32_t default_cap,
    uint32_t max_cap);

uint32_t fb_widget_screen_rect_intersect_area(
    int32_t rx,
    int32_t ry,
    int32_t rw,
    int32_t rh,
    int32_t sx,
    int32_t sy,
    int32_t sw,
    int32_t sh);

uint32_t fb_widget_screen_rect_dist_sq(
    int32_t rx,
    int32_t ry,
    int32_t rw,
    int32_t rh,
    int32_t sx,
    int32_t sy,
    int32_t sw,
    int32_t sh);

uint64_t fb_widget_dmabuf_mod_pack(
    uint32_t modifier_hi,
    uint32_t modifier_lo);

uint8_t fb_widget_dmabuf_table_index_valid(
    uint16_t index,
    uint32_t table_size,
    uint32_t entry_size);

uint8_t fb_widget_gtk_desktop_has_gamescope(
    const uint8_t *env_ptr,
    uint64_t env_len);

uint32_t fb_widget_gtk_x11_time_newer(
    uint32_t current_time,
    uint32_t user_time,
    uint32_t latest_time);

uint8_t fb_widget_gtk_portal_resolve_pref(
    int32_t pref,
    uint8_t auto_behavior);

int32_t fb_widget_a11y_px_to_pt_rounded(float px);

/* Wave 17: nsAccUtils, ARIAMap, AccGroupInfo, HTMLTableAccessible, TextEventDispatcher, MozContainer, ProtocolUtils (Pure Blood) */
uint8_t fb_widget_a11y_is_off_live_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_a11y_apply_coord_offset(
    int32_t x,
    int32_t y,
    int32_t off_x,
    int32_t off_y,
    uint8_t subtract,
    int32_t *out_x,
    int32_t *out_y);

uint8_t fb_widget_a11y_aria_role_idx_valid(
    uint8_t idx,
    uint8_t no_idx,
    uint8_t empty_idx,
    uint8_t landmark_idx,
    uint32_t table_len);

uint8_t fb_widget_a11y_aria_map_has_rule(
    uint32_t m1,
    uint32_t m2,
    uint32_t m3,
    uint32_t m4,
    uint32_t rule);

uint8_t fb_widget_a11y_aria_is_empty_or_ws_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_a11y_aria_is_neg_one_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_a11y_should_report_rel(
    uint32_t role,
    uint32_t parent_role,
    uint32_t outline_role,
    uint32_t outline_item_role,
    uint32_t tree_table_role,
    uint32_t row_role,
    uint32_t list_role,
    uint32_t list_item_role);

uint32_t fb_widget_a11y_base_role(
    uint32_t role,
    uint32_t check_mi,
    uint32_t parent_mi,
    uint32_t radio_mi,
    uint32_t menu_item,
    uint32_t check_ro,
    uint32_t rich_opt);

uint8_t fb_widget_a11y_th_header_role(
    uint8_t has_next,
    uint8_t has_prev,
    uint8_t next_is_hdr,
    uint8_t prev_is_hdr,
    uint8_t prev_has_prev,
    uint8_t next_has_next,
    uint8_t row_extent_gt_1,
    uint8_t prev_prev_is_hdr,
    uint8_t next_next_is_hdr);

uint32_t fb_widget_ted_surrogate_to_ucs4(
    uint16_t hi,
    uint16_t lo);

uint8_t fb_widget_ted_classify_keypress_u16(
    const uint16_t *data_ptr,
    uint64_t len,
    uint64_t idx,
    uint8_t dispatch_once_pair,
    uint8_t allow_lone,
    uint32_t *out_char_code,
    uint8_t *out_emit_len);

uint64_t fb_widget_ted_keypress_count(
    uint8_t is_use_string,
    uint64_t key_val_len);

uint8_t fb_widget_gtk_alloc_eq(
    int32_t x1,
    int32_t y1,
    int32_t w1,
    int32_t h1,
    int32_t x2,
    int32_t y2,
    int32_t w2,
    int32_t h2);

int32_t fb_widget_gtk_entry_pos_x(
    int32_t x,
    int32_t entry_width);

uint8_t fb_widget_ipc_actor_id_valid(
    int64_t actor_id,
    uint8_t is_child_side,
    int64_t max_routing_control);

/* Wave 18: ImageAccessible, CachedTable, AccEvent, HTMLImageMap, ScreenHelperGTK, HeadlessWidget, CrossProcessSemaphore (Pure Blood) */
uint8_t fb_widget_a11y_has_uri_ws_u16(
    const uint16_t *s_ptr,
    uint64_t len);

uint8_t fb_widget_a11y_img_notify_relevant(
    int32_t ev_type,
    int32_t frame_complete,
    int32_t load_complete,
    int32_t decode_complete);

uint32_t fb_widget_a11y_table_ensure_row_count(
    uint32_t cur_len,
    uint32_t row_idx);

uint32_t fb_widget_a11y_table_col_count_grow(
    uint32_t cur_col_count,
    uint32_t col_idx);

uint8_t fb_widget_a11y_is_caret_move_only(
    uint32_t range_count,
    uint8_t is_collapsed,
    int32_t reason,
    int32_t collapse_mask);

uint8_t fb_widget_a11y_event_from_user(
    int32_t mode,
    int32_t auto_val,
    int32_t from_user_val,
    uint8_t user_input_active);

uint8_t fb_widget_a11y_area_rect_size(
    int32_t x,
    int32_t y,
    int32_t w_as_x2,
    int32_t h_as_y2,
    int32_t *out_w,
    int32_t *out_h);

uint32_t fb_widget_gtk_normalize_pixel_depth(uint32_t depth);

float fb_widget_gtk_monitor_dpi(
    int32_t rect_height,
    int32_t height_mm);

int32_t fb_widget_gtk_refresh_hz(int32_t millihz);

uint8_t fb_widget_gtk_scale_rect(
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    int32_t scale,
    int32_t *out_x,
    int32_t *out_y,
    int32_t *out_w,
    int32_t *out_h);

double fb_widget_headless_scroll_delta(
    double delta,
    double multiplier);

int32_t fb_widget_headless_round_dim(double val);

uint8_t fb_widget_ipc_timespec_add_ms(
    int64_t sec,
    int64_t nsec,
    double delta_ms,
    int64_t *out_sec,
    int64_t *out_nsec);

/* Wave 19: StyleInfo, HTMLFormControl, SelectionManager, HyperText, SelectionState (Pure Blood) */
uint8_t fb_widget_a11y_format_rgb_u16(
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint16_t *dst_ptr,
    uint64_t cap,
    uint64_t *out_len);

uint8_t fb_widget_a11y_text_dec_style_kind(
    uint32_t val,
    uint32_t none_v,
    uint32_t solid_v,
    uint32_t double_v,
    uint32_t dotted_v,
    uint32_t dashed_v,
    uint32_t wavy_v);

int32_t fb_widget_a11y_meter_value_region(
    double value,
    double low,
    double high,
    double optimum);

double fb_widget_a11y_meter_clamp_value(
    double value,
    double min_val,
    double max_val);

double fb_widget_a11y_meter_effective_max(
    double max_val,
    double min_val);

double fb_widget_a11y_progress_pct(
    double cur_val,
    double max_val);

uint8_t fb_widget_a11y_is_autocomplete_off_u16(
    const uint16_t *s_ptr,
    uint64_t len);

int32_t fb_widget_a11y_color_chan_to_pct(uint8_t chan);

uint8_t fb_widget_a11y_is_range_sel_type(
    uint32_t sel_type,
    uint32_t spell_check,
    uint32_t target_text,
    uint32_t highlight);

uint32_t fb_widget_a11y_transform_end_flag(
    uint32_t offset,
    uint32_t index_in_parent);

uint32_t fb_widget_a11y_clamp_text_offset(
    uint32_t offset,
    uint32_t length);

uint32_t fb_widget_editor_sel_adj_create_off(
    uint32_t container_off,
    uint32_t point_off);

uint8_t fb_widget_editor_sel_state_eq_head(
    uint32_t len_a,
    uint32_t len_b,
    int32_t dir_a,
    int32_t dir_b);

uint32_t fb_widget_editor_sel_save_delta(
    uint32_t cur_len,
    uint32_t target_count,
    uint8_t *out_mode);

/* Wave 20: a11y ARIAStateMap/nsTextEquivUtils/Pivot & widget IME/HTMLFmt/Printer/TouchSwipe */
uint64_t fb_widget_a11y_aria_enum_state(
    int32_t match_idx,
    uint64_t cur_state,
    uint64_t clear_state,
    uint64_t s0,
    uint64_t s1,
    uint64_t s2,
    uint64_t default_state);

uint64_t fb_widget_a11y_aria_token_state(
    uint64_t cur_state,
    uint64_t permanent_state,
    uint64_t true_state,
    uint64_t false_state,
    uint8_t is_mixed_type,
    uint8_t is_def_if_absent,
    uint8_t has_token,
    uint8_t token_kind);

uint64_t fb_widget_a11y_aria_readonly_until_editable(
    uint64_t cur_state,
    uint64_t editable_bit,
    uint64_t readonly_bit);

uint8_t fb_widget_a11y_text_equiv_has_rule(
    uint32_t role_rule,
    uint8_t is_html_table_row,
    uint8_t has_strong_aria_role,
    uint32_t subtree_if_req_rule,
    uint32_t target_rule);

uint16_t fb_widget_a11y_pivot_role_filter(
    uint8_t must_prune,
    uint8_t has_direct_from,
    uint8_t eq_direct_from,
    uint8_t role_matches,
    uint16_t flag_ignore,
    uint16_t flag_ignore_subtree,
    uint16_t flag_match);

uint16_t fb_widget_a11y_pivot_state_filter(
    uint8_t must_prune,
    uint8_t state_overlap,
    uint16_t flag_ignore,
    uint16_t flag_ignore_subtree,
    uint16_t flag_match);

uint8_t fb_widget_ime_print_half_lens(
    uint32_t len,
    uint32_t max_len,
    uint32_t *out_first,
    uint32_t *out_second);

uint8_t fb_widget_ime_char_class(
    uint32_t ch);

uint8_t fb_widget_ime_ctx_eq_scalars(
    int32_t enabled_a,
    int32_t enabled_b,
    int32_t open_a,
    int32_t open_b,
    uint8_t is_editable,
    int32_t origin_a,
    int32_t origin_b,
    uint8_t priv_a,
    uint8_t priv_b,
    uint8_t user_in_a,
    uint8_t user_in_b,
    uint8_t autocorrect_a,
    uint8_t autocorrect_b);

uint8_t fb_widget_ime_text_change_merge(
    uint32_t start_a,
    uint32_t rem_end_a,
    uint32_t add_end_a,
    uint32_t start_b,
    uint32_t rem_end_b,
    uint32_t add_end_b,
    uint32_t *out_start,
    uint32_t *out_rem_end,
    uint32_t *out_add_end);

uint8_t fb_widget_html_fmt_can_convert(
    const uint8_t *from_ptr,
    uint64_t from_len,
    const uint8_t *to_ptr,
    uint64_t to_len);

uint8_t fb_widget_html_fmt_utf16_byte_len(
    uint64_t char_len,
    uint64_t max_bytes,
    uint64_t *out_bytes);

uint8_t fb_widget_paper_size_matches(
    double w_a,
    double h_a,
    double w_b,
    double h_b,
    double eps);

uint8_t fb_widget_touch_swipe_next_phase(
    uint8_t phase,
    uint32_t count);

uint8_t fb_widget_touch_swipe_skip_win(
    uint8_t is_idle,
    uint8_t is_touch_start,
    uint32_t count);

/* Wave 21: widget/gtk html+theme, FilePicker, AppShell & a11y EventTree/EventQueue */
uint8_t fb_widget_gtk_find_html_charset(
    const uint8_t *ptr,
    uint64_t len,
    uint64_t *out_start,
    uint64_t *out_len);

uint8_t fb_widget_gtk_has_prefix_bytes(
    const uint8_t *data_ptr,
    uint64_t data_len,
    const uint8_t *prefix_ptr,
    uint64_t prefix_len);

uint8_t fb_widget_gtk_non_native_mode(
    uint8_t always_non_native,
    uint8_t scheme_matches,
    uint8_t theme_supports);

uint8_t fb_widget_gtk_intersect_i32_rect(
    int32_t w,
    int32_t h,
    int32_t dx,
    int32_t dy,
    int32_t dw,
    int32_t dh,
    int32_t *out_x,
    int32_t *out_y,
    int32_t *out_w,
    int32_t *out_h);

uint8_t fb_widget_fp_input_protected_ms(
    uint32_t protection_ms,
    uint8_t show_is_null,
    uint8_t now_lt_show,
    double elapsed_ms);

uint8_t fb_widget_fp_content_initiated(
    uint8_t has_bc,
    uint8_t is_content,
    uint8_t has_principal,
    uint8_t is_system,
    uint8_t is_about);

uint8_t fb_widget_fp_set_dir_action(
    uint8_t has_special_dir,
    uint8_t has_dir_ptr);

uint8_t fb_widget_fp_set_special_dir_action(
    uint8_t has_display_dir,
    uint8_t has_special_dir);

uint8_t fb_widget_a11y_tree_mut_queue_events(
    uint8_t no_events,
    uint8_t tree_constructed);

uint32_t fb_widget_a11y_tree_mut_start_idx_ins(
    uint32_t cur_start_idx,
    int32_t child_idx_in_parent);

uint32_t fb_widget_a11y_tree_mut_start_idx_rem(
    uint32_t cur_start_idx,
    int32_t child_idx_in_parent);

uint8_t fb_widget_a11y_evq_should_pack_sel(
    uint32_t preceding_count,
    uint32_t threshold);

uint8_t fb_widget_a11y_evq_sel_pair_kind(
    uint32_t preceding_count,
    uint8_t same_item,
    uint8_t tail_is_add,
    uint8_t this_is_add);

uint8_t fb_widget_a11y_evq_fire_name_change(
    uint8_t is_file_input,
    uint8_t flag_is_ok,
    uint8_t name_is_void);

uint8_t fb_widget_appshell_native_policy(
    uint8_t is_content,
    uint32_t start,
    uint32_t burst_start,
    uint32_t last_native,
    uint32_t limit);

/* Wave 22: UserIdleServiceGTK, PendingStyles, HTMLSelect/Summary a11y & ipc Shmem */
uint8_t fb_widget_gtk_idle_cache_action(
    uint8_t has_ts,
    double elapsed_ms,
    uint32_t fresh_ms,
    uint32_t stale_ms,
    uint32_t cached_idle,
    uint32_t *out_idle);

uint32_t fb_widget_gtk_idle_clamp_u32(
    uint64_t idle_ms);

uint8_t fb_widget_editor_pending_font_step(
    uint8_t is_big,
    uint8_t is_small,
    int32_t cur_rel,
    int32_t *out_rel);

uint8_t fb_widget_editor_pending_edge_action(
    uint8_t all_cleared,
    uint8_t link_set,
    uint8_t some_set,
    uint8_t some_cleared,
    uint8_t only_link_cleared);

uint8_t fb_widget_editor_pending_same_pt_action(
    uint8_t all_cleared,
    uint8_t link_set,
    uint8_t some_set,
    uint8_t some_cleared,
    uint8_t only_link_cleared);

uint8_t fb_widget_editor_pending_state_from_idx(
    uint8_t has_preserved,
    uint8_t has_cleared);

uint8_t fb_widget_editor_pending_font_insert_front(
    uint8_t is_font,
    uint8_t is_bgcolor);

uint8_t fb_widget_editor_pending_unlink_finalize(
    uint8_t reset_all,
    uint8_t unlink,
    uint8_t explicitly_cleared);

uint64_t fb_widget_a11y_select_list_state(
    uint64_t base_state,
    uint8_t is_multiple,
    uint64_t multiselect_bit,
    uint64_t extselect_bit);

uint64_t fb_widget_a11y_select_opt_state(
    uint64_t base_state,
    uint8_t is_selected,
    uint64_t selected_bit);

uint64_t fb_widget_a11y_select_opt_inter_state(
    uint8_t unavailable,
    uint64_t unavailable_bit,
    uint64_t focusable_bit,
    uint64_t selectable_bit);

uint64_t fb_widget_a11y_combobox_state(
    uint64_t base_state,
    uint8_t is_open,
    uint64_t expanded_bit,
    uint64_t haspopup_bit,
    uint64_t expandable_bit);

uint32_t fb_widget_a11y_combobox_post_flags(
    uint32_t subtree_flags,
    uint32_t invalid_flag,
    uint8_t *out_is_dialog);

uint64_t fb_widget_a11y_summary_state(
    uint64_t base_state,
    uint8_t is_open,
    uint64_t expandable_bit,
    uint64_t expanded_bit);

uint8_t fb_widget_ipc_shmem_size_fits(
    uint64_t req_size,
    uint64_t max_size_t,
    uint64_t seg_size);

/* Wave 23: HTMLLink/List/OuterDoc, Editor Transactions, ipc Endpoint/ProcessUtils, BufferSurface */
uint64_t fb_widget_a11y_link_native_state(
    uint64_t base_state,
    uint64_t readonly_bit);

uint64_t fb_widget_a11y_link_state(
    uint8_t has_unvisited,
    uint8_t has_visited,
    uint8_t has_click_listener,
    uint64_t linked_bit,
    uint64_t traversed_bit);

uint64_t fb_widget_a11y_link_inter_state(
    uint64_t base_state,
    uint8_t has_name_attr,
    uint64_t selectable_bit);

uint64_t fb_widget_a11y_list_native_state(
    uint64_t base_state,
    uint64_t readonly_bit);

uint32_t fb_widget_a11y_list_role_or_default(
    uint32_t markup_role,
    uint32_t nothing_role,
    uint32_t fallback_role);

uint32_t fb_widget_a11y_outerdoc_child_count(
    uint32_t local_len,
    uint8_t has_remote);

uint8_t fb_widget_a11y_outerdoc_use_remote_child(
    uint8_t has_local,
    uint32_t index);

uint32_t fb_widget_editor_split_clamp_off(
    uint32_t split_offset,
    uint32_t content_len);

uint8_t fb_widget_editor_insert_is_seq(
    uint8_t same_node,
    uint32_t other_off,
    uint32_t cur_off,
    uint32_t cur_len);

uint8_t fb_widget_editor_delnode_can_do(
    uint8_t has_content,
    uint8_t has_editor,
    uint8_t has_parent,
    uint8_t is_text_editor,
    uint8_t parent_editable);

uint8_t fb_widget_editor_join_can_do(
    uint8_t has_keep,
    uint8_t has_rem,
    uint8_t has_editor,
    uint8_t rem_being_removed,
    uint8_t keep_in_doc,
    uint8_t rem_removable);

uint8_t fb_widget_ipc_endpoint_mgr_match(
    uint8_t valid,
    uint8_t has_mgr,
    int64_t mgr_id_a,
    int64_t mgr_id_b,
    int64_t mgr_type_a,
    int64_t mgr_type_b);

uint8_t fb_widget_ipc_endpoint_peer_ok(
    int64_t peer_pid,
    uint64_t peer_child,
    int64_t other_pid,
    uint64_t other_child);

uint8_t fb_widget_ipc_dest_is_web_content(
    uint8_t is_content_proc,
    uint8_t is_web,
    uint8_t is_prealloc);

int32_t fb_widget_gtk_buf_poll_fd(
    int32_t fd);

/* Wave 24: Editor txns/HTMLEditHelpers, ipc MessageLink/MiniTransceiver/IdleScheduler, PrintSettings */
uint8_t fb_widget_editor_chgattr_was_set(
    uint8_t got_attr,
    uint8_t val_empty);

uint8_t fb_widget_editor_insnode_fallback_mode(
    uint8_t is_valid,
    uint8_t has_child);

uint8_t fb_widget_editor_movenode_can_create(
    uint8_t has_parent,
    uint8_t pt_set,
    uint8_t in_doc_src,
    uint8_t removable,
    uint8_t in_doc_dst,
    uint8_t dst_editable);

uint8_t fb_widget_editor_inline_is_rep_match(
    uint8_t is_html,
    uint8_t same_or_similar,
    uint8_t is_a_tag,
    uint8_t has_attr_ptr,
    uint8_t elem_has_attr);

uint8_t fb_widget_editor_inline_css_removable(
    uint8_t css_settable,
    uint8_t is_inline,
    uint8_t is_font_size);

uint8_t fb_widget_editor_inline_css_specified(
    uint8_t css_settable,
    uint8_t css_removable,
    uint8_t css_enabled,
    uint8_t is_text_dec,
    uint8_t is_dec_elem);

uint8_t fb_widget_ipc_port_is_closed(
    uint8_t has_status,
    uint8_t has_messages,
    uint8_t receiving_messages);

uint8_t fb_widget_ipc_port_remote_changed(
    uint8_t has_status,
    uint8_t peer_remote,
    uint8_t cur_cross_proc);

uint64_t fb_widget_ipc_mini_next_iov_len(
    uint32_t msgsz,
    uint64_t buf_size,
    uint64_t total_read);

uint8_t fb_widget_ipc_idle_can_set_active(
    uint32_t child_id,
    uint8_t can_send,
    uint8_t has_counter);

uint8_t fb_widget_ipc_idle_can_req_gc(
    uint8_t is_requesting,
    uint8_t is_doing);

double fb_widget_print_units_per_point(
    uint8_t is_inches);

uint8_t fb_widget_print_pages_portrait(
    uint8_t sheet_portrait,
    uint8_t orthogonal_pps);

uint8_t fb_widget_print_margin_non_neg(
    double margin);

uint8_t fb_widget_print_printer_name_changed(
    uint8_t names_equal);

/* Wave 25: PrintSettingsService, GTK/Wayland/SHM/DMABuf, Editor & TreeWalker */
uint8_t fb_widget_print_paper_unit_valid(
    int16_t unit);

uint8_t fb_widget_print_paper_inches_sane(
    int16_t unit,
    double width,
    double height);

uint8_t fb_widget_print_margin_fits_page(
    int32_t left,
    int32_t right,
    int32_t top,
    int32_t bottom,
    int32_t page_w,
    int32_t page_h);

uint8_t fb_widget_print_margin_ok(
    int32_t top,
    int32_t right,
    int32_t bottom,
    int32_t left,
    int32_t page_w,
    int32_t page_h);

uint8_t fb_widget_gtk_delete_pre_cmd(
    uint8_t is_words,
    uint8_t is_line_or_para,
    uint8_t forward);

int32_t fb_widget_gtk_im_clamp_gint(
    uint64_t val,
    int32_t max_gint);

uint8_t fb_widget_shm_rgba_checked_size(
    int32_t width,
    int32_t height,
    int32_t bpp,
    int32_t *out_stride,
    int32_t *out_size);

uint8_t fb_widget_shm_plane_valid(
    int32_t tex_count,
    int32_t expected_count,
    uint8_t plane);

uint8_t fb_widget_wayland_alloc_unchanged(
    int32_t ox,
    int32_t oy,
    int32_t ow,
    int32_t oh,
    int32_t nx,
    int32_t ny,
    int32_t nw,
    int32_t nh);

uint8_t fb_widget_wayland_holder_can_recycle(
    uint8_t can_recycle,
    uint32_t uid_a,
    uint32_t uid_b,
    uint32_t pid_a,
    uint32_t pid_b);

uint8_t fb_widget_dmabuf_webgl_enabled(
    uint8_t use_dmabuf,
    uint8_t use_webgl_backend,
    uint8_t use_dmabuf_webgl);

uint8_t fb_widget_editor_movesib_can_create(
    uint8_t has_parent,
    uint8_t same_node,
    uint8_t same_parent,
    uint8_t point_set,
    uint8_t in_composed,
    uint8_t container_editable);

uint8_t fb_widget_editor_placeholder_merge_ok(
    uint8_t is_committed,
    uint8_t is_typing,
    uint8_t is_ime,
    uint8_t is_delete);

uint8_t fb_widget_editor_repltext_can_run(
    uint8_t has_editor,
    uint8_t has_text,
    uint8_t is_html,
    uint8_t is_editable);

uint8_t fb_widget_a11y_walker_next_action(
    uint8_t phase,
    uint8_t scoped,
    uint8_t has_anchor);

/* Wave 26: ColorPicker, PrintDialogGTK, HTMLEditorEventListener, BaseAccessibles,
   SharedMemory, NodeChannel/Controller & ClipboardProxy */
int32_t fb_widget_color_rgba_to_u8(
    double c);

double fb_widget_color_u8_to_rgba(
    int32_t c);

int32_t fb_widget_color_u16_to_u8(
    uint16_t c);

uint16_t fb_widget_color_u8_to_u16(
    int32_t c);

uint8_t fb_widget_print_gtk_use_native_sel(
    uint32_t major,
    uint32_t minor);

uint8_t fb_widget_editor_htel_listen_action(
    uint8_t listen,
    uint8_t for_grabber,
    uint8_t listening_resizers,
    uint8_t listening_grabber);

uint8_t fb_widget_editor_htel_click_action(
    int32_t click_count,
    uint8_t is_element);

uint64_t fb_widget_a11y_linkable_state(
    uint8_t is_link,
    uint64_t link_state,
    uint64_t linked_bit,
    uint64_t traversed_bit);

uint8_t fb_widget_a11y_action_walk_kind(
    uint8_t has_primary,
    uint8_t has_local,
    uint8_t want_link,
    uint8_t want_onclick,
    uint8_t is_linked);

int32_t fb_widget_ipc_posix_prot_flags(
    uint32_t access,
    uint32_t read_bit,
    uint32_t write_bit,
    int32_t prot_none,
    int32_t prot_read,
    int32_t prot_write);

uint8_t fb_widget_ipc_posix_fallocate_fatal(
    int32_t rv,
    int32_t eopnotsupp,
    int32_t einval,
    int32_t enodev);

uint8_t fb_widget_ipc_shmem_read_check(
    uint8_t has_handle,
    uint64_t size);

uint8_t fb_widget_ipc_node_msg_is_internal(
    uint32_t msg_type,
    uint32_t dead_proxy,
    uint32_t introduce,
    uint32_t req_intro,
    uint32_t accept_invite);

uint64_t fb_widget_ipc_node_footer_len(
    uint64_t event_len,
    uint8_t has_relay,
    uint64_t node_name_size);

uint8_t fb_widget_clip_should_analyze(
    uint8_t might_be_active,
    uint8_t is_global,
    uint8_t has_window_ctx,
    uint8_t pref_enabled);

/* Wave 27: DimensionRequest, Clipboard, EventDispatcher, GfxDriverInfo,
   BigBuffer, CrashReporterHost, DocManager, AccIterator,
   FormControl/ARIAGrid/TextLeaf & EditorUtils */
uint8_t fb_widget_dimreq_needs_axis(
    uint8_t has_a,
    uint8_t has_b);

uint8_t fb_widget_dimreq_should_supplement(
    uint8_t needs_pos,
    uint8_t needs_size);

uint8_t fb_widget_dimreq_apply_mode(
    uint8_t have_pos,
    uint8_t have_size);

uint8_t fb_widget_cliphelp_type_ok(
    uint8_t is_sel,
    uint8_t sel_ok,
    uint8_t is_find,
    uint8_t find_ok);

uint8_t fb_widget_clipca_win_valid(
    uint8_t has_win,
    uint8_t discarded,
    uint64_t req_child_id,
    uint64_t win_child_id);

uint8_t fb_widget_evdisp_wrap_cb(
    uint8_t has_cb,
    uint8_t has_fin);

uint8_t fb_widget_evdisp_has_listeners(
    uint8_t has_list,
    uint8_t is_empty);

uint8_t fb_widget_gfxdrv_in_range(
    int32_t dev_id,
    int32_t begin,
    int32_t end);

uint8_t fb_widget_ipc_bigbuf_use_shmem(
    uint64_t size,
    uint64_t threshold);

uint8_t fb_widget_ipc_bigbuf_size_ok(
    uint64_t size,
    uint64_t mapped_size);

uint8_t fb_widget_ipc_bigbuf_map_ok(
    uint8_t has_mapping,
    uint64_t mapped_size,
    uint64_t expected_size);

uint8_t fb_widget_ipc_crash_can_delete(
    uint8_t finalized,
    uint8_t has_minidump);

uint8_t fb_widget_ipc_crash_proc_valid(
    uint8_t is_ipdl_test,
    uint8_t is_default);

uint8_t fb_widget_a11y_docmgr_print_action(
    uint8_t pref_on,
    uint8_t has_svc,
    uint8_t has_existing);

uint8_t fb_widget_a11y_docmgr_xpc_shutdown(
    uint8_t has_cached,
    uint64_t remaining);

uint8_t fb_widget_a11y_iter_filter_action(
    uint32_t filter_res,
    uint32_t match_bit,
    uint32_t skip_bit);

uint8_t fb_widget_a11y_reliter_has_providers(
    uint8_t has_ptr,
    uint64_t idx,
    uint64_t len);

uint8_t fb_widget_a11y_reliter_can_walk_id(
    uint8_t is_element,
    uint8_t has_id);

uint8_t fb_widget_a11y_checkbox_action(
    uint64_t state,
    uint64_t checked_bit,
    uint64_t mixed_bit);

uint64_t fb_widget_a11y_checkbox_state(
    uint64_t base_state,
    uint64_t checkable_bit,
    uint8_t is_indet,
    uint64_t mixed_bit,
    uint8_t is_checked,
    uint64_t checked_bit);

uint8_t fb_widget_a11y_gridcell_row_selected(
    uint8_t has_row,
    uint8_t is_row_role,
    uint8_t has_token,
    uint8_t is_false);

uint8_t fb_widget_a11y_gridcell_set_idx(
    uint8_t ipc_active,
    int32_t cell_idx);

uint8_t fb_widget_a11y_textleaf_is_static(
    uint8_t has_gen_frame,
    uint8_t is_pseudo);

uint8_t fb_widget_editor_utils_desc_step(
    uint8_t same_node,
    uint8_t same_parent);

uint8_t fb_widget_editor_utils_has_ws_target(
    uint8_t is_elem,
    uint8_t has_parent_elem);

/* Wave 28: UtilityProcess, ProcessChild, IconLoader, NativeMenu, AutoRollup,
   EmbeddedObjCollector, FocusManager, EventShell, AnonEditor & Sound */
uint32_t fb_widget_ipc_util_timeout_ms(
    uint32_t raw_ms,
    uint8_t debug_proc,
    uint8_t debug_pause);

uint8_t fb_widget_ipc_util_should_init(
    uint8_t shutdown_req,
    uint8_t is_waiting);

uint32_t fb_widget_ipc_util_kill_timeout_ms(
    uint32_t timeout_secs);

uint8_t fb_widget_ipc_util_unclean_notify(
    uint8_t shutdown_req,
    uint8_t has_listener);

int64_t fb_widget_ipc_util_reason_code(
    int64_t reason);

uint8_t fb_widget_ipc_util_can_induce_err(
    uint8_t has_parent,
    uint8_t can_send);

uint8_t fb_widget_ipc_utilchild_check_build(
    uint8_t has_chan,
    uint8_t ids_match);

uint8_t fb_widget_ipc_utilchild_pkcs11_ok(
    uint8_t has_child,
    uint8_t start_ok);

uint8_t fb_widget_ipc_procchild_has_prefs(
    uint8_t has_prefs,
    uint8_t has_map);

uint8_t fb_widget_icon_status_ok(
    uint8_t rv_ok,
    uint32_t status,
    uint32_t err_bit);

uint8_t fb_widget_icon_should_cancel_decode(
    uint8_t has_req,
    uint8_t same_req);

uint8_t fb_widget_natmenu_single_img(
    uint64_t len,
    uint8_t is_img);

uint8_t fb_widget_natmenu_owner_ok(
    uint8_t has_parent,
    uint8_t is_menu_or_item,
    uint8_t is_first_child);

uint8_t fb_widget_natmenu_icon_state(
    uint8_t has_img,
    uint8_t has_uri,
    uint8_t has_selector_uri,
    uint8_t has_style);

uint8_t fb_widget_autorollup_should_clear(
    uint8_t has_last,
    uint8_t was_clear);

uint8_t fb_widget_a11y_emb_idx_valid(
    int32_t cached_idx);

uint8_t fb_widget_a11y_emb_obj_hit(
    uint64_t obj_len,
    uint32_t target_idx);

uint8_t fb_widget_a11y_emb_fast_index(
    uint8_t is_text,
    uint8_t same_parent,
    int32_t cached_idx);

uint8_t fb_widget_a11y_focus_menu_step(
    uint8_t is_menubar,
    uint8_t is_menuitem,
    uint8_t is_menu);

uint8_t fb_widget_a11y_focus_menubar_changed(
    uint8_t cur_same,
    uint8_t has_old,
    uint8_t has_new);

uint8_t fb_widget_a11y_focus_frame_visible(
    uint8_t has_frame,
    uint8_t is_visible);

uint8_t fb_widget_a11y_focus_remote_action(
    uint8_t is_top_remote,
    uint8_t has_printprev,
    uint8_t is_remote);

uint8_t fb_widget_a11y_focus_can_override(
    uint8_t has_active,
    uint8_t same_target);

uint8_t fb_widget_a11y_focus_has_doc_match(
    uint8_t has_focused,
    uint8_t same_target);

uint8_t fb_widget_a11y_evshell_should_fire(
    uint8_t has_event,
    uint8_t is_do_not_emit);

int32_t fb_widget_editor_anon_css_val(
    uint8_t rv_ok,
    int32_t val);

uint8_t fb_widget_editor_anon_parent_changed(
    uint8_t same_obs,
    uint8_t has_anon,
    uint8_t same_parent);

uint8_t fb_widget_editor_anon_no_gc_tag(
    uint8_t is_span,
    uint8_t is_img);

uint8_t fb_widget_sound_event_id(
    uint32_t event_id,
    uint32_t alert_id,
    uint32_t confirm_id,
    uint32_t mail_id,
    uint32_t menu_exec_id,
    uint32_t menu_popup_id);

uint8_t fb_widget_sound_should_play(
    uint8_t has_lib,
    uint8_t enabled);

/* Wave 29: Filters, ApplicationAccessible, RootAccessible, FileDescriptor,
 * FileDescriptorUtils, UtilityProcessManager, BackgroundUtils, InputData,
 * nsBaseColorPicker, AutoSelectionRestorer & EditorCommands. */
uint32_t fb_widget_a11y_filter_selected(
    uint64_t state,
    uint64_t selected_bit,
    uint32_t match_skip,
    uint32_t skip);
uint32_t fb_widget_a11y_filter_selectable(
    uint64_t state,
    uint64_t selectable_bit,
    uint32_t match_skip,
    uint32_t skip);
uint64_t fb_widget_a11y_app_state(
    uint8_t is_defunct,
    uint64_t defunct_bit);
uint8_t fb_widget_a11y_app_focused_child_ok(
    uint8_t has_focus,
    uint8_t same_parent);
uint64_t fb_widget_a11y_root_chrome_state(
    uint64_t base_state,
    uint32_t chrome_flags,
    uint32_t resize_flag,
    uint32_t titlebar_flag,
    uint32_t modal_flag,
    uint64_t sizeable_bit,
    uint64_t moveable_bit,
    uint64_t modal_bit);
uint64_t fb_widget_a11y_root_active_state(
    uint64_t state,
    uint8_t has_fm,
    uint8_t is_active_win,
    uint64_t active_bit);
uint8_t fb_widget_a11y_root_direct_name_ok(
    uint8_t has_aria_role,
    uint8_t is_empty);
uint8_t fb_widget_ipc_fd_should_assign(
    uint8_t self_eq);
uint8_t fb_widget_ipc_fd_is_valid(
    uint8_t has_handle);
uint8_t fb_widget_ipc_fd_to_file_ok(
    uint8_t is_valid);
uint8_t fb_widget_ipc_file_to_fd_ok(
    uint8_t has_stream);
uint8_t fb_widget_ipc_utilmgr_is_shutdown(
    uint8_t past_deadline,
    uint8_t has_singleton);
uint8_t fb_widget_ipc_utilmgr_should_create(
    uint8_t past_deadline,
    uint8_t has_singleton);
uint8_t fb_widget_ipc_utilmgr_remove_blocker(
    uint8_t has_blocker,
    uint32_t pending_shutdowns);
uint8_t fb_widget_ipc_utilmgr_complete_action(
    uint32_t pending_after,
    uint8_t blocking_shutdown);
uint8_t fb_widget_ipc_bg_storage_eq_mode(
    uint8_t left_type,
    uint8_t right_type,
    uint8_t content_type);
uint8_t fb_widget_ipc_bg_csp_has_self_uri(
    uint8_t has_doc,
    uint8_t is_empty);
uint8_t fb_widget_input_mouse_is_left(
    uint8_t button_type,
    uint8_t primary_button);
uint8_t fb_widget_input_mouse_is_pointer(
    uint8_t mouse_type,
    uint8_t contextmenu_type);
uint8_t fb_widget_input_pan_is_momentum(
    uint8_t pan_type,
    uint8_t m_start,
    uint8_t m_pan,
    uint8_t m_end);
uint8_t fb_widget_input_pan_should_dispatch(
    uint8_t has_disp,
    uint8_t pan_type,
    uint8_t p_start,
    uint8_t p_pan,
    uint8_t m_start,
    uint8_t m_pan);
uint8_t fb_widget_input_pan_may_swipe(
    uint8_t can_trigger,
    uint8_t is_eligible);
uint8_t fb_widget_colorpicker_can_open(
    uint8_t blocked,
    uint8_t has_cb);
uint8_t fb_widget_colorpicker_should_block(
    uint8_t can_open_modal,
    uint8_t has_cb);
uint8_t fb_widget_editor_selrest_should_save(
    uint8_t has_editor,
    uint8_t preserving);
uint8_t fb_widget_editor_selrest_should_restore(
    uint8_t has_editor,
    uint8_t preserving);
uint8_t fb_widget_editor_cmd_can_undo(
    uint8_t has_editor,
    uint8_t modifiable,
    uint8_t sel_editable,
    uint8_t can_undo);
uint8_t fb_widget_editor_cmd_can_redo(
    uint8_t has_editor,
    uint8_t modifiable,
    uint8_t sel_editable,
    uint8_t can_redo);
uint8_t fb_widget_editor_cmd_can_cut(
    uint8_t has_editor,
    uint8_t sel_editable,
    uint8_t cut_enabled);
uint8_t fb_widget_editor_cmd_cut_or_del(
    uint8_t has_sel,
    uint8_t is_collapsed);

/* Wave 30 (Milestone 400+): CompositorWidget, InProcessCompositorWidget,
 * CompositorWidgetParent, GtkCompositorWidget, nsBidiKeyboard,
 * NativeMenuSupport, ClipboardWriteRequestChild, ClipboardReadRequestParent,
 * nsColorPickerProxy, nsFilePickerProxy & AutoClonedRangeArray. */
uint8_t fb_widget_comp_bb_needs_recreate(
    uint8_t has_buf,
    uint8_t same_backend,
    uint8_t same_fmt,
    uint8_t same_size);
uint8_t fb_widget_comp_is_bgrx(
    uint8_t is_bgrx);
uint8_t fb_widget_comp_has_last_buf(
    uint8_t has_buf);
uint8_t fb_widget_comp_is_transparent(
    uint8_t has_widget,
    uint8_t is_opaque,
    uint8_t paints_bg);
uint8_t fb_widget_inproc_sanity_ok(
    uint8_t sanity_match,
    uint8_t canary_match);
uint8_t fb_widget_inproc_has_cvd(
    uint8_t has_cvd);
uint8_t fb_widget_gtkcomp_has_observer(
    uint8_t has_obs);
uint8_t fb_widget_gtkcomp_has_wayland_surface(
    uint8_t has_widget,
    uint8_t has_surface);
uint8_t fb_widget_gtkcomp_fullscreen_target(
    uint8_t has_root,
    uint8_t as_wayland);
uint8_t fb_widget_gtkcomp_has_widget(
    uint8_t has_widget);
uint8_t fb_widget_bidi_have_layouts(
    uint8_t has_keymap,
    uint8_t have_bidi);
uint8_t fb_widget_bidi_can_query_rtl(
    uint8_t have_bidi);
uint8_t fb_widget_bidi_is_rtl(
    uint8_t dir_eq_rtl);
uint8_t fb_widget_natmenusup_can_create_bar(
    uint8_t has_elem,
    uint8_t pref_on,
    uint8_t dbus_ok);
uint8_t fb_widget_natmenusup_use_context(
    uint8_t can_use);
uint8_t fb_widget_clipwr_can_set(
    uint8_t is_valid);
uint8_t fb_widget_clipwr_can_abort(
    uint8_t is_valid,
    uint8_t reason_failed);
uint8_t fb_widget_clipwr_has_callback(
    uint8_t has_cb);
uint8_t fb_widget_cliprd_snapshot_ok(
    uint8_t rv_ok,
    uint8_t valid);
uint8_t fb_widget_cliprd_should_delete_on_err(
    uint8_t rv_ok,
    uint8_t valid);
uint8_t fb_widget_cliprd_sync_err_delete(
    uint8_t rv_ok,
    uint8_t valid);
uint8_t fb_widget_cpproxy_has_child(
    uint8_t has_child);
uint8_t fb_widget_cpproxy_has_callback(
    uint8_t has_cb);
uint8_t fb_widget_fpproxy_can_open(
    uint8_t ipc_active);
uint8_t fb_widget_fpproxy_has_dir(
    uint8_t has_dir);
uint8_t fb_widget_editor_range_start_ok(
    uint8_t in_content,
    uint8_t editable);
uint8_t fb_widget_editor_range_end_ok(
    uint8_t in_content,
    uint8_t editable);
uint8_t fb_widget_editor_range_same_host(
    uint8_t same_container,
    uint8_t same_host);
uint8_t fb_widget_editor_range_ancestor_ok(
    uint8_t has_anc,
    uint8_t is_content,
    uint8_t is_desc);
uint8_t fb_widget_editor_range_is_inert_anchor(
    uint8_t has_anchor,
    uint8_t is_inert);

/* Wave 31: ClipboardWriteRequestParent, ClipboardContentAnalysisChild,
 * nsPrinterListBase, nsDragServiceProxy, InProcessGtkCompositorWidget,
 * nsDeviceContextSpecProxy, GSettings, AsyncClipboardRequest,
 * EditAggregateTransaction & DeleteMultipleRangesTransaction. */
uint8_t fb_widget_clipwrp_init_has_clip(
    uint8_t has_clip);
uint8_t fb_widget_clipwrp_has_async_data(
    uint8_t has_data);
uint8_t fb_widget_clipwrp_is_reentrant(
    uint8_t is_in_progress);
uint8_t fb_widget_clipwrp_should_abort(
    uint8_t has_data);
uint8_t fb_widget_clipca_need_create(
    uint8_t has_singleton);
uint8_t fb_widget_printlist_has_info(
    uint8_t has_info);
uint8_t fb_widget_printlist_use_fallback(
    uint8_t rv_failed,
    uint8_t name_empty);
uint8_t fb_widget_printlist_has_common(
    uint8_t has_common);
uint8_t fb_widget_dragproxy_has_source_doc(
    uint8_t has_doc);
uint8_t fb_widget_dragproxy_should_draw(
    uint8_t has_img,
    uint8_t has_sel);
uint8_t fb_widget_dragproxy_can_return_session(
    uint32_t suppress_level,
    uint8_t has_session);
uint8_t fb_widget_dragproxy_has_target(
    uint8_t has_target);
uint8_t fb_widget_dragproxy_has_source_browser(
    uint8_t has_src);
uint8_t fb_widget_inprocgtk_is_headless(
    uint8_t is_headless);
uint8_t fb_widget_inprocgtk_has_cvd(
    uint8_t has_cvd);
uint8_t fb_widget_dcsp_init_ok(
    uint8_t is_preview,
    uint8_t has_job);
uint8_t fb_widget_dcsp_job_alive(
    uint8_t has_job,
    uint8_t is_destroyed);
uint8_t fb_widget_dcsp_has_recorder(
    uint8_t has_rec);
uint8_t fb_widget_dcsp_begin_doc_failed(
    uint8_t rv_failed);
uint8_t fb_widget_gsettings_has_keys(
    uint8_t has_keys);
uint8_t fb_widget_gsettings_str_type_ok(
    uint8_t is_str,
    uint8_t is_obj,
    uint8_t is_sig);
uint8_t fb_widget_gsettings_val_ok(
    uint8_t has_val,
    uint8_t type_ok);
uint8_t fb_widget_asyncclip_can_take(
    uint8_t completed,
    uint8_t failed);
uint8_t fb_widget_asyncclip_dtor_leak(
    uint8_t has_req,
    uint8_t is_nothing);
uint8_t fb_widget_asyncclip_len_valid(
    int32_t data_len);
uint8_t fb_widget_asyncclip_targets_ok(
    uint8_t ok,
    int32_t n_targets);
uint8_t fb_widget_editor_agg_empty(
    uint8_t is_empty);
uint8_t fb_widget_editor_agg_has_did_merge(
    uint8_t has_out);
uint8_t fb_widget_editor_delmr_has_caret(
    uint8_t is_set);
uint8_t fb_widget_editor_delmr_is_del_content(
    uint8_t is_content);

/* Wave 32: RemoteLookAndFeel, nsPaper, nsTransferable, DBusService,
 * FileTransferPortal, nsPrinterListCUPS, AsyncDBus, nsAppShell &
 * MockDragServiceController. */
uint8_t fb_widget_remlf_is_invalid_idx(
    uint64_t mapped,
    uint64_t max_val);
uint8_t fb_widget_remlf_is_dark(
    uint8_t is_dark);
uint8_t fb_widget_remlf_has_cache(
    uint8_t has_cache);
uint8_t fb_widget_paper_name_empty(
    uint8_t is_empty);
uint8_t fb_widget_paper_has_margin(
    uint8_t has_margin);
uint8_t fb_widget_paper_has_printer(
    uint8_t has_printer);
uint8_t fb_widget_xfer_can_cache(
    uint8_t is_private,
    uint8_t is_parent);
uint8_t fb_widget_xfer_is_large(
    uint32_t data_len,
    uint32_t threshold);
uint8_t fb_widget_xfer_has_fd(
    uint8_t has_fd);
uint8_t fb_widget_xfer_write_ok(
    int32_t written,
    uint32_t data_len);
uint8_t fb_widget_xfer_seek_ok(
    int64_t pos);
uint8_t fb_widget_dbus_has_reg_id(
    uint32_t reg_id);
uint8_t fb_widget_dbus_has_id(
    uint32_t dbus_id);
uint8_t fb_widget_dbus_has_conn(
    uint8_t has_conn);
uint8_t fb_widget_dbus_has_introspect(
    uint8_t has_data);
uint8_t fb_widget_ftportal_has_proxy(
    uint8_t has_proxy);
uint8_t fb_widget_ftportal_fd_valid(
    int32_t fd);
uint8_t fb_widget_ftportal_batch_done(
    int32_t start,
    int32_t len);
uint8_t fb_widget_ftportal_has_owner(
    uint8_t has_owner);
uint8_t fb_widget_cups_has_discovered(
    int64_t type_val,
    int64_t mask);
uint8_t fb_widget_cups_need_filename(
    uint8_t rv_failed,
    uint8_t is_empty);
uint8_t fb_widget_cups_shim_ok(
    uint8_t init_ok);
uint8_t fb_widget_cups_has_printers(
    int32_t num_printers);
uint8_t fb_widget_asyncdbus_has_proxy(
    uint8_t has_proxy);
uint8_t fb_widget_asyncdbus_has_result(
    uint8_t has_res);
uint8_t fb_widget_asyncdbus_has_fdlist_res(
    uint8_t has_res);
uint8_t fb_widget_appshell_zero_timeout(
    int32_t timeout);
uint8_t fb_widget_appshell_poll_retry(
    int32_t result,
    uint8_t is_eintr);
uint8_t fb_widget_mockdrag_is_enter(
    uint8_t is_enter);
uint8_t fb_widget_mockdrag_has_source(
    uint8_t has_src);

/* Wave 33 (Milestone 500+): nsPrintSettingsServiceGTK, GtkWidgets,
 * nsApplicationChooser, MPRISServiceHandler, WebCustomFormatUtils,
 * nsDragSessionSource & ForkServiceChild. */
uint8_t fb_widget_gtkprint_has_settings(
    uint8_t has_ptr);
uint8_t fb_widget_gtkprint_has_gtk_obj(
    uint8_t has_ptr);
uint8_t fb_widget_gtkwidgets_has_widget(
    uint8_t has_ptr);
uint8_t fb_widget_gtkwidgets_has_style(
    uint8_t has_ptr);
uint8_t fb_widget_gtkwidgets_has_parent(
    uint8_t has_ptr);
uint8_t fb_widget_gtkwidgets_can_set_scale(
    uint8_t has_fn,
    uint8_t has_style);
uint8_t fb_widget_gtkwidgets_state_differs(
    uint32_t cur_state,
    uint32_t new_state);
uint8_t fb_widget_appchooser_has_cb(
    uint8_t has_cb);
uint8_t fb_widget_appchooser_has_parent(
    uint8_t has_parent);
uint8_t fb_widget_appchooser_cb_missing(
    uint8_t has_cb);
uint8_t fb_widget_appchooser_has_appinfo(
    uint8_t has_info);
uint8_t fb_widget_mpris_usecs_valid(
    double usecs,
    double max_i64);
uint8_t fb_widget_mpris_has_key(
    uint8_t is_nothing);
uint8_t fb_widget_mpris_seek_forward(
    double seek_val);
uint8_t fb_widget_mpris_press_ok(
    uint8_t pressed);
uint8_t fb_widget_webcf_can_start_obj(
    uint8_t already_started);
uint8_t fb_widget_webcf_can_end_obj(
    uint8_t started);
uint8_t fb_widget_webcf_has_entry(
    uint8_t has_entry);
uint8_t fb_widget_webcf_parse_ok(
    uint8_t ok);
uint8_t fb_widget_dragsrc_scheme_fits(
    uint32_t disallowed_len,
    uint32_t url_len);
uint8_t fb_widget_dragsrc_has_source_node(
    uint8_t has_node);
uint8_t fb_widget_dragsrc_has_items(
    uint8_t has_items);
uint8_t fb_widget_dragsrc_has_origin_win(
    uint8_t has_win);
uint8_t fb_widget_dragsrc_has_target_list(
    uint8_t has_list);
uint8_t fb_widget_dragsrc_should_cancel(
    uint8_t gtk_ending,
    uint8_t has_ctx);
uint8_t fb_widget_forksvc_sp_failed(
    int32_t rc);
uint8_t fb_widget_forksvc_launch_ok(
    uint8_t ok);
uint8_t fb_widget_forksvc_is_failed(
    uint8_t failed);
uint8_t fb_widget_forksvc_send_ok(
    uint8_t ok);
uint8_t fb_widget_forksvc_exec_send_ok(
    uint8_t ok);

/* Wave 34: nsToolkit, DBusMenu, IOThread, ForkServer, nsShmImage,
 * nsDragService, nsDragServiceGtk & nsClipboard. */
uint8_t fb_widget_gtktoolkit_need_create(
    uint8_t has_ptr);
uint8_t fb_widget_dbusmenu_is_init(
    uint8_t is_init);
uint8_t fb_widget_iothread_is_parent(
    uint8_t is_parent);
uint8_t fb_widget_iothread_start_ok(
    uint8_t ok);
uint8_t fb_widget_forksrv_has_ipc_handle(
    uint8_t has_handle);
uint8_t fb_widget_forksrv_has_sig_pipe(
    uint8_t has_pipe);
uint8_t fb_widget_forksrv_recv_ok(
    uint8_t ok);
uint8_t fb_widget_forksrv_read_ok(
    uint8_t ok);
uint8_t fb_widget_forksrv_is_exec_msg(
    uint8_t same_type);
uint8_t fb_widget_shmimg_id_invalid(
    int32_t shm_id);
int32_t fb_widget_shmimg_stride_bytes(
    int32_t bpp,
    int32_t width,
    int32_t pad);
uint8_t fb_widget_shmimg_needs_grow(
    int32_t req_w,
    int32_t req_h,
    int32_t cur_w,
    int32_t cur_h);
uint8_t fb_widget_shmimg_has_gc(
    uint8_t has_gc);
uint8_t fb_widget_shmimg_has_pixmap(
    uint8_t has_pixmap);
uint8_t fb_widget_shmimg_pending_reply(
    uint8_t pending);
uint8_t fb_widget_gtkdrag_has_len(
    uint32_t len);
uint8_t fb_widget_gtkdrag_has_converted(
    uint8_t has_ptr);
uint8_t fb_widget_gtkdrag_has_drag_uris(
    uint8_t has_uris);
uint8_t fb_widget_gtkdrag_is_url_flavor(
    uint8_t is_url);
uint8_t fb_widget_gtkdrag_file_uri_ok(
    uint8_t uri_ok,
    uint8_t qi_ok,
    uint8_t get_ok);
uint8_t fb_widget_draggtk_has_remote_ctx(
    uint8_t has_ctx);
uint8_t fb_widget_draggtk_has_task_ctx(
    uint8_t has_ctx);
uint8_t fb_widget_draggtk_wayland_copy_to_move(
    uint8_t is_wayland,
    uint8_t is_copy);
uint8_t fb_widget_draggtk_has_ctx(
    uint8_t has_ctx);
uint8_t fb_widget_draggtk_has_sel_action(
    uint8_t has_sel);
uint8_t fb_widget_gtkclip_has_len(
    uint64_t len);
uint8_t fb_widget_gtkclip_is_global(
    int32_t which,
    int32_t global_val);
uint8_t fb_widget_gtkclip_is_primary(
    uint8_t eq_primary);
uint8_t fb_widget_gtkclip_has_text_len(
    uint64_t len);
uint8_t fb_widget_gtkclip_contains_target(
    uint8_t found);

/* Wave 35: TaskbarProgress, RetrievalContextGtk, RetrievalContextX11,
 * RetrievalContextWayland, nsDragServiceWayland & nsWindowWayland. */
uint64_t fb_widget_taskbar_pct_u64(
    uint64_t cur,
    uint64_t max_val);
uint8_t fb_widget_taskbar_is_zero_state(
    uint8_t no_prog,
    uint8_t indet);
uint8_t fb_widget_taskbar_has_primary(
    uint8_t has_win);
uint8_t fb_widget_taskbar_pct_changed(
    uint64_t new_pct,
    uint64_t cur_pct);
uint8_t fb_widget_taskbar_has_window(
    uint8_t has_win);
uint8_t fb_widget_rcgtk_is_selection(
    int32_t which,
    int32_t sel_val);
uint8_t fb_widget_rcgtk_has_targets(
    uint8_t has_targets);
uint8_t fb_widget_rcgtk_is_primary_atom(
    uint8_t eq_primary);
uint8_t fb_widget_rcgtk_wait_timed_out(
    int32_t iter,
    int32_t fast_num,
    int64_t elapsed,
    int64_t timeout);
uint8_t fb_widget_rcgtk_clear_primary(
    int32_t which,
    int32_t sel_val);
uint8_t fb_widget_rcx11_has_window(
    uint8_t has_win);
uint8_t fb_widget_rcx11_has_prop_mask(
    uint32_t events,
    uint32_t mask);
uint8_t fb_widget_rcx11_req_completed(
    uint8_t done);
uint8_t fb_widget_rcx11_is_selection(
    int32_t which,
    int32_t sel_val);
uint8_t fb_widget_rcx11_poll_continue(
    int32_t poll_res,
    uint32_t revents,
    uint32_t err_mask,
    uint8_t is_eintr);
uint8_t fb_widget_rcwl_has_offer(
    uint8_t has_offer);
uint8_t fb_widget_rcwl_has_target(
    uint8_t found);
uint32_t fb_widget_rcwl_actions_wl_to_gdk(
    uint32_t wl_actions,
    uint32_t wl_copy,
    uint32_t wl_move,
    uint32_t gdk_copy,
    uint32_t gdk_move);
uint32_t fb_widget_rcwl_actions_gdk_to_wl(
    uint32_t gdk_actions,
    uint32_t gdk_copy_like,
    uint32_t gdk_move,
    uint32_t wl_copy,
    uint32_t wl_move);
uint8_t fb_widget_rcwl_has_sel_support(
    uint8_t has_zwp,
    uint8_t has_gtk);
uint8_t fb_widget_rcwl_is_drag_ctx(
    uint8_t is_drag);
uint8_t fb_widget_dragwl_has_offer(
    uint8_t has_offer);
uint8_t fb_widget_dragwl_copy_to_move(
    uint8_t is_copy);
uint8_t fb_widget_dragwl_has_remote_offer(
    uint8_t has_offer);
uint8_t fb_widget_dragwl_has_window(
    uint8_t has_win);
uint8_t fb_widget_dragwl_has_gtk_widget(
    uint8_t has_w);
uint8_t fb_widget_winwl_is_mapped(
    uint8_t is_mapped);
uint8_t fb_widget_winwl_has_toplevel(
    uint8_t has_win);
int32_t fb_widget_winwl_next_commit_pos(
    int32_t cur_pos,
    int32_t origin);
uint8_t fb_widget_winwl_is_left_release(
    uint32_t button,
    uint8_t is_release);
uint8_t fb_widget_wl_is_dbus_type(
    int32_t ty,
    int32_t t1,
    int32_t t2,
    int32_t t3,
    int32_t t4);
uint8_t fb_widget_wl_xss_version_ok(
    int32_t major,
    int32_t minor);
uint8_t fb_widget_wl_inhibit_retry_fatal(
    uint8_t fatal,
    uint8_t switched);
uint8_t fb_widget_wl_uninhibit_exhausted(
    int32_t attempts);
uint8_t fb_widget_wl_idle_supported(
    uint8_t has_disp,
    uint8_t has_mgr);
uint8_t fb_widget_wl_reply_tuple_ok(
    uint8_t is_tuple,
    int64_t n_children);
uint8_t fb_widget_wlsl_should_commit(
    uint8_t force_commit,
    uint8_t skip_commit);
float fb_widget_wlvs_fps(
    double ms);
uint8_t fb_widget_wlvs_callback_skip(
    uint8_t src_en,
    uint8_t vs_en,
    uint8_t has_surf);
uint8_t fb_widget_wlvs_redundant_cb(
    uint8_t last_emu,
    uint8_t emu,
    uint32_t last_time,
    uint32_t cur_time);
uint8_t fb_widget_wlvs_can_enable(
    uint8_t vs_en,
    uint8_t is_shut);
uint8_t fb_widget_wlvs_can_disable(
    uint8_t vs_en,
    uint8_t is_shut);
uint8_t fb_widget_wlvs_hidden_active(
    uint8_t src_en,
    uint8_t vs_en);
uint8_t fb_widget_wlvs_is_enabled(
    uint8_t vs_en,
    uint8_t has_surf);
uint8_t fb_widget_wscairo_needs_alloc(
    uint8_t has_surf,
    int32_t req_w,
    int32_t req_h,
    int32_t surf_w,
    int32_t surf_h);
uint8_t fb_widget_wscairo_has_surface(
    uint8_t has_surf);
uint8_t fb_widget_wsprov_region_empty(
    uint8_t is_empty);
uint8_t fb_widget_wsprov_has_widget(
    uint8_t has_w);
uint8_t fb_widget_wsprov_has_xwindow(
    uint8_t has_x);
uint8_t fb_widget_wsprov_can_fallback_x11(
    uint8_t has_dt,
    uint8_t is_x11,
    uint8_t is_fb);
uint8_t fb_widget_wsprov_can_commit(
    uint8_t has_surf,
    uint8_t is_valid);
uint8_t fb_widget_wswlmb_size_changed(
    int32_t old_w,
    int32_t old_h,
    int32_t new_w,
    int32_t new_h);
uint8_t fb_widget_wswlmb_is_invisible(
    uint8_t is_inv);
uint8_t fb_widget_wswlmb_reuse_front(
    uint8_t has_front,
    uint8_t attached);
uint8_t fb_widget_wswlmb_use_age2(
    int32_t age);
uint8_t fb_widget_wswlmb_can_commit(
    uint8_t has_buf,
    uint8_t is_mapped);
uint8_t fb_widget_wswlmb_has_avail(
    uint64_t len);
int32_t fb_widget_wswlmb_return_action(
    uint8_t attached,
    uint8_t matches_size);
uint8_t fb_widget_wldisp_can_release(
    uint8_t has_disp);
uint8_t fb_widget_wldisp_need_create(
    uint8_t has_disp);
uint8_t fb_widget_wldisp_has_wl_display(
    uint8_t has_wl);
uint8_t fb_widget_wldisp_take_has_surface(
    uint8_t has_surf);
uint8_t fb_widget_wldisp_scroll_is_wheel(
    int32_t source,
    int32_t wheel_val);
uint8_t fb_widget_winwlg_has_popup(
    uint8_t has_p);
uint8_t fb_widget_winwlg_has_gdk_win(
    uint8_t has_w);
uint8_t fb_widget_winwlg_has_toplevel(
    uint8_t has_t);
uint8_t fb_widget_winwlg_is_destroyed(
    uint8_t is_d);
uint8_t fb_widget_winwlg_has_surface(
    uint8_t has_s);
uint8_t fb_widget_winwlg_is_pip(
    uint8_t is_pip);
uint8_t fb_widget_winwlg_cfg_size_zero(
    int32_t w,
    int32_t h);
uint8_t fb_widget_wsx11_is_101010(
    uint32_t r,
    uint32_t g,
    uint32_t b);
uint8_t fb_widget_wsx11_is_rgb8_green(
    uint32_t g);
uint8_t fb_widget_wsx11_is_bgr8_rb(
    uint32_t r,
    uint32_t b);
uint8_t fb_widget_wsx11_is_rgb8_rb(
    uint32_t r,
    uint32_t b);
uint8_t fb_widget_wsx11_is_rgb565(
    uint32_t r,
    uint32_t g,
    uint32_t b);
uint8_t fb_widget_wsx11i_format_unknown(
    uint8_t is_unk);
uint8_t fb_widget_wsx11i_needs_alloc(
    uint8_t has_surf,
    int32_t req_w,
    int32_t req_h,
    int32_t surf_w,
    int32_t surf_h);
uint8_t fb_widget_wsx11i_commit_skip(
    uint8_t has_surf,
    uint8_t is_empty);
uint8_t fb_widget_wsx11i_has_gc(
    uint8_t has_gc);
uint8_t fb_widget_wsx11i_has_image(
    uint8_t has_img);
uint8_t fb_widget_wsx11i_is_big_endian_order(
    uint8_t native_order,
    uint8_t is_be);
uint8_t fb_widget_dmabuf_can_return_ctx(
    uint8_t has_ctx,
    uint8_t is_cur);
uint8_t fb_widget_dmabuf_poll_fd_valid(
    int32_t fd);
uint8_t fb_widget_dmabuf_poll_ok(
    int32_t ret,
    uint32_t revents,
    uint32_t pollin_mask);
uint8_t fb_widget_dmabuf_has_gl(
    uint8_t has_gl);
uint8_t fb_widget_dmabuf_has_sync(
    uint8_t has_sync);
uint8_t fb_widget_dmabuf_has_sync_fd(
    uint8_t has_fd);
uint8_t fb_widget_gfxinfo_pid_valid(
    int32_t pid);
uint8_t fb_widget_gfxinfo_retry_errno(
    uint8_t is_eagain,
    uint8_t is_eintr);
uint8_t fb_widget_gfxinfo_read_failed(
    uint8_t has_err,
    int32_t status,
    int32_t normal_val);
uint8_t fb_widget_gfxinfo_wait_ok(
    uint8_t has_err,
    uint8_t is_exited,
    int32_t exit_code);
uint8_t fb_widget_gfxinfo_has_multi_gpu(
    uint64_t pci_len);
uint8_t fb_widget_gfxinfo_is_gl_ver_pair(
    int32_t scanned);
uint8_t fb_widget_gtkkey_is_ctrl_or_c1(
    uint16_t ch);
uint8_t fb_widget_gtkkey_is_empty_len(
    uint32_t len);
uint8_t fb_widget_gtkkey_is_single_char(
    uint64_t len);
uint8_t fb_widget_gtkkey_is_init(
    uint8_t inited);
uint8_t fb_widget_gtkkey_keycode_match(
    uint32_t a,
    uint32_t b);
uint8_t fb_widget_pango_has_iter(
    uint8_t has_iter);
uint8_t fb_widget_pango_color_len_ok(
    uint32_t len);
uint8_t fb_widget_pango_index_in_bounds(
    uint32_t idx,
    uint32_t len);
uint8_t fb_widget_pango_is_self_assign(
    uint8_t is_self);
uint8_t fb_widget_puppet_is_destroyed(
    uint8_t called);
uint8_t fb_widget_puppet_became_visible(
    uint8_t was_vis,
    uint8_t now_vis);
uint8_t fb_widget_puppet_should_invalidate(
    uint8_t has_bc,
    uint8_t is_empty,
    uint8_t is_pending);
uint8_t fb_widget_puppet_is_comp_start(
    uint32_t msg,
    uint32_t start_msg);
uint8_t fb_widget_bds_can_set_endpoint(
    uint8_t doing_drag,
    uint8_t has_doc,
    uint8_t synth);
uint8_t fb_widget_bds_is_sync_synth(
    uint8_t synth,
    uint8_t async_synth);
uint8_t fb_widget_bds_has_transferables(
    uint32_t len);
uint8_t fb_widget_bds_has_svc(
    uint8_t has_svc);
uint8_t fb_widget_xpm_need_reinit(
    int32_t count);
uint8_t fb_widget_xpm_need_destroy(
    int32_t count);
uint8_t fb_widget_xpm_has_data(
    uint8_t has_data);
uint8_t fb_widget_xpm_has_buf(
    uint8_t has_buf);
uint8_t fb_widget_xpm_has_handle(
    uint8_t has_h);
uint8_t fb_widget_ipcsu_has_stream(
    uint8_t has_s);
uint8_t fb_widget_ipcsu_use_lazy(
    uint8_t allow_lazy,
    uint8_t is_parent);
uint8_t fb_widget_ipcsu_type_is_none(
    int32_t ty,
    int32_t none_ty);
uint8_t fb_widget_ipcsu_is_nothing(
    uint8_t is_nothing);
uint8_t fb_widget_ipcsu_has_data_stream(
    uint8_t has_s);
uint8_t fb_widget_ipcsu_has_lazy(
    uint8_t has_l);
uint8_t fb_widget_uriu_has_serializable(
    uint8_t has_s);
uint8_t fb_widget_uriu_type_is_none(
    int32_t ty,
    int32_t none_ty);
uint8_t fb_widget_uriu_has_uri(
    uint8_t has_u);
uint8_t fb_widget_uriu_is_some(
    uint8_t is_some);
uint8_t fb_widget_uriu_is_substituting(
    uint8_t is_sub);
uint8_t fb_widget_utilp_has_kind(
    uint8_t is_nothing);
uint8_t fb_widget_utilp_kind_in_range(
    uint64_t kind,
    uint64_t count);
uint8_t fb_widget_utilp_has_build_id(
    uint8_t is_nothing);
uint8_t fb_widget_utilp_prefs_ok(
    uint8_t ok);
uint8_t fb_widget_mpump_should_cancel_timer(
    uint8_t did_work,
    uint8_t is_null);
uint8_t fb_widget_mpump_has_event_target(
    uint8_t has_t);
uint8_t fb_widget_mpump_has_timer(
    uint8_t has_t);
uint8_t fb_widget_mpump_time_is_set(
    uint8_t is_null);
uint8_t fb_widget_mpump_is_first_run(
    uint8_t first);
uint8_t fb_widget_mpump_should_break(
    uint8_t keep_running);
uint8_t fb_widget_umsc_has_observer(
    uint8_t has_o);
uint8_t fb_widget_umsc_has_parent(
    uint8_t has_p);
uint8_t fb_widget_umsc_should_create(
    uint8_t has_child,
    uint8_t is_shutdown);
uint8_t fb_widget_umsc_bind_ok(
    uint8_t ok);
uint8_t fb_widget_umsc_send_ok(
    uint8_t ok);
uint8_t fb_widget_umsp_create_ok(
    uint8_t ok);
uint8_t fb_widget_tedt_has_text(
    uint8_t is_empty);
uint8_t fb_widget_tedt_has_drop_data(
    uint8_t has_d);
uint8_t fb_widget_tedt_has_doc(
    uint8_t has_d);
uint8_t fb_widget_tedt_has_transferable(
    uint8_t has_t);
uint8_t fb_widget_tedt_is_modifiable(
    uint8_t is_mod);
uint8_t fb_widget_tedt_uncond_clipboard(
    uint8_t uncond);
uint8_t fb_widget_tedt_can_paste_result(
    uint8_t rv_ok,
    uint8_t has_flavors);
uint8_t fb_widget_tedt_has_mime_data(
    uint8_t rv_ok,
    uint8_t has_data);
uint64_t fb_widget_docacc_cache_superset(
    uint64_t domains,
    uint64_t text_bit,
    uint64_t bounds_bit,
    uint64_t text_attrs_bit,
    uint64_t text_bounds_bit);
uint8_t fb_widget_docacc_is_empty_str(
    uint8_t is_empty);
uint8_t fb_widget_docacc_is_stale(
    uint8_t has_ready);
uint8_t fb_widget_docacc_is_busy(
    uint8_t has_loaded);
uint8_t fb_widget_docacc_frame_hidden(
    uint8_t has_frame,
    uint8_t is_visible);
uint8_t fb_widget_docacc_can_select(
    uint64_t state,
    uint64_t edit_bit,
    uint8_t has_bf,
    uint8_t is_sel);
uint8_t fb_widget_docacc_skip_uri_scheme(
    uint8_t is_data,
    uint8_t is_blob);
uint8_t fb_widget_docacc_has_doctype(
    uint8_t has_dt);
uint8_t fb_widget_ilbh_init_ok(
    uint8_t ok);
uint8_t fb_widget_ilbh_has_edit_ctx(
    uint8_t has_ctx);
uint8_t fb_widget_ilbh_need_delete_sel(
    uint8_t is_collapsed);
uint8_t fb_widget_ilbh_has_host(
    uint8_t has_h);
uint8_t fb_widget_ilbh_is_br_type(
    int32_t ty,
    int32_t br_ty);
uint8_t fb_widget_ilbh_can_replace_caret(
    uint8_t vis_or_col,
    uint8_t special);
uint8_t fb_widget_ilbh_at_container_end(
    uint8_t in_content,
    uint8_t at_end);
uint8_t fb_widget_hmo_log_disabled(
    int32_t lvl,
    int32_t dis_lvl);
uint8_t fb_widget_hmo_in_composed_doc(
    uint8_t in_doc);
uint8_t fb_widget_hmo_has_wrapper(
    uint8_t has_w);
uint8_t fb_widget_hmo_has_child(
    uint8_t has_c);
uint8_t fb_widget_hmo_is_public_dom(
    uint8_t chrome,
    uint8_t shadow,
    uint8_t nac);
uint8_t fb_widget_hmo_should_replace_root(
    uint8_t has_root,
    uint8_t eq_body);
uint8_t fb_widget_tesah_has_sel_ranges(
    uint32_t count);
uint8_t fb_widget_tesah_no_lf(
    int32_t pos,
    int32_t not_found);
uint8_t fb_widget_tesah_should_truncate(
    int32_t first_lf);
uint8_t fb_widget_tesah_should_cut(
    int32_t offset);
uint8_t fb_widget_tesah_need_max_len_check(
    uint8_t is_empty,
    int32_t max_len);
uint8_t fb_widget_tesah_should_delete_sel(
    uint8_t is_collapsed,
    uint8_t for_comp);
uint8_t fb_widget_eel_has_win(
    uint8_t has_w);
uint8_t fb_widget_eel_has_root(
    uint8_t has_r);
uint8_t fb_widget_eel_has_ctrl(
    uint8_t has_c);
uint8_t fb_widget_eel_has_focus(
    uint8_t has_el,
    uint8_t in_doc);
uint8_t fb_widget_eel_is_detached(
    uint8_t has_ed);
uint8_t fb_widget_eel_is_detached_or_pd(
    uint8_t has_ev,
    uint8_t detached,
    uint8_t pd);
uint8_t fb_widget_eel_is_consumed_ime(
    uint8_t consumed);
uint8_t fb_widget_bgimpl_is_bad_idx(
    uint32_t idx,
    uint32_t bad);
uint8_t fb_widget_bgimpl_has_starter(
    uint8_t has_s);
uint8_t fb_widget_bgimpl_has_tls_info(
    uint8_t has_t);
uint8_t fb_widget_bgimpl_has_actor(
    uint8_t has_a);
uint8_t fb_widget_bgimpl_is_shutdown_main(
    uint8_t is_main,
    uint8_t is_shut);
uint8_t fb_widget_bgimpl_bind_ok(
    uint8_t ok);
uint8_t fb_widget_mchan_is_sync(
    uint8_t is_sync);
uint8_t fb_widget_mchan_is_active(
    uint8_t is_active);
uint8_t fb_widget_mchan_is_complete(
    uint8_t is_active,
    uint8_t has_reply);
uint8_t fb_widget_mchan_seqno_match(
    int64_t a,
    int64_t b);
uint64_t fb_widget_mchan_update_max(
    uint64_t cur_max,
    uint64_t now_val);
uint8_t fb_widget_mchan_has_counts(
    uint8_t has_c);
uint8_t fb_widget_mchan_can_cancel(
    uint8_t has_cur,
    int32_t nested,
    int32_t not_nested);
uint8_t fb_widget_bgpimpl_ignore_err(
    int32_t code,
    int32_t dropped,
    int32_t val_err);
uint8_t fb_widget_bgpimpl_is_other_proc(
    uint8_t is_other);
uint8_t fb_widget_bgpimpl_can_send(
    uint8_t can_send);
uint8_t fb_widget_bgpimpl_send_ok(
    uint8_t ok);
uint8_t fb_widget_bgpimpl_has_info(
    uint8_t has_info);
uint8_t fb_widget_bgpimpl_has_principal(
    uint8_t has_p);
uint8_t fb_widget_gcph_is_default_proc(
    int32_t proc_ty,
    int32_t default_ty);
uint8_t fb_widget_txted_has_root(
    uint8_t has_r);
uint8_t fb_widget_txted_has_sel_ranges(
    uint32_t count);
uint8_t fb_widget_txted_need_padding_br(
    uint8_t is_single);
uint8_t fb_widget_txted_restore_unmask(
    uint8_t is_pw,
    uint8_t all_masked);
uint8_t fb_widget_txted_did_predestroy(
    uint8_t did);
uint8_t fb_widget_txted_has_pw_data(
    uint8_t has_d);
uint8_t fb_widget_txted_is_readonly(
    uint8_t ro);
uint8_t fb_widget_txted_has_kbd_event(
    uint8_t has_e);
uint8_t fb_widget_txted_is_inputting_text(
    uint8_t inp);
uint8_t fb_widget_iphr_init_ok(
    uint8_t ok);
uint8_t fb_widget_iphr_has_edit_ctx(
    uint8_t has_c);
uint8_t fb_widget_iphr_need_delete_sel(
    uint8_t is_col);
uint8_t fb_widget_iphr_is_linefeed(
    int32_t ty,
    int32_t lf_ty);
uint8_t fb_widget_iphr_need_wrap_para(
    uint8_t is_split,
    int32_t sep,
    int32_t br_sep);
uint8_t fb_widget_iphr_has_saved_ranges(
    uint8_t has_s);
uint8_t fb_widget_iphr_is_splittable(
    uint8_t is_s);
uint8_t fb_widget_iphr_is_heading(
    uint8_t is_h);
uint8_t fb_widget_iwid_has_widget(
    uint8_t has_w);
uint8_t fb_widget_iwid_is_registered(
    uint8_t reg);
uint8_t fb_widget_iwid_has_obs_svc(
    uint8_t has_s);
uint8_t fb_widget_iwid_has_vsync(
    uint8_t has_v);
uint8_t fb_widget_iwid_has_comp_session(
    uint8_t has_c);
uint8_t fb_widget_iwid_can_revoke_tx(
    uint8_t has_wr,
    uint8_t is_wr);
uint8_t fb_widget_iwid_has_root_ctrl(
    uint8_t has_c);
uint8_t fb_widget_iwid_has_renderer(
    uint8_t has_r);
uint8_t fb_widget_iwid_is_topic_eq(
    uint8_t is_eq);
uint8_t fb_widget_hed_copy_except_id(
    int32_t ns_id,
    int32_t none_id,
    uint8_t is_id);
uint8_t fb_widget_hed_copy_except_dir(
    int32_t ns_id,
    int32_t none_id,
    uint8_t is_dir);
uint8_t fb_widget_hed_copy_except_id_dir(
    int32_t ns_id,
    int32_t none_id,
    uint8_t is_id,
    uint8_t is_dir);
uint8_t fb_widget_hed_is_link_tag(
    uint8_t is_href);
uint8_t fb_widget_hed_is_named_anchor(
    uint8_t is_anchor);
uint8_t fb_widget_hed_disabled_links(
    uint8_t disabled);
uint8_t fb_widget_hed_has_pres_shell(
    uint8_t has_ps);
uint8_t fb_widget_hed_has_root(
    uint8_t has_r);
uint8_t fb_widget_hed_is_mail_editor(
    uint8_t is_mail);
uint8_t fb_widget_hed_should_disable_links(
    uint8_t is_plain,
    uint8_t allow_int);
uint8_t fb_widget_hesa_doc_editable(
    uint8_t ed);
uint8_t fb_widget_hesa_skip_body_editctx(
    uint8_t has_ec,
    uint8_t parent_ed);
uint8_t fb_widget_hesa_has_sel_ranges(
    uint32_t count);
uint8_t fb_widget_hesa_is_plain_mail(
    uint8_t is_pm);
uint8_t fb_widget_hesa_missing_body_and_doc(
    uint8_t has_body,
    uint8_t has_doc);
uint8_t fb_widget_hesa_is_destroyed(
    uint8_t d);
uint8_t fb_widget_hesa_init_succeeded(
    uint8_t ok);
uint8_t fb_widget_hesa_is_content_editable(
    int32_t state,
    int32_t ce_state);
uint8_t fb_widget_hesa_has_selected_range(
    uint8_t has_r);
uint8_t fb_widget_hesa_is_maintain_ws(
    int32_t act,
    int32_t ws_act);
uint8_t fb_widget_hsed_style_editable(
    uint8_t ed);
uint8_t fb_widget_hsed_is_color_attr(
    uint8_t is_col,
    uint8_t is_bg);
uint8_t fb_widget_hsed_css_enabled(
    uint8_t en);
uint8_t fb_widget_hsed_has_styles_to_remove(
    uint8_t is_empty);
uint8_t fb_widget_hsed_has_prop(
    uint8_t has_p);
uint8_t fb_widget_hsed_host_changed(
    uint8_t same);
uint8_t fb_widget_hsed_is_collapsed(
    uint8_t col);
uint8_t fb_widget_hsed_is_font_style(
    uint8_t is_font);
uint8_t fb_widget_hsed_range_positioned(
    uint8_t pos);
uint8_t fb_widget_hsed_has_principal(
    uint8_t has_p);
uint8_t fb_widget_wsvk_is_same_node(
    uint8_t eq);
uint8_t fb_widget_wsvk_is_splittable(
    uint8_t sp);
uint8_t fb_widget_wsvk_is_empty_text(
    uint8_t is_empty);
uint8_t fb_widget_wsvk_can_replace_ws(
    uint8_t is_ws,
    uint8_t is_ed);
uint8_t fb_widget_wsvk_has_list_tag(
    uint8_t is_some);
uint8_t fb_widget_wsvk_should_normalize_right(
    uint8_t in_txt,
    uint8_t valid,
    uint8_t mid);
uint8_t fb_widget_wsvk_skip_delete_br(
    uint8_t has_br,
    uint8_t in_doc);
uint8_t fb_widget_wsvk_has_container_elem(
    uint8_t has_e);
uint8_t fb_widget_wsvk_has_nearest_anc(
    uint8_t has_a);
uint8_t fb_widget_wsvk_same_container(
    uint8_t same);
uint8_t fb_widget_aattr_has_val(
    uint8_t has_val);
uint8_t fb_widget_aattr_counts_eq(
    uint32_t a,
    uint32_t b);
uint8_t fb_widget_aattr_is_empty(
    uint32_t count);
uint8_t fb_widget_aattr_is_nonempty_len(
    uint64_t len);
uint8_t fb_widget_aattr_is_delete(
    uint8_t is_del);
uint8_t fb_widget_aattr_should_copy(
    uint8_t has_req,
    uint8_t req_ok);
uint8_t fb_widget_nctrl_has_doc(
    uint8_t has_d);
uint8_t fb_widget_nctrl_need_unreg(
    int32_t obs_state,
    int32_t not_obs,
    uint8_t removed);
uint8_t fb_widget_nctrl_is_hide(
    uint32_t ty,
    uint32_t hide_ty);
uint8_t fb_widget_nctrl_is_show_or_hide(
    uint32_t ty,
    uint32_t show_ty,
    uint32_t hide_ty);
uint8_t fb_widget_nctrl_show_before_hide(
    uint32_t show_gen,
    uint32_t hide_gen);
uint8_t fb_widget_nctrl_coalesced_away(
    uint8_t last_eq);
uint8_t fb_widget_nctrl_is_reorder(
    uint32_t ty,
    uint32_t reorder_ty);
uint8_t fb_widget_nctrl_is_first_mut(
    uint8_t has_first);
uint8_t fb_widget_nctrl_is_adj_next(
    int32_t prev_idx,
    int32_t cur_idx);
uint8_t fb_widget_nctrl_is_adj_prev(
    int32_t prev_idx,
    int32_t cur_idx);
uint8_t fb_widget_nctrl_same_parent(
    uint8_t eq);
uint8_t fb_widget_asvc_is_parent_proc(
    uint8_t is_parent);
uint8_t fb_widget_asvc_is_anon(
    uint8_t is_anon);
uint8_t fb_widget_asvc_is_svg(
    uint8_t is_svg);
uint8_t fb_widget_asvc_svg_needs_acc(
    uint8_t has_kids,
    uint8_t is_tx);
uint8_t fb_widget_asvc_has_frame(
    uint8_t has_f);
uint8_t fb_widget_asvc_img_alt_present(
    uint8_t has_alt,
    uint8_t is_empty);
uint8_t fb_widget_asvc_img_empty_alt_keep(
    uint8_t is_empty,
    uint8_t has_click,
    uint8_t must_acc);
uint8_t fb_widget_asvc_has_role(
    uint8_t has_r,
    int32_t role,
    int32_t want);
uint8_t fb_widget_asvc_is_generic(
    uint8_t is_gen);
uint8_t fb_widget_asvc_is_table_non_custom(
    uint8_t is_tbl,
    uint8_t is_cust);
uint8_t fb_widget_asvc_has_aria_valtoken(
    uint8_t flags,
    uint8_t global_bit,
    uint8_t valtok_bit,
    uint8_t has_def);
uint8_t fb_widget_tlr_word_break_space(
    uint16_t ch);
uint8_t fb_widget_tlr_has_text_frame(
    uint8_t has_f);
uint8_t fb_widget_tlr_ws_and_nl_sig(
    uint8_t ws_sig,
    uint8_t nl_sig);
uint8_t fb_widget_tlr_is_outer_doc(
    uint8_t is_outer);
uint8_t fb_widget_tlr_skip_marker(
    uint8_t ignore_m,
    uint8_t is_marker);
uint8_t fb_widget_tlr_same_frame(
    uint8_t eq);
uint8_t fb_widget_tlr_has_block(
    uint8_t has_b);
uint8_t fb_widget_tlr_same_line(
    uint8_t eq);
uint8_t fb_widget_tlr_diff_blocks(
    uint8_t diff);
uint8_t fb_widget_tlr_lines_differ(
    int32_t l1,
    int32_t l2);
uint8_t fb_widget_tlr_line_neg(
    int32_t line);
uint8_t fb_widget_tlr_offset_positive(
    int32_t off);
uint8_t fb_widget_wsrs_is_uncomposed(
    uint8_t only_editable,
    uint8_t in_composed);
uint8_t fb_widget_wsrs_is_uninit(
    uint8_t initialized);
uint8_t fb_widget_wsrs_has_vis_before(
    uint8_t initialized,
    uint8_t is_before);
uint8_t fb_widget_wsrs_is_error_reason(
    int32_t reason,
    int32_t err_val);
uint8_t fb_widget_wsrs_diff_content(
    uint64_t c1,
    uint64_t c2);
uint8_t fb_widget_wsrs_non_empty_text(
    uint8_t is_set,
    uint8_t is_empty);
uint8_t fb_widget_wsrs_has_vis_after(
    uint8_t initialized,
    uint8_t eq_or_before);
uint8_t fb_widget_wsrs_has_next_char(
    uint8_t is_set,
    uint8_t is_empty);
uint8_t fb_widget_wsrs_is_end_err(
    int32_t reason,
    int32_t err_val);
uint8_t fb_widget_wsrs_diff_end_content(
    uint64_t c1,
    uint64_t c2);
uint8_t fb_widget_wsrs_is_invis_empty(
    uint8_t is_pos,
    uint8_t is_collapsed);
uint8_t fb_widget_wsrs_has_last_vis_char(
    uint8_t is_empty,
    uint8_t is_ascii_ws);
uint8_t fb_widget_wsnc_has_no_root(
    uint8_t has_root);
uint8_t fb_widget_wsnc_in_text_not_start(
    uint8_t in_text,
    uint8_t at_start);
uint8_t fb_widget_wsnc_has_start_in_text(
    uint8_t is_some);
uint8_t fb_widget_wsnc_no_prev_content(
    uint8_t has_prev);
uint8_t fb_widget_wsnc_has_shadow_root(
    uint8_t has_shadow);
uint8_t fb_widget_wsnc_is_block_elem(
    uint8_t is_block);
uint8_t fb_widget_wsnc_is_br_elem(
    uint8_t is_br);
uint8_t fb_widget_wsnc_editable_mismatch(
    uint8_t only_editable,
    uint8_t edit_a,
    uint8_t edit_b);
uint8_t fb_widget_wsnc_is_non_text(
    uint8_t is_text);
uint8_t fb_widget_wsnc_is_empty_text(
    uint32_t text_len);
uint8_t fb_widget_wsnc_ws_collapsible(
    uint8_t is_pre);
uint8_t fb_widget_wsnc_nl_collapsible(
    uint8_t ws_coll,
    uint8_t nl_pre);
uint8_t fb_widget_wsnc_in_text_not_end(
    uint8_t in_text,
    uint8_t at_end);
uint8_t fb_widget_wsnc_has_end_in_text(
    uint8_t is_some);
uint8_t fb_widget_alog_no_modules_str(
    uint8_t has_str);
uint8_t fb_widget_alog_has_uri(
    uint8_t has_uri);
uint8_t fb_widget_alog_no_docshell(
    uint8_t has_ds);
uint8_t fb_widget_alog_busy_is_none(
    uint32_t busy_flags,
    uint32_t none_val);
uint8_t fb_widget_alog_is_busy_flag(
    uint32_t busy_flags,
    uint32_t mask);
uint8_t fb_widget_alog_is_active(
    uint8_t active);
uint8_t fb_widget_alog_no_tree_item(
    uint8_t has_item);
uint8_t fb_widget_alog_has_presshell(
    uint8_t has_ps);
uint8_t fb_widget_alog_has_parent_doc(
    uint8_t has_parent);
uint8_t fb_widget_alog_has_doc_node(
    uint8_t has_node);
uint8_t fb_widget_alog_has_request(
    uint8_t has_req);
uint8_t fb_widget_alog_is_load_flag_set(
    uint32_t load_flags,
    uint32_t mask);
uint8_t fb_widget_alog_no_node(
    uint8_t has_node);
uint8_t fb_widget_alog_is_element(
    uint8_t is_elem);
uint8_t fb_widget_tsd_offset_in_range(
    uint32_t off,
    uint32_t start,
    uint32_t end);
uint32_t fb_widget_tsd_end_offset(
    uint32_t start,
    uint32_t len);
uint8_t fb_widget_tsd_len_changed(
    uint64_t cur_len,
    uint64_t old_len);
uint8_t fb_widget_tsd_selcon_invalid(
    uint8_t has_selcon,
    uint8_t has_m,
    uint8_t diff);
uint8_t fb_widget_tsd_no_selcon(
    uint8_t has_m);
uint8_t fb_widget_tsd_doc_invalid(
    uint8_t has_doc,
    uint8_t has_m,
    uint8_t diff);
uint8_t fb_widget_tsd_no_doc(
    uint8_t has_m);
uint8_t fb_widget_tsd_no_doc_extent(
    uint8_t has_doc);
uint8_t fb_widget_tsd_no_extent(
    uint8_t has_ext);
uint8_t fb_widget_tsd_iter_done(
    int32_t status,
    int32_t done_val);
uint8_t fb_widget_tsd_no_first_text(
    uint8_t has_ptr);
uint8_t fb_widget_tsd_no_last_text(
    uint8_t has_ptr);
uint8_t fb_widget_tsd_node_mismatch(
    uint64_t a,
    uint64_t b);
uint8_t fb_widget_tsd_result_err(
    uint8_t is_err);
uint32_t fb_widget_dac_is_outer_doc(
    uint8_t is_outer,
    uint32_t child_count);
uint8_t fb_widget_dac_not_moving(
    uint8_t is_moving);
uint8_t fb_widget_dac_fields_empty(
    uint32_t count);
uint8_t fb_widget_dac_batch_full(
    uint32_t data_len,
    uint32_t batch_cnt,
    uint32_t max_cnt);
uint8_t fb_widget_dac_is_shutdown(
    uint8_t shutting_down);
uint8_t fb_widget_dac_data_nonempty(
    uint8_t is_empty);
uint8_t fb_widget_dac_has_acc(
    uint8_t has_acc);
uint8_t fb_widget_dac_has_range(
    uint8_t has_range);
uint8_t fb_widget_dac_is_text_acc(
    uint8_t has_acc,
    uint8_t is_text_role);
uint8_t fb_widget_dac_has_numeric(
    uint8_t has_num);
uint32_t fb_widget_dac_batch_room(
    uint32_t max_cnt,
    uint32_t cur_cnt);
uint32_t fb_widget_dac_remaining_accs(
    uint32_t total,
    uint32_t idx);
uint8_t fb_widget_dac_has_async_acc(
    uint8_t has_acc);
uint32_t fb_widget_dac_min_batch(
    uint32_t room,
    uint32_t total);
uint8_t fb_widget_upp_has_mem_req(
    uint8_t has_req);
uint8_t fb_widget_upp_is_abnormal(
    int32_t why,
    int32_t abnormal_val);
uint8_t fb_widget_upp_has_crash_rep(
    uint8_t has_rep);
uint8_t fb_widget_upp_dump_nonempty(
    uint8_t is_empty);
uint8_t fb_widget_upp_has_obs(
    uint8_t has_obs);
uint8_t fb_widget_elb_br_followed_block(
    uint8_t is_br);
uint8_t fb_widget_elb_br_followed_cur_block(
    uint8_t is_br);
uint8_t fb_widget_elb_br_following_cur_block(
    uint8_t is_br);
uint8_t fb_widget_elb_br_followed_line(
    uint8_t is_br);
uint8_t fb_widget_elb_br_following_line(
    uint8_t is_br);
uint8_t fb_widget_elb_br_following_lb(
    uint8_t is_br);
uint8_t fb_widget_elb_is_padding_empty(
    uint8_t followed,
    uint8_t following);
uint8_t fb_widget_fci_no_abstract_range(
    uint8_t has_ptr);
uint8_t fb_widget_fci_not_positioned(
    uint8_t is_pos);
uint8_t fb_widget_fci_no_range(
    uint8_t has_ptr);
uint8_t fb_widget_fci_no_iter(
    uint8_t has_iter);
uint8_t fb_widget_fci_not_forward(
    int32_t dir,
    int32_t fwd);
uint8_t fb_widget_fci_not_backward(
    int32_t dir,
    int32_t bwd);
uint8_t fb_widget_fci_is_done(
    uint8_t done);
uint8_t fb_widget_fci_in_range_res(
    int32_t start_cmp,
    int32_t end_cmp);
uint8_t fb_widget_fci_is_forward(
    int32_t dir,
    int32_t fwd);
uint8_t fb_widget_fci_has_next_node(
    uint8_t has_node);
uint8_t fb_widget_fci_can_filter(
    uint8_t has_node,
    uint8_t has_filter);
uint8_t fb_widget_fci_out_or_no_iter(
    uint8_t out_of_range,
    uint8_t has_iter);
uint8_t fb_widget_fci_no_parent(
    uint8_t has_parent);
uint8_t fb_widget_fci_diff_node(
    uint64_t a,
    uint64_t b);
uint8_t fb_widget_esc_has_spellcheck(
    uint8_t has_sc);
uint8_t fb_widget_esc_no_doc(
    uint8_t has_doc);
uint8_t fb_widget_esc_empty_token(
    uint8_t is_empty);
uint8_t fb_widget_esc_is_destroyed(
    uint8_t destroyed);
uint8_t fb_widget_esc_no_cps(
    uint8_t has_cps);
uint8_t fb_widget_esc_no_uri(
    uint8_t has_uri);
uint8_t fb_widget_esc_no_sc_create(
    uint8_t has_sc);
uint8_t fb_widget_esc_can_check(
    uint8_t is_empty);
uint8_t fb_widget_esc_has_callback(
    uint8_t has_cb);
uint8_t fb_widget_esc_no_init_doc(
    uint8_t has_doc);
uint8_t fb_widget_esc_rv_failed(
    uint8_t failed);
uint8_t fb_widget_esc_has_editor(
    uint8_t has_ed);
uint8_t fb_widget_dap_is_print_doc(
    uint8_t is_print);
uint8_t fb_widget_dap_missing_domain(
    uint64_t req,
    uint64_t active);
uint64_t fb_widget_dap_merge_domains(
    uint64_t req,
    uint64_t active);
uint8_t fb_widget_dap_no_acc_svc(
    uint8_t has_svc);
uint8_t fb_widget_dap_disallow_domains(
    uint8_t allowed);
uint8_t fb_widget_dap_is_shutdown(
    uint8_t shutdown);
uint8_t fb_widget_dap_empty_tree(
    uint8_t is_empty);
uint8_t fb_widget_dap_same_parent_id(
    uint64_t cur_id,
    uint64_t last_id);
uint8_t fb_widget_dap_no_parent(
    uint8_t has_parent);
uint8_t fb_widget_dap_invalid_idx(
    uint32_t idx,
    uint32_t count);
uint8_t fb_widget_dap_no_child(
    uint8_t has_child);
uint8_t fb_widget_dap_is_root_first(
    uint8_t has_root,
    uint64_t pending);
uint8_t fb_widget_dap_should_attach(
    uint8_t complete,
    uint8_t is_not_root);
uint8_t fb_widget_dap_is_id_zero(
    uint64_t id);
uint8_t fb_widget_dap_is_detached_parent(
    uint8_t is_doc,
    uint8_t has_parent,
    uint8_t is_pending);
uint8_t fb_widget_dap_same_ptr(
    uint64_t a,
    uint64_t b);
uint8_t fb_widget_dap_need_proxy_create(
    uint8_t has_wrapper,
    uint8_t is_print);
uint8_t fb_widget_dap_is_table_part(
    uint8_t is_row,
    uint8_t is_cell);
uint8_t fb_widget_dap_not_outer_doc(
    uint8_t is_outer);
uint8_t fb_widget_dap_not_moving(
    uint8_t contains);
uint8_t fb_widget_dap_is_table_any(
    uint8_t is_tbl,
    uint8_t is_row,
    uint8_t is_cell);
uint8_t fb_widget_dap_has_pending_show(
    uint64_t pending);
uint8_t fb_widget_dap_no_root_id(
    uint64_t root_id);
uint8_t fb_widget_dap_no_proxy_entry(
    uint8_t has_entry);
uint8_t fb_widget_dap_no_root_proxy(
    uint8_t has_root);
uint8_t fb_widget_dap_invalid_event_type(
    uint32_t ev,
    uint32_t last_ev);
uint8_t fb_widget_dap_invalid_caret_off(
    int32_t off);
uint8_t fb_widget_dap_is_reorder_ev(
    uint32_t ev,
    uint32_t r1,
    uint32_t r2);
uint8_t fb_widget_tsd_is_iter_valid(
    int32_t status,
    int32_t valid_val);
uint8_t fb_widget_tsd_no_selcon_or_iter(
    uint8_t has_selcon,
    uint8_t has_iter);
uint8_t fb_widget_tsd_no_selection(
    uint8_t has_sel);
uint8_t fb_widget_tsd_is_collapsed(
    uint8_t collapsed);
uint8_t fb_widget_tsd_no_range_ptr(
    uint8_t has_range);
uint8_t fb_widget_tsd_no_parent_ptr(
    uint8_t has_parent);
uint8_t fb_widget_tsd_is_text_node(
    uint8_t is_text);
uint8_t fb_widget_tsd_block_contains(
    int32_t status,
    int32_t contains_val);
uint8_t fb_widget_tsd_range_collapsed(
    uint8_t collapsed);
uint8_t fb_widget_tsd_no_text_node(
    uint8_t has_text);
uint8_t fb_widget_tsd_has_ranges(
    uint32_t count);
uint8_t fb_widget_tsd_is_text_type(
    uint16_t node_type,
    uint16_t text_type);
uint8_t fb_widget_tsd_is_iter_done_prev(
    int32_t status,
    int32_t done_val);
uint8_t fb_widget_tsd_is_iter_done_flag(
    uint8_t is_done);
uint8_t fb_widget_esc_has_sel_ranges(
    uint32_t count);
uint8_t fb_widget_esc_range_not_collapsed(
    uint8_t collapsed);
uint8_t fb_widget_esc_fail_with_cb(
    uint8_t failed,
    uint8_t has_cb);
uint8_t fb_widget_esc_has_suggested(
    int32_t idx,
    int32_t len);
uint8_t fb_widget_esc_no_global(
    uint8_t has_global);
uint8_t fb_widget_esc_no_sc_guard(
    uint8_t has_sc);
uint8_t fb_widget_esc_not_updating_dict(
    uint8_t updating);
uint8_t fb_widget_esc_is_not_mail(
    uint32_t flags,
    uint32_t mail_mask);
uint8_t fb_widget_esc_dict_nonempty(
    uint8_t is_empty);
uint8_t fb_widget_esc_len_mismatch(
    uint64_t a,
    uint64_t b);
uint8_t fb_widget_esc_pref_mismatch(
    uint8_t matches);
uint8_t fb_widget_esc_is_parent_proc(
    uint8_t is_parent);
uint8_t fb_widget_racc_is_ref_zero(
    int32_t refcnt);
uint8_t fb_widget_racc_has_xpc_doc(
    uint8_t has_doc);
uint8_t fb_widget_racc_is_table_any(
    uint8_t is_tbl,
    uint8_t is_row,
    uint8_t is_cell);
uint8_t fb_widget_racc_not_outer_doc(
    uint8_t is_outer);
uint8_t fb_widget_racc_too_many_docs(
    uint32_t cnt);
uint8_t fb_widget_racc_single_child(
    uint32_t cnt);
uint8_t fb_widget_racc_is_embedded(
    uint8_t emb);
uint8_t fb_widget_racc_idx_eq(
    uint64_t idx,
    uint64_t target);
uint8_t fb_widget_racc_no_parent(
    uint8_t has_p);
uint8_t fb_widget_racc_no_fields(
    uint8_t has_f);
uint8_t fb_widget_racc_has_invalid_key(
    uint8_t has_ht,
    uint8_t has_gi);
uint8_t fb_widget_racc_is_initial_update(
    int32_t upd,
    int32_t init_val);
uint8_t fb_widget_racc_has_ht_parent(
    uint8_t has_p,
    uint8_t is_ht);
uint8_t fb_widget_racc_need_domain_or_no_fields(
    uint8_t need,
    uint8_t has_f);
uint8_t fb_widget_racc_is_non_empty_str(
    uint8_t is_empty);
uint8_t fb_widget_racc_has_cached_fields(
    uint8_t has_f);
uint8_t fb_widget_racc_is_not_nan_flag(
    uint8_t is_nan);
uint8_t fb_widget_racc_cannot_change_val(
    uint8_t has_num,
    uint8_t is_prog);
uint8_t fb_widget_racc_is_val_locked(
    uint64_t state,
    uint64_t mask);
uint8_t fb_widget_racc_below_min_val(
    uint8_t is_nan,
    double a_val,
    double min_val);
uint8_t fb_widget_racc_above_max_val(
    uint8_t is_nan,
    double a_val,
    double max_val);
uint8_t fb_widget_racc_no_lines(
    uint8_t has_lines);
uint8_t fb_widget_racc_is_single_line(
    uint32_t len,
    int32_t first_line);
uint8_t fb_widget_racc_has_next_line(
    uint32_t idx,
    uint32_t len);
uint8_t fb_widget_racc_is_line_end_gt(
    int32_t line_end,
    int32_t line_start);
uint8_t fb_widget_racc_need_prev_char_rect(
    uint8_t is_empty,
    int32_t line_end,
    int32_t line_start);
uint8_t fb_widget_racc_no_children_cnt(
    uint32_t cnt);
uint8_t fb_widget_racc_is_text_container(
    uint32_t role,
    uint32_t tc_role);
uint8_t fb_widget_racc_is_text_leaf_hit(
    uint8_t is_leaf);
uint8_t fb_widget_racc_no_continue_search(
    uint8_t cont);
uint8_t fb_widget_racc_is_outer_direct(
    uint8_t is_outer,
    int32_t which,
    int32_t direct_val);
uint8_t fb_widget_racc_is_outer_deepest(
    uint8_t is_outer,
    int32_t which,
    int32_t deep_val);
uint8_t fb_widget_racc_no_acc_ptr(
    uint8_t has_acc);
uint8_t fb_widget_racc_is_inner_doc(
    uint8_t has_doc);
uint8_t fb_widget_trec_no_surface(
    uint8_t has_s);
uint8_t fb_widget_trec_no_data_surface(
    uint8_t has_ds);
uint8_t fb_widget_trec_not_supported(
    uint8_t sup);
uint8_t fb_widget_trec_is_content_proc(
    uint8_t is_content);
uint8_t fb_widget_trec_no_ipc_image(
    uint8_t has_img);
uint8_t fb_widget_trec_is_supported_plat(
    uint8_t is_mac);
uint8_t fb_widget_hcb_no_img_tools(
    uint8_t has_t);
uint8_t fb_widget_hcb_no_stream(
    uint8_t has_s);
uint8_t fb_widget_hcb_skip_flavor(
    uint8_t is_txt,
    uint8_t is_html,
    uint8_t is_img);
uint8_t fb_widget_hcb_no_wide_str(
    uint8_t has_ws);
uint8_t fb_widget_hcb_no_png(
    uint8_t has_png);
uint8_t fb_widget_hcb_unsupported_flavor(
    uint8_t is_txt,
    uint8_t is_html);
uint8_t fb_widget_hcb_missing_data(
    uint8_t is_txt,
    uint8_t has_txt,
    uint8_t has_html);
uint8_t fb_widget_hcb_too_big(
    uint64_t threshold,
    uint8_t is_txt,
    uint64_t len);
uint8_t fb_widget_hcb_has_img_png(
    uint8_t has_img,
    uint8_t enc_ok);
uint8_t fb_widget_hcb_match_text(
    uint8_t is_txt,
    uint8_t has_txt);
uint8_t fb_widget_hcb_match_html(
    uint8_t is_html,
    uint8_t has_html);
uint8_t fb_widget_hcb_match_png(
    uint8_t is_png,
    uint8_t has_png);
uint8_t fb_widget_hcb_rv_failed(
    uint8_t failed);
uint8_t fb_widget_hcb_is_text_data(
    uint8_t is_txt);
uint8_t fb_widget_racc_has_last_match(
    uint8_t has_lm);
uint8_t fb_widget_racc_is_direct_with_match(
    int32_t which,
    int32_t direct_val,
    uint8_t has_lm);
uint8_t fb_widget_racc_is_deep_orphan(
    int32_t which,
    int32_t deep_val,
    uint8_t has_lm,
    uint8_t is_doc,
    uint8_t is_anc);
uint8_t fb_widget_racc_no_parent_or_doc(
    uint8_t has_p,
    uint8_t is_doc);
uint8_t fb_widget_racc_not_doc_early(
    uint8_t is_doc);
uint8_t fb_widget_racc_no_outer_parent(
    uint8_t has_p,
    uint8_t is_outer);
uint8_t fb_widget_racc_bad_scroll_len(
    uint8_t has_sp,
    uint64_t len);
uint8_t fb_widget_racc_bad_vv_len(
    uint8_t has_vp,
    uint64_t len);
uint8_t fb_widget_racc_is_fixed_atom(
    uint8_t eq);
uint8_t fb_widget_racc_is_hidden_atom(
    uint8_t eq);
uint8_t fb_widget_racc_is_clipped_flag(
    uint8_t clipped);
uint8_t fb_widget_racc_is_remote_child(
    uint8_t has_c,
    uint8_t is_remote);
uint8_t fb_widget_racc_empty_no_offset(
    uint8_t is_empty,
    uint8_t no_off);
uint8_t fb_widget_racc_is_contents_disp(
    uint8_t eq);
uint8_t fb_widget_racc_has_offset_opt(
    uint8_t is_some);
uint8_t fb_widget_racc_walk_remote(
    uint8_t has_acc,
    uint8_t is_remote);
uint8_t fb_widget_racc_hit_empty_bounds(
    uint8_t for_hit,
    uint8_t is_empty);
uint8_t fb_widget_racc_is_doc_node(
    uint8_t is_doc);
uint8_t fb_widget_racc_not_fixed_cont(
    uint8_t fixed);
uint8_t fb_widget_racc_need_hit_clip(
    uint8_t for_hit,
    uint8_t has_scroll,
    uint8_t is_ovh);
uint8_t fb_widget_racc_has_top_doc(
    uint8_t has_top);
uint8_t fb_widget_racc_has_app_units(
    uint8_t has_au);
uint8_t fb_widget_racc_no_fields_bounds(
    uint8_t has_f);
uint8_t fb_widget_racc_has_rect_opt(
    uint8_t has_r);
uint8_t fb_widget_racc_no_offset_opt(
    uint8_t has_o);
uint8_t fb_widget_racc_no_matrix_opt(
    uint8_t has_m);
uint8_t fb_widget_racc_has_hash(
    int32_t idx,
    int32_t len);
uint8_t fb_widget_racc_is_rel_child_of(
    uint32_t rel,
    uint32_t target);
uint8_t fb_widget_racc_is_rel_parent_of(
    uint32_t rel,
    uint32_t target);
uint8_t fb_widget_racc_is_rel_member_of(
    uint32_t rel,
    uint32_t target);
uint8_t fb_widget_racc_is_rel_errmsg(
    uint32_t rel,
    uint32_t target);
uint8_t fb_widget_racc_is_rel_invalid(
    uint8_t has_raw,
    uint64_t state,
    uint64_t inv_bit);
uint8_t fb_widget_racc_rel_mismatch(
    uint8_t eq,
    uint8_t has_valid_tag,
    uint8_t tag_eq);
uint8_t fb_widget_racc_want_details_mismatch(
    uint8_t is_details,
    uint8_t want_details);
uint8_t fb_widget_racc_is_rel_labelled_by(
    uint32_t rel,
    uint32_t target);
uint8_t fb_widget_racc_is_rel_label_for(
    uint32_t rel,
    uint32_t target);
uint8_t fb_widget_racc_text_no_slice(
    uint32_t start_off,
    uint32_t len);
uint8_t fb_widget_racc_is_html_br(
    uint8_t is_br);
uint8_t fb_widget_racc_rel_domain_off(
    uint8_t active);
uint8_t fb_widget_racc_should_add_rels(
    uint8_t has_targets,
    uint64_t len);
uint8_t fb_widget_racc_no_rev_rels(
    uint8_t has_entry);
uint8_t fb_widget_racc_no_affected(
    uint8_t has_acc);
uint8_t fb_widget_racc_empty_fwd_list(
    uint64_t len);
uint8_t fb_widget_racc_no_text_fields(
    uint8_t has_f);
uint8_t fb_widget_racc_no_text_attr(
    uint8_t has_t);
uint8_t fb_widget_racc_char_idx_in_bounds(
    int32_t idx,
    int32_t len);
uint8_t fb_widget_racc_is_rel_match(
    uint8_t has_match);
uint8_t fb_widget_racc_is_name_empty(
    uint8_t is_empty);
uint8_t fb_widget_racc_has_ancestor(
    uint8_t has_anc);
uint8_t fb_widget_racc_has_direct_ids(
    uint8_t has_ids);
uint8_t fb_widget_esc_no_sc_uninit(
    uint8_t has_sc);
uint8_t fb_widget_esc_no_sc_update(
    uint8_t has_sc);
uint8_t fb_widget_esc_not_html_ed(
    uint8_t is_html);
uint8_t fb_widget_esc_is_mail_ed(
    uint8_t is_mail);
uint8_t fb_widget_esc_no_edit_host(
    uint8_t has_host);
uint8_t fb_widget_esc_no_parent_doc(
    uint8_t has_doc);
uint8_t fb_widget_esc_no_root_elem(
    uint8_t has_root);
uint8_t fb_widget_esc_stale_fetcher(
    uint32_t fg,
    uint32_t cur);
uint8_t fb_widget_esc_has_fetcher_cb(
    uint8_t has_cb);
uint8_t fb_widget_esc_has_content_lang(
    uint8_t is_empty);
uint8_t fb_widget_esc_is_abort_err(
    uint32_t err,
    uint32_t abort_val);
uint8_t fb_widget_esc_has_try_dict(
    uint8_t is_empty);
uint8_t fb_widget_esc_has_app_locale(
    uint8_t is_empty);
uint8_t fb_widget_esc_has_sys_locale(
    uint8_t is_empty);
uint8_t fb_widget_esc_did_append_dict(
    uint8_t appended);
uint8_t fb_widget_esc_is_matched_eq(
    uint8_t eq);
uint8_t fb_widget_racc_has_fields_dom(
    uint8_t has_f);
uint8_t fb_widget_racc_is_scrollable_ok(
    uint8_t has_f,
    uint8_t has_attr);
uint8_t fb_widget_racc_is_popover_ok(
    uint8_t has_f,
    uint8_t has_attr);
uint8_t fb_widget_racc_is_editable_bit(
    uint64_t raw_state,
    uint64_t bit);
uint8_t fb_widget_racc_has_outer_doc(
    uint8_t has_o);
uint8_t fb_widget_racc_not_hypertext(
    uint8_t is_ht);
uint8_t fb_widget_racc_bc_inactive(
    uint8_t has_bc,
    uint8_t active);
uint8_t fb_widget_racc_not_top_level(
    uint8_t is_top);
uint8_t fb_widget_racc_is_offscreen_self(
    uint8_t not_doc,
    uint8_t contains);
uint8_t fb_widget_racc_no_acc_svc(
    uint8_t has_svc);
uint8_t fb_widget_racc_has_item_count(
    uint32_t cnt);
uint8_t fb_widget_racc_is_hierarchical(
    uint8_t h);
uint8_t fb_widget_racc_valid_cell_idx(
    int32_t idx);
uint8_t fb_widget_racc_is_layout_guess(
    uint8_t g);
uint8_t fb_widget_racc_is_generic_roledesc(
    uint8_t is_roledesc,
    uint8_t is_braille,
    uint8_t is_gen);
uint8_t fb_widget_racc_has_custom_actions(
    uint8_t has_a);
uint8_t fb_widget_racc_is_details_flag(
    uint8_t has_flag,
    uint8_t val);
uint8_t fb_widget_racc_has_details_from(
    uint8_t is_empty);
uint8_t fb_widget_racc_is_explicit_name(
    uint8_t not_subtree,
    uint8_t not_void);
uint8_t fb_widget_racc_is_doc_parent_bad(
    uint8_t has_p,
    uint8_t is_remote);
uint8_t fb_widget_tsd_is_done_status(
    int32_t status,
    int32_t done_val);
uint8_t fb_widget_tsd_no_selcon_set(
    uint8_t has_sc);
uint8_t fb_widget_tsd_is_sel_start(
    uint64_t i,
    uint64_t start_i);
uint8_t fb_widget_tsd_is_inserted_txt(
    uint8_t ins);
uint32_t fb_widget_tsd_sel_len_diff(
    uint32_t end_off,
    uint32_t start_off);
uint8_t fb_widget_tsd_has_sel_len(
    uint32_t sel_len);
uint8_t fb_widget_tsd_need_split_start(
    uint32_t start_off,
    uint32_t entry_off);
uint8_t fb_widget_tsd_start_lt_end(
    uint64_t start_i,
    uint64_t end_i);
uint8_t fb_widget_tsd_is_sel_end(
    uint64_t i,
    uint64_t end_i);
uint8_t fb_widget_tsd_need_split_end(
    uint32_t end_off,
    uint32_t entry_end);
uint8_t fb_widget_tsd_end_eq_entry_end(
    uint32_t end_off,
    uint32_t entry_end);
uint8_t fb_widget_tsd_is_mid_entry(
    uint64_t i,
    uint64_t start_i,
    uint64_t end_i);
uint8_t fb_widget_tsd_no_ed_or_sel(
    uint8_t has_ed,
    uint8_t sel_set);
uint8_t fb_widget_tsd_is_sel_collapsed(
    uint8_t coll);
uint8_t fb_widget_tsd_has_extent_ptr(
    uint8_t has_ext);
uint8_t fb_widget_tsd_has_orig_nodes(
    uint8_t has_s,
    uint8_t has_e);
uint8_t fb_widget_tsd_extent_changed(
    uint64_t s1,
    uint64_t s2,
    uint64_t e1,
    uint64_t e2);
uint8_t fb_widget_tsd_iter_not_done(
    int32_t status,
    int32_t done_val);
uint8_t fb_widget_tsd_no_valid_entry(
    uint8_t has_entry);
uint8_t fb_widget_tsd_was_not_collapsed(
    uint8_t was_coll);
uint8_t fb_widget_racc_has_aria_attrs(
    uint8_t has_a);
uint8_t fb_widget_racc_is_atomic_true(
    uint8_t eq);
uint8_t fb_widget_racc_has_action_fields(
    uint8_t has_f);
uint8_t fb_widget_racc_has_any_primary(
    uint8_t has_p,
    uint8_t has_a);
uint8_t fb_widget_racc_has_action_anc(
    uint8_t has_p,
    uint8_t has_a);
uint8_t fb_widget_racc_is_case_one_action(
    uint8_t has_p,
    uint8_t has_a,
    uint8_t has_ld);
uint8_t fb_widget_racc_bad_action_idx(
    uint8_t cnt,
    uint8_t idx);
uint8_t fb_widget_racc_sel_out_of_range(
    int32_t sel_cnt,
    int32_t sel_num);
uint8_t fb_widget_racc_has_group_info(
    uint8_t has_gi);
uint8_t fb_widget_racc_no_group_fields(
    uint8_t has_f);
uint8_t fb_widget_racc_is_radio_btn(
    uint8_t is_r);
uint8_t fb_widget_racc_is_self_ptr(
    uint64_t a,
    uint64_t b);
uint8_t fb_widget_racc_has_primary_ok(
    uint8_t has_f,
    uint8_t has_attr);
uint8_t fb_widget_racc_already_focused(
    uint64_t a,
    uint64_t b);
uint8_t fb_widget_racc_no_embedder_rem(
    uint8_t has_rem);
uint8_t fb_widget_racc_is_top_in_content(
    uint8_t is_top);
uint8_t fb_widget_racc_has_live_ptr(
    uint8_t has_p);
uint8_t fb_widget_racc_has_relevant_ptr(
    uint8_t has_p);
uint8_t fb_widget_racc_has_atomic_ptr(
    uint8_t has_p);
uint8_t fb_widget_racc_has_busy_ptr(
    uint8_t has_p);
uint8_t fb_widget_tsd_offset_eq(
    uint32_t a,
    uint32_t b);
uint8_t fb_widget_tsd_end_eq(
    uint32_t a,
    uint32_t b);
uint8_t fb_widget_tsd_has_next_idx(
    uint64_t len,
    uint64_t next_idx);
uint8_t fb_widget_tsd_no_ins_entry(
    uint8_t has_e);
uint8_t fb_widget_tsd_ins_entry_mismatch(
    uint8_t is_ins,
    uint32_t off_a,
    uint32_t off_b);
uint8_t fb_widget_tsd_no_dom_sel(
    uint8_t has_sel);
uint8_t fb_widget_tsd_end_gt_start(
    uint32_t entry_end,
    uint32_t sel_start);
uint8_t fb_widget_tsd_same_text_ptr(
    uint64_t a,
    uint64_t b);
uint8_t fb_widget_tsd_is_entry_valid(
    uint8_t valid);
uint8_t fb_widget_tsd_no_iter_or_nontext(
    uint8_t has_iter,
    uint8_t is_text);
uint8_t fb_widget_tsd_is_nothing_idx(
    uint8_t is_nothing);
uint8_t fb_widget_tsd_iter_cur_deleted(
    uint8_t has_n,
    uint8_t same_n,
    uint8_t not_done);
uint8_t fb_widget_tsd_join_bad_type(
    uint8_t in_text,
    uint8_t is_text);
uint8_t fb_widget_tsd_join_bad_order(
    uint64_t joined,
    uint64_t removed);
uint8_t fb_widget_tsd_no_range_or_out(
    uint8_t has_r,
    uint8_t has_out);
uint8_t fb_widget_tsd_no_doc_root(
    uint8_t has_doc);
uint8_t fb_widget_tsd_is_html_xhtml(
    uint8_t is_h);
uint8_t fb_widget_tsd_is_xul_root(
    uint8_t has_r,
    uint8_t is_xul);
uint8_t fb_widget_tsd_no_content_node(
    uint8_t has_n);
uint8_t fb_widget_tsd_no_parent_arg(
    uint8_t has_p);
uint8_t fb_widget_tsd_no_body_node(
    uint8_t has_b);
uint8_t fb_widget_tsd_no_filtered_iter(
    uint8_t has_i);
uint8_t fb_widget_tsd_no_cur_node(
    uint8_t has_n);
uint8_t fb_widget_tsd_pick_valid_text(
    uint8_t has_prev,
    uint8_t has_next);
uint8_t fb_widget_tsd_did_skip(
    uint8_t has_iter,
    uint8_t skipped);
uint8_t fb_widget_tsd_same_parent_ptr(
    uint64_t p1,
    uint64_t p2);
uint8_t fb_widget_tsd_same_host_ptr(
    uint64_t h1,
    uint64_t h2);
uint8_t fb_widget_tsd_no_sel_con(
    uint8_t has_sc);
uint8_t fb_widget_tsd_no_new_sel_start(
    uint8_t is_set);
uint8_t fb_widget_tsd_sel_zero_len(
    uint32_t len);
uint8_t fb_widget_tsd_no_sel_obj(
    uint8_t has_s);
uint8_t fb_widget_tsd_sel_out_args_bad(
    uint8_t has_st,
    uint8_t has_off,
    uint8_t has_len);
uint8_t fb_widget_tsd_doc_or_sc_bad(
    uint8_t has_doc,
    uint8_t has_sc);
uint8_t fb_widget_tsd_collapsed_outside(
    int32_t e1s1,
    int32_t e2s1);
uint8_t fb_widget_tsd_uncoll_no_intersect(
    uint32_t rc,
    int32_t e1s2,
    int32_t e2s1);
uint8_t fb_widget_tsd_uncoll_classify(
    uint32_t rc,
    int32_t e1s1,
    int32_t e2s2);
uint8_t fb_widget_tsd_range_ep_bad(
    uint8_t has_r,
    uint8_t has_sc,
    uint8_t has_ec,
    uint8_t has_eo);
uint8_t fb_widget_tsd_split_off_bad(
    uint32_t off,
    uint32_t len);
uint8_t fb_widget_tsd_did_del_skip(
    uint8_t failed,
    uint8_t has_child,
    uint8_t is_content);
uint8_t fb_widget_tsd_did_join_skip(
    uint8_t valid_pt,
    uint8_t is_content);
uint8_t fb_widget_racc_sel_continue(
    uint8_t has_sel,
    uint32_t idx,
    uint32_t target);
uint8_t fb_widget_racc_sel_is_selected(
    uint8_t has_sel,
    uint64_t state,
    uint64_t flag);
uint8_t fb_widget_racc_not_multisel(
    uint64_t state,
    uint64_t flag);
uint8_t fb_widget_racc_is_table_role(
    uint8_t is_tbl);
uint8_t fb_widget_racc_is_table_cell(
    uint8_t is_cell);
uint8_t fb_widget_racc_has_layout_guess(
    uint8_t has_f,
    uint8_t has_lg,
    uint8_t lg_val);
uint8_t fb_widget_racc_no_fields_for_ht(
    uint8_t has_fields);
uint8_t fb_widget_racc_ht_offsets_hit(
    uint8_t has_fields,
    uint8_t has_off);
uint8_t fb_widget_racc_has_int_aria_attrs(
    uint8_t has_a);
uint8_t fb_widget_racc_has_int_aria(
    uint8_t has_a,
    uint8_t has_v);
uint8_t fb_widget_racc_role_attr_match(
    uint64_t a1,
    uint64_t a2);
uint8_t fb_widget_racc_has_role_map(
    uint8_t has_rm);
uint8_t fb_widget_racc_not_empty_atom(
    uint64_t a1,
    uint64_t a2);
uint8_t fb_widget_racc_aria_atom_eq(
    uint64_t a1,
    uint64_t a2);
uint8_t fb_widget_racc_has_str_aria_val(
    uint8_t has_a,
    uint8_t has_v);
uint8_t fb_widget_racc_lang_ht_or_txt(
    uint8_t is_ht,
    uint8_t is_txt);
uint8_t fb_widget_racc_has_txt_attrs(
    uint8_t has_ta);
uint8_t fb_widget_racc_no_fields_for_act(
    uint8_t has_fields);
uint8_t fb_widget_racc_has_custom_act(
    uint8_t has_act,
    uint8_t act_val);
uint8_t fb_widget_racc_tbl_guess_val(
    uint8_t has_lg,
    uint8_t val);
uint8_t fb_widget_dap_no_text_target(
    uint8_t has_t);
uint8_t fb_widget_dap_no_acc_obs(
    uint8_t has_obs);
uint8_t fb_widget_dap_mut_result_fail(
    uint8_t ok);
uint8_t fb_widget_dap_need_init_tree(
    uint8_t is_sd,
    uint8_t init_done);
uint8_t fb_widget_dap_sel_ev_bad_type(
    uint32_t ev_type,
    uint32_t last_ev);
uint8_t fb_widget_dap_sel_ev_missing(
    uint8_t has_t,
    uint8_t has_w);
uint8_t fb_widget_dap_scroll_ev_bad_type(
    uint64_t ev_type,
    uint64_t last_ev);
uint8_t fb_widget_dap_no_scroll_target(
    uint8_t has_t);
uint8_t fb_widget_dap_no_cache_remote(
    uint8_t has_r);
uint8_t fb_widget_dap_cache_apply_fail(
    uint8_t ok);
uint8_t fb_widget_dap_no_sel_chg_remote(
    uint8_t has_r);
uint8_t fb_widget_dap_no_unsel_chg_remote(
    uint8_t has_r);
uint8_t fb_widget_dap_no_announce_target(
    uint8_t has_t);
uint8_t fb_widget_dap_no_text_sel_target(
    uint8_t has_t);
uint8_t fb_widget_dap_role_idx_invalid(
    uint8_t valid);
uint8_t fb_widget_dap_role_disallowed(
    uint8_t has_e,
    uint8_t allowed);
uint8_t fb_widget_dap_bind_id_zero(
    uint64_t id);
uint8_t fb_widget_dap_child_doc_sd(
    uint8_t is_sd);
uint8_t fb_widget_dap_embedder_mismatch(
    uint8_t has_wgp,
    uint64_t wgp,
    uint64_t mgr);
uint8_t fb_widget_dap_add_has_parent(
    uint8_t has_p);
uint8_t fb_widget_dap_add_is_toplevel(
    uint8_t is_top);
uint8_t fb_widget_dap_add_is_sd(
    uint8_t is_sd);
uint8_t fb_widget_dap_outer_doc_invalid(
    uint8_t is_outer,
    uint32_t cc,
    uint8_t first_is_doc);
uint8_t fb_widget_dap_should_create_proxy(
    uint8_t creating,
    uint8_t is_print);
uint8_t fb_widget_dap_need_add_pending(
    uint8_t has_e);
uint8_t fb_widget_dap_destroy_live_miss(
    uint8_t has_doc);
uint8_t fb_widget_dap_destroy_is_table(
    uint8_t is_tbl);
uint8_t fb_widget_dap_destroy_is_top(
    uint8_t is_top);
uint8_t fb_widget_dap_actor_destroy_sd(
    uint8_t is_sd,
    uint8_t has_rp);
uint8_t fb_widget_dap_check_tree_bad(
    uint8_t has_c,
    uint64_t pdoc,
    uint64_t self_ptr);
uint8_t fb_widget_dap_no_focus_target(
    uint8_t has_p);
uint8_t fb_widget_dap_caret_non_empty(
    uint8_t is_empty);
uint8_t fb_widget_dap_range_acc_bad(
    uint8_t has_s,
    uint8_t has_e,
    uint8_t s_ht,
    uint8_t e_ht);
uint8_t fb_widget_dap_range_off_oob(
    int32_t off,
    uint32_t cnt);
uint8_t fb_widget_dap_no_outer_focus(
    uint8_t has_o);
uint8_t fb_widget_dap_url_skip_scheme(
    uint8_t is_data,
    uint8_t is_blob);
uint8_t fb_widget_dap_url_expose_fail(
    uint8_t failed,
    uint8_t has_uri);
uint8_t fb_widget_dap_rel_top_child_of(
    uint8_t is_child_of,
    uint8_t is_top);
uint8_t fb_widget_dap_get_from_bad(
    uint8_t has_doc,
    uint8_t allow_sd,
    uint8_t is_sd);
uint8_t fb_widget_dap_allow_print_doc(
    uint8_t is_print,
    uint8_t pref_on);
uint8_t fb_widget_hedc_is_enabled(
    uint8_t is_ro,
    uint8_t has_ed,
    uint8_t is_html);
uint8_t fb_widget_hedc_param_missing(
    uint8_t is_nothing);
uint8_t fb_widget_hedc_need_html_editor(
    uint8_t is_ro_cmd,
    uint8_t is_html);
uint8_t fb_widget_hedc_no_exposed_root(
    uint8_t has_root);
uint8_t fb_widget_hedc_in_native_anon(
    uint8_t in_anon);
uint8_t fb_widget_hedc_ro_unchanged(
    uint8_t cur_ro,
    uint8_t new_ro);
uint8_t fb_widget_hedc_cstring_void(
    uint8_t is_void);
uint8_t fb_widget_hedc_no_editor_for_state(
    uint8_t has_ed);
uint8_t fb_widget_hedc_not_html_for_state(
    uint8_t is_html);
uint8_t fb_widget_hedc_get_params_fail(
    uint8_t failed);
uint8_t fb_widget_hedc_no_html_editor(
    uint8_t has_he);
uint8_t fb_widget_hedc_set_bool_invert(
    uint8_t val);
uint8_t fb_widget_hedc_obs_has_session(
    uint8_t has_sess,
    uint8_t has_ed);
uint8_t fb_widget_hedc_obs_no_editor(
    uint8_t has_ed);
uint8_t fb_widget_hedc_obs_no_doc(
    uint8_t has_doc);
uint8_t fb_widget_hedc_obs_no_uri(
    uint8_t has_uri);
uint8_t fb_widget_hedc_no_para_he(
    uint8_t has_he);
uint8_t fb_widget_hedc_no_resizer_he(
    uint8_t has_he);
uint8_t fb_widget_hedc_no_tbl_he(
    uint8_t has_he);
uint8_t fb_widget_hedc_no_abs_he(
    uint8_t has_he);
uint8_t fb_widget_tat_no_ht_content(
    uint8_t has_c);
uint8_t fb_widget_tat_no_root_frame(
    uint8_t has_f);
uint8_t fb_widget_tat_no_offset_elm(
    uint8_t has_e);
uint8_t fb_widget_tat_is_str_nonempty(
    uint8_t is_empty);
uint8_t fb_widget_tat_invalid_kind(
    int32_t idx);
uint8_t fb_widget_tat_bg_has_alpha(
    uint8_t alpha);
uint8_t fb_widget_tat_no_parent_frame(
    uint8_t has_p);
uint8_t fb_widget_tat_parent_is_root(
    uint64_t p,
    uint64_t root);
uint8_t fb_widget_tat_has_frame(
    uint8_t has_f);
uint8_t fb_widget_tat_is_autogen_role(
    uint32_t role,
    uint32_t static_r,
    uint32_t marker_r);
uint8_t fb_widget_tat_has_aria_or_layout(
    uint8_t has_aria,
    uint8_t has_layout);
uint8_t fb_widget_tat_pick_aria_over_layout(
    uint8_t has_aria);
uint8_t fb_widget_tat_clear_inherited_pos(
    uint8_t has_aria,
    uint8_t eq_root);
uint8_t fb_widget_tat_pos_is_nothing(
    uint8_t is_nothing);
uint8_t fb_widget_tat_aria_pos_kind(
    int32_t idx);
uint8_t fb_widget_tat_pct_to_pos(
    float pct);
uint8_t fb_widget_tat_coord_to_pos(
    int32_t coord);
uint8_t fb_widget_tat_is_sup_sub_tag(
    uint8_t is_sup,
    uint8_t is_sub);
uint8_t fb_widget_tat_decor_has_underline(
    uint8_t is_ul);
uint8_t fb_widget_tat_decor_has_strike(
    uint8_t is_lt);

/* Wave 47: StandardURL, Cache2 Metadata/Chunk/Telemetry/AltData & TXTToHTML (Pure Blood) */
int32_t fb_url_is_ascii_domain_safe(
    const uint8_t *host_ptr,
    uint64_t host_len);

int32_t fb_url_is_special_protocol(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_find_path_backslash(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_pos);

uint32_t fb_cache_enc_meta_phys_offset(
    uint32_t logical_size,
    uint32_t chunk_size,
    uint32_t block_overhead);

int32_t fb_cache_decode_meta_trailer(
    uint32_t version_word,
    uint32_t offset_word,
    uint32_t max_version,
    uint32_t chunk_size,
    uint32_t block_overhead,
    uint8_t *out_encrypted,
    uint32_t *out_logical_size,
    uint32_t *out_phys_offset,
    uint32_t *out_trailer_words);

uint32_t fb_cache_chunk_buf_size(
    uint32_t req,
    uint32_t min_size,
    uint32_t max_size);

uint32_t fb_cache_hit_rate_bucket(
    uint32_t hits,
    uint32_t misses);

int32_t fb_cache_parse_alt_data_info(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t expected_version,
    int64_t *out_offset,
    uint64_t *out_type_off);

int32_t fb_net_txt_is_space_u16(
    uint16_t ch);

int32_t fb_net_txt_is_bidi_fmt_u16(
    uint16_t ch);

/* Wave 48: Certificate Transparency (RFC 6962/bis) & OCSP Cache (Pure Blood) */
uint64_t fb_ct_required_embedded_scts(
    int64_t lifetime_secs);

int32_t fb_ct_log_was_qualified(
    uint8_t is_admissible,
    uint64_t sct_ts,
    uint64_t log_retire_ts,
    uint64_t cert_issuance_ts);

int32_t fb_ct_is_valid_hash_alg(
    uint8_t val);

int32_t fb_ct_is_valid_sig_alg(
    uint8_t val);

int32_t fb_ct_is_valid_sct_version(
    uint8_t val);

int32_t fb_ct_decode_sct_extensions(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *out_has_leaf,
    uint64_t *out_leaf_idx);

int32_t fb_ct_sig_params_match(
    uint8_t h1,
    uint8_t s1,
    uint8_t h2,
    uint8_t s2);

int32_t fb_ct_buffer_eq(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_ct_validate_inclusion_bounds(
    uint64_t tree_size,
    uint64_t leaf_index);

int32_t fb_sec_ocsp_len_le16(
    uint32_t len,
    uint8_t *out_lo,
    uint8_t *out_hi);

/* Wave 49: SSL Security Manager, PublicKeyPinning, CertOverride & WebTransport (Pure Blood) */
int32_t fb_sec_is_quoted_pair_symbol(
    int8_t ch);

int32_t fb_sec_is_newline_u16(
    uint16_t ch);

uint64_t fb_sec_canon_host_trimmed_len(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_sec_pinning_mode_clamp(
    uint32_t raw);

int32_t fb_sec_pinning_bucket(
    uint8_t is_moz,
    int32_t id,
    uint8_t passed);

int32_t fb_sec_is_psm_error(
    int32_t err,
    int32_t base,
    int32_t limit);

int64_t fb_sec_expire_time_from_max_age(
    uint64_t max_age,
    int64_t now_usec);

int32_t fb_sec_override_host_needs_brackets(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_sec_override_effective_port(
    int32_t port);

uint8_t fb_http_wt_err_from_nsresult(
    uint32_t ns_err,
    uint32_t base,
    uint32_t end);

/* Wave 50: EventTokenBucket, ThrottleQueue, SimpleBuffer, ProxyInfo & FileStreams (Pure Blood) */
uint64_t fb_net_tb_unit_cost(
    uint32_t events_per_sec,
    uint32_t max_hz,
    uint64_t usec_per_sec);

uint64_t fb_net_tb_max_credit(
    uint64_t unit_cost,
    uint32_t burst_size,
    uint64_t max_credit_cap);

uint32_t fb_net_tb_burst_avail(
    uint64_t credit,
    uint64_t unit_cost);

int32_t fb_net_tb_can_dispatch(
    uint64_t credit,
    uint64_t unit_cost);

uint32_t fb_net_tb_timer_wait_ms(
    uint64_t credit,
    uint64_t unit_cost,
    uint64_t usec_per_ms);

uint64_t fb_net_tb_add_credit(
    uint64_t credit,
    uint64_t elapsed_us,
    uint64_t max_credit);

int32_t fb_net_throttle_valid_rate(
    uint32_t mean_bps,
    uint32_t max_bps);

uint32_t fb_net_throttle_slice_avail(
    uint32_t total_bytes,
    uint32_t slice_bytes,
    uint32_t remaining);

uint64_t fb_net_simple_buf_write_chunk(
    uint64_t page_size,
    uint64_t write_off,
    uint64_t req_len);

uint64_t fb_net_simple_buf_read_chunk(
    uint64_t write_off,
    uint64_t read_off,
    uint64_t max_len,
    uint64_t already_read);

uint32_t fb_net_proxy_type_id(
    const uint8_t *type_ptr,
    uint64_t type_len);

uint32_t fb_net_proxy_resolve_flags(
    uint32_t flags,
    uint32_t resolve_flags,
    uint32_t tunnel_flag,
    uint32_t always_tunnel);

int64_t fb_net_file_modtime_ms(
    int64_t mod_usec);

/* Wave 51: DNS Packet/IPv4/IPv6/TRR, IDN Blocklist & Cache2 Frecency/Observer (Pure Blood) */
int32_t fb_net_dns_get_be16(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t idx,
    uint16_t *out_val);

int32_t fb_net_dns_get_be32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t idx,
    uint32_t *out_val);

int32_t fb_net_dns_ede_hard_fail(
    uint16_t code);

int32_t fb_net_dns_is_ipv4_loopback(
    uint32_t host_ip);

int32_t fb_net_dns_is_ipv4_local(
    uint32_t host_ip);

int32_t fb_net_dns_is_ipv4_shared(
    uint32_t host_ip);

int32_t fb_net_dns_is_ipv4_benchmark(
    uint32_t host_ip);

int32_t fb_net_dns_is_ipv6_local_prefix(
    uint16_t host_u16_0);

uint32_t fb_net_trr_clamp_mode(
    uint32_t val);

int32_t fb_cache_frecency_less(
    uint8_t a_null,
    uint8_t b_null,
    uint32_t a_frec,
    uint32_t b_frec);

int32_t fb_cache_frecency_eq(
    uint8_t a_null,
    uint8_t b_null,
    uint32_t a_frec,
    uint32_t b_frec);

float fb_cache_half_life_clamp(
    float hours);

int32_t fb_net_idn_blocklist_split_kind(
    uint16_t ch,
    uint16_t first,
    uint16_t last);

/* Wave 52: HTTP/3 Telemetry, HTTP/2 Priority, Auth/TE, Cookie & TLS/NTLM (Pure Blood) */
uint64_t fb_http_h3_crypto_alert_code(
    uint64_t error,
    uint8_t *out_bucket);

uint64_t fb_http_h3_transport_err_telemetry(
    uint64_t error,
    uint8_t *out_bucket);

uint64_t fb_http_h3_app_err_telemetry(
    uint64_t error);

uint32_t fb_http_auth_challenge_rank(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint8_t fb_http_auth_disabled_schemes_mask(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_http_h2_priority_dep_from_cos(
    uint32_t class_flags);

int32_t fb_http_is_chunked_final_coding(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_cookie_sanitize_samesite(
    uint32_t same_site);

uint32_t fb_cookie_effective_behavior(
    uint32_t cookie_behavior,
    uint8_t first_party_isolated);

uint8_t fb_sec_des_set_key_parity(
    uint8_t x);

int32_t fb_sec_read_le16(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint16_t *out_val);

int32_t fb_sec_read_le32(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_val);

uint32_t fb_sec_remap_pkix_probe_value(
    uint32_t probe_value);

int32_t fb_sec_cert_trust_has_any_flag(
    uint32_t ssl_flags,
    uint32_t email_flags,
    uint32_t obj_flags,
    uint32_t mask);

int32_t fb_sec_cert_trust_check_pair(
    uint32_t ssl_flags,
    uint32_t email_flags,
    uint8_t check_ssl,
    uint8_t check_email,
    uint32_t mask);

/* Wave 53: H2/Conn/Queue/ResponseHead, CacheFile, DNS, Dashboard & TLS (Pure Blood) */
int32_t fb_http_tx_comparator(
    uint8_t t1_blocking,
    uint8_t t2_blocking,
    int32_t t1_prio,
    int32_t t2_prio);

uint32_t fb_http_h2_room_for_more(
    uint32_t concurrent,
    uint32_t max_concurrent);

int32_t fb_http_h2_can_alloc_stream(
    uint32_t next_stream_id,
    uint64_t hash_count,
    uint64_t tunnel_len,
    uint32_t max_stream_id);

uint32_t fb_http_max_socket_count(
    uint32_t raw_max);

int32_t fb_http_conn_can_reuse_likely(
    uint8_t dont_reuse,
    uint32_t remaining_uses,
    uint32_t active_uses,
    uint8_t can_reuse_proto,
    uint8_t idle_lt_timeout);

uint32_t fb_http_conn_ttl_secs(
    uint32_t idle_time,
    uint32_t idle_timeout,
    uint32_t ticks_per_sec);

int32_t fb_http_expires_in_past(
    uint8_t has_max_age,
    uint8_t has_expires,
    uint8_t has_date,
    uint32_t expires_val,
    uint32_t date_val);

uint32_t fb_cache_file_size_in_k(
    int64_t file_size);

int32_t fb_cache_file_should_preload(
    uint32_t preload_count,
    uint64_t inputs_len,
    uint8_t preload_without_inputs,
    uint32_t chunk_index);

int64_t fb_cache_file_total_size(
    int64_t offset,
    int64_t size,
    uint8_t is_alt_data,
    int64_t alt_data_offset,
    int64_t data_size);

int32_t fb_net_dns_is_same_name(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_net_is_quic_peer_id(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint16_t fb_sec_ct_info_to_status(
    uint8_t enabled,
    uint8_t has_compliance,
    uint32_t compliance);

int32_t fb_sec_sock_ctl_check_err_state(
    uint8_t canceled,
    int32_t err_code);

int32_t fb_sec_hdr_accept_char(
    uint8_t cur,
    uint8_t expected);

/* Wave 54: IDN Script Combo, H2/Chunked/CC/AuthCache & Cookie Validation (Pure Blood) */
int32_t fb_net_idn_script_combo_step(
    int32_t saved_script,
    int32_t script_idx,
    int32_t *out_next);

uint64_t fb_net_dns_name_strip_dot_len(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_http_h2_wire_stream_id(
    uint32_t stream_id,
    uint8_t is_reserved_by_remote);

uint32_t fb_http_chunk_read_amt(
    uint32_t chunk_remaining,
    uint32_t count);

uint32_t fb_http_chunk_line_len(
    uint8_t has_nl,
    uint32_t nl_off,
    uint32_t count);

int32_t fb_http_cc_seconds_result(
    uint8_t has_val,
    uint32_t default_val);

int32_t fb_http_auth_path_covered(
    const uint8_t *new_ptr,
    uint64_t new_len,
    const uint8_t *existing_ptr,
    uint64_t existing_len);

int32_t fb_cookie_should_include_cross_site(
    int32_t same_site,
    uint8_t lax_by_default,
    uint8_t is_partitioned,
    uint8_t partition_foreign,
    uint8_t opt_in_partitioning,
    uint8_t using_storage_access,
    uint8_t on_3pcb_exception);

int32_t fb_cookie_partition_key_is_null_principal(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_cookie_validate_path(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_cookie_validate_domain_len(
    uint64_t host_len);

int32_t fb_cookie_validate_expiry_oversize(
    uint8_t is_session,
    int64_t maxage_cap,
    int64_t update_usec,
    int64_t expiry_msec);

int32_t fb_cookie_validate_non_same_site(
    uint32_t same_site,
    uint8_t lax_by_default,
    uint8_t is_foreign_and_not_addon);

uint64_t fb_cookie_check_domain_prefix_strip(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* Wave 55: HPACK, Redirect/Range/ORB/WS, ConnMgr, URL SegmentIs & H2 Flow (Pure Blood) */
uint8_t fb_http_hpack_extract_byte(
    uint8_t bits_left,
    uint8_t prev_byte,
    uint8_t cur_byte);

int32_t fb_http_has_conn_based_auth(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_should_rewrite_redirect_to_get(
    uint32_t status,
    uint8_t is_post,
    uint8_t is_head);

uint64_t fb_http_wt_dgram_remaining_bytes(
    uint64_t queued_bytes,
    uint64_t max_bytes);

int32_t fb_http_is_resumable_range(
    int64_t partial_len,
    int64_t content_len,
    uint8_t ignore_missing,
    uint8_t has_ce,
    uint8_t has_weak_etag,
    uint8_t head_resumable,
    uint8_t custom_cond,
    uint8_t no_store);

int32_t fb_http_is_weak_etag(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_http_max_persist_conns(
    uint8_t using_http_proxy,
    uint8_t using_connect,
    uint32_t max_per_proxy,
    uint32_t max_per_host);

int32_t fb_http_be_conservative_proxy(
    uint8_t pref_conservative,
    uint8_t has_proxy,
    uint8_t proxy_host_empty);

int32_t fb_http_tx_eligible_for_throttling(
    uint32_t cos_flags,
    uint32_t throttleable_bit,
    uint32_t exclude_mask);

int32_t fb_http_is_websocket_upgrade_hdr(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint64_t fb_http_h2_local_unacked(
    uint64_t local_unacked,
    uint64_t undelivered);

int32_t fb_http_is_opaque_safelisted_exact(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_segment_eq(
    const uint8_t *a_ptr,
    uint32_t a_pos,
    int32_t a_len,
    const uint8_t *b_ptr,
    uint32_t b_pos,
    int32_t b_len,
    uint8_t ignore_case);

uint16_t fb_net_ws_result_to_close_code(
    uint8_t succeeded,
    uint8_t err_kind);

/* Wave 56: nsNetUtil (PNA/Preload/About/Special), HTTP/3 Headers & Range/Tailing (Pure Blood) */
int32_t fb_net_is_font_mime_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_is_script_like_or_invalid_as_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_scheme_is_special(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_is_localhost_access(
    uint32_t parent_space,
    uint32_t target_space);

int32_t fb_net_is_private_network_access(
    uint32_t parent_space,
    uint32_t target_space);

int32_t fb_net_is_local_or_private_access(
    uint32_t parent_space,
    uint32_t target_space);

int32_t fb_net_is_about_blank_exact(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_is_about_srcdoc_exact(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_is_about_blank_or_srcdoc_name(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_http_find_end_of_headers(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t avail,
    uint32_t *out_consumed);

int32_t fb_http_is_subrange_header(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_eligible_for_tailing(
    uint32_t flags,
    uint8_t is_nav,
    uint32_t tail_bit,
    uint32_t forbid_mask,
    uint32_t unblocked_bit,
    uint32_t tail_allowed_bit);

int32_t fb_net_resolve_real_port(
    int32_t explicit_port,
    int32_t default_port);

uint64_t fb_net_ipv6_host_trimmed_len(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* Wave 57: nsIOService/LNA, Fetch/Blank, DNS AddressSpace/TRR, Cache2 & CT (Pure Blood) */
int32_t fb_net_iosvc_ext_proto_class(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_lna_domain_matches_pattern(
    const uint8_t *dom_ptr,
    uint64_t dom_len,
    const uint8_t *pat_ptr,
    uint64_t pat_len);

int32_t fb_net_is_blank_name_exact(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_is_fetch_scheme_str(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_url_is_ipv6_host_literal(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_net_dns_addr_ip_space(
    uint8_t is_ip,
    uint8_t bench_is_local,
    uint8_t is_bench,
    uint8_t is_loopback,
    uint8_t is_any,
    uint8_t is_local,
    uint8_t is_shared);

int32_t fb_net_dns_ipv4_is_any(
    uint32_t host_ip);

int32_t fb_net_dns_is_ipv4_family(
    uint16_t family,
    uint16_t af_inet);

int32_t fb_net_dns_is_loopback_no_v4map(
    uint8_t is_v4,
    uint8_t is_v6,
    uint8_t ipv4_loopback,
    uint8_t ipv6_loopback);

int32_t fb_net_trr_has_usable_resp(
    uint8_t type_kind,
    uint8_t has_addrs,
    uint8_t is_txt_rec,
    uint8_t is_httpssvc_rec);

uint32_t fb_cache_meta_calc_size(
    uint32_t elements_size,
    uint32_t hash_count,
    uint32_t hash_elem_size,
    uint32_t hdr_size,
    uint32_t key_len);

int32_t fb_cache_index_is_usable(
    int32_t state);

int32_t fb_cache_file_is_write_in_progress(
    uint8_t mem_only,
    uint8_t data_dirty,
    uint8_t meta_dirty,
    uint8_t writing_meta,
    uint8_t opening,
    uint8_t has_output,
    uint32_t chunk_count);

uint64_t fb_ct_min_issuance_time(
    uint64_t cur_min,
    uint8_t is_admissible,
    uint64_t sct_ts);

/* Wave 58: TLS telemetry, Proxy IPv6/disable, SSLTokensCache, ConnectionEntry & CORS (Pure Blood) */
uint32_t fb_sec_tls_cipher_suite_bucket(
    uint16_t suite);

uint32_t fb_sec_tls_auth_curve_bucket(
    uint32_t curve_bits);

uint32_t fb_sec_tls_ecdhe_curve_bucket(
    uint32_t named_group);

uint32_t fb_sec_tls_version_bucket(
    uint16_t tls_version);

int32_t fb_sec_has_resumption_outcome(
    uint8_t tried_token,
    uint8_t has_session_info,
    uint8_t canceled_unclaimed);

int32_t fb_net_proxy_mask_ipv6_inplace(
    uint8_t *addr16_ptr,
    uint16_t mask_len);

int32_t fb_net_proxy_is_disabled_at(
    uint32_t now_dsec,
    uint32_t disabled_until);

uint32_t fb_net_ssl_token_record_size(
    uint32_t key_len,
    uint32_t payload_len,
    uint8_t has_hs_hashes,
    uint32_t hs_count,
    uint32_t succ_count,
    uint32_t cert_hash_len);

uint32_t fb_net_ssl_token_cert_size(
    uint32_t der_len,
    uint32_t cert_hash_len);

uint32_t fb_http_conn_total_active(
    uint32_t active_len,
    uint32_t unconnected_attempts);

int32_t fb_http_conn_restrict_eligible(
    uint8_t first_hop_ssl,
    uint8_t h2_enabled,
    uint8_t using_spdy,
    uint32_t pool_len,
    uint32_t active_len);

int32_t fb_http_conn_should_check_active_spdy(
    uint8_t using_spdy,
    uint32_t active_len,
    uint8_t https_proxy,
    uint8_t using_connect);

int32_t fb_http_cors_is_simple_method(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_http_cors_hosts_match_ci(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

/* Wave 59: TLS intolerance/flags, JAR manifest, LoadGroup, BackgroundFileSaver & UDP/H3 (Pure Blood) */
uint32_t fb_sec_tls_provider_max_version(
    uint32_t flags);

uint32_t fb_sec_tls_provider_fallback_limit(
    uint32_t flags);

int32_t fb_sec_tls_fallback_limit_reached(
    uint8_t is_insecure_site,
    uint16_t intolerant,
    uint16_t limit);

int32_t fb_sec_tls_intolerance_decision(
    uint16_t intolerant,
    uint16_t min_ver,
    uint8_t limit_reached,
    uint8_t has_entry,
    uint16_t entry_tol,
    uint16_t entry_intol);

int32_t fb_sec_jar_parse_attr_bounds(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_name_end,
    uint64_t *out_val_start);

int32_t fb_sec_jar_line_within_limits(
    uint64_t delta_len,
    uint64_t total_len);

int32_t fb_sec_jar_mf_header_eq(
    const uint8_t *src_ptr,
    uint64_t src_len,
    const uint8_t *exp_ptr,
    uint64_t exp_len);

uint32_t fb_net_loadgroup_merge_flags(
    uint32_t cur_flags,
    uint32_t group_flags,
    uint32_t default_flags);

uint32_t fb_net_loadgroup_merge_default_flags(
    uint32_t cur_flags,
    uint32_t default_flags);

int32_t fb_net_bgfs_pending_ops(
    uint8_t finish_req,
    uint8_t init_no_actual,
    uint8_t renamed_diff);

int32_t fb_http_udp_can_reuse(
    uint8_t error_failed,
    uint8_t dont_reuse,
    uint8_t has_session,
    uint8_t session_can_reuse);

int32_t fb_http_udp_is_connected_unusable(
    uint8_t experienced,
    uint8_t can_reuse);

int32_t fb_http_udp_can_direct_activate(
    uint8_t has_session,
    uint8_t can_reuse);

int32_t fb_net_udp_offline_block(
    uint8_t tearing_down,
    uint8_t is_offline,
    uint8_t disable_localhost,
    uint8_t is_loopback);

/* Wave 60: nsSimpleURI, InterceptedHttpChannel, TLSTransportLayer, ClientAuth, CertTree, Pump & ServerSocket (Pure Blood) */
uint64_t fb_url_simple_trim_c0_ws_len(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_simple_min_sep(
    int32_t query_pos,
    int32_t ref_pos);

int32_t fb_url_simple_is_javascript(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_url_simple_exceeds_max_len(
    uint32_t max_len,
    uint64_t len);

int32_t fb_url_simple_query_cut_params(
    int32_t spec_len,
    uint8_t has_query,
    int32_t query_sep,
    int32_t query_end,
    uint8_t has_ref,
    int32_t ref_sep,
    int32_t *out_start,
    int32_t *out_len);

int32_t fb_http_intercept_should_redirect(
    uint8_t will_redirect,
    uint8_t dont_follow);

int32_t fb_http_intercept_status_key(
    int32_t status,
    uint8_t *out_ptr,
    uint64_t out_cap,
    uint64_t *out_len);

int32_t fb_http_tls_should_wake_waiter(
    int32_t poll_result,
    uint8_t poll_called,
    int16_t out_flags,
    int16_t poll_except);

uint64_t fb_sec_client_auth_key_prefix_len(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_sec_cert_cmp_void(
    uint8_t a_void,
    uint8_t b_void);

int32_t fb_sec_cert_cmp_apply_order(
    int32_t result,
    uint8_t is_issued_desc);

uint32_t fb_net_pump_clamp_oda_avail(
    uint64_t avail);

int32_t fb_net_pump_is_closed_rv(
    uint32_t rv,
    uint32_t closed_rv);

int32_t fb_net_server_is_local(
    uint8_t is_unix_local,
    uint8_t is_loopback);

/* Wave 61: CacheFileInputStream, CacheEntry, CookieJarSettings, Establisher, PACMan, BaseChannel & EarlyHint (Pure Blood) */
int64_t fb_cache_istream_can_read(
    int64_t chunk_offset,
    int64_t chunk_data_size,
    uint8_t is_alt_data,
    int64_t alt_data_offset,
    int64_t pos);

int32_t fb_cache_entry_is_registered(
    int32_t reg_state);

int32_t fb_cache_entry_can_register(
    int32_t reg_state);

int32_t fb_cache_entry_defer_removal(
    uint8_t pinning_known,
    uint8_t pinned,
    uint8_t caller_pinned);

int32_t fb_cookie_is_reject_third_party_ctx(
    uint32_t behavior);

int32_t fb_http_est_refuse_local(
    uint8_t is_net_addr,
    uint8_t allow_1918,
    uint8_t is_local);

int32_t fb_http_inner_needs_ext_connect(
    uint8_t has_trans,
    uint8_t is_ws,
    uint8_t is_wt);

int32_t fb_net_pac_valid_for_wpad(
    int32_t proxy_cfg_type,
    uint8_t wpad_sys);

uint32_t fb_net_pac_clamp_extra_heap(
    int32_t extra_size);

uint32_t fb_net_basechan_add_replace_flag(
    uint32_t load_flags,
    uint32_t replace_bit);

uint32_t fb_net_basechan_strip_inherit_flag(
    uint32_t sec_flags,
    uint32_t force_inherit_bit);

int32_t fb_net_basechan_is_internal_redirect(
    uint32_t redirect_flags,
    uint32_t internal_mask);

int32_t fb_http_ehp_is_same_parent(
    uint64_t a_cp_id,
    uint64_t b_cp_id);

int32_t fb_http_ehp_matches_policy_mode(
    uint8_t uri_eq,
    uint8_t policy_eq,
    uint8_t mode_eq);

/* Wave 62: RFC 9842 Dictionary, RFC 9460 HTTPSVC, nsHostRecord & ConnectionInfo (Pure Blood) */
uint64_t fb_cache_dict_escaped_len(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_cache_dict_escape_meta(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t *dst_ptr,
    uint64_t dst_cap,
    uint64_t *out_len);

int32_t fb_cache_dict_can_match(
    uint8_t has_hash,
    uint8_t not_cached,
    uint32_t expiration,
    uint32_t now,
    uint32_t pat_len,
    uint32_t longest);

int32_t fb_cache_dict_is_reading(
    uint32_t users,
    uint8_t waiting_nonempty);

int32_t fb_cache_dict_meta_version_ok(
    uint32_t version,
    uint32_t expected);

int32_t fb_net_dns_svcb_cname_usable(
    uint8_t check_enabled,
    const uint8_t *cname_ptr,
    uint64_t cname_len,
    const uint8_t *svc_ptr,
    uint64_t svc_len);

int32_t fb_net_dns_svcb_port_usable(
    uint8_t has_port,
    uint16_t port);

int32_t fb_net_dns_svcb_alpn_usable(
    uint8_t is_not_supported,
    uint8_t is_h2,
    uint8_t is_h3,
    uint8_t no_h2,
    uint8_t no_h3,
    uint8_t h3_excluded);

int32_t fb_net_dns_addr_usable_check(
    uint8_t negative,
    uint8_t high_prio,
    uint8_t he_enabled,
    uint8_t refresh_neg,
    uint8_t expired,
    uint8_t has_addr);

int32_t fb_net_dns_type_usable_check(
    uint8_t negative,
    uint8_t refresh_neg,
    uint8_t expired,
    uint8_t has_results);

int32_t fb_net_dns_addr_remove_decision(
    uint8_t has_info,
    uint8_t trr_too,
    uint8_t is_trr,
    uint8_t load_native,
    uint8_t on_queue);

uint32_t fb_net_dns_clamp_grace(
    uint32_t valid,
    uint32_t grace);

int32_t fb_http_ci_using_proxy(
    uint8_t has_proxy,
    uint8_t is_direct);

/* Wave 63: TRRService, nsHostResolver, CookieStorage & CacheFileOutputStream (Pure Blood) */
int32_t fb_net_trr_service_enabled(
    uint32_t resolver_mode,
    uint32_t req_mode,
    uint32_t confirm_state,
    uint8_t wait_confirm,
    uint8_t attempt_retry);

int32_t fb_net_trr_is_captive_passed(
    int32_t captive_state);

int32_t fb_net_trr_is_confirmed(
    uint32_t confirm_state);

uint32_t fb_net_dns_effective_trr_mode(
    uint32_t resolver_mode,
    uint32_t req_mode);

int32_t fb_net_dns_resolver_skip_ip_hint(
    uint32_t flags,
    uint32_t ip_hint_bit);

int32_t fb_net_dns_resolver_default_disabled(
    uint32_t req_mode,
    uint32_t resolver_mode);

int32_t fb_net_dns_resolver_default_first(
    uint32_t req_mode,
    uint32_t resolver_mode);

int32_t fb_net_dns_resolver_default_only(
    uint32_t req_mode,
    uint32_t resolver_mode);

int32_t fb_cookie_entry_is_partitioned(
    uint64_t partition_key_len);

uint32_t fb_cookie_name_diff_add_bytes(
    uint32_t cur_bytes,
    uint8_t same_name,
    uint32_t item_bytes);

int32_t fb_cookie_key_match_str(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_cookie_hash_matches(
    uint32_t a,
    uint32_t b);

uint32_t fb_cache_ostream_chunk_pos(
    int64_t pos,
    int64_t chunk_size);

uint32_t fb_cache_ostream_hole_len(
    uint32_t data_size,
    uint32_t pos);

/* Wave 64: nsNSSComponent, DNSServiceBase, CookieServiceParent & CacheStorageService (Pure Blood) */
uint32_t fb_sec_ocsp_config_kind(
    uint32_t ocsp_level);

uint32_t fb_sec_ocsp_soft_timeout_ms(
    uint32_t raw_ms);

uint32_t fb_sec_ocsp_hard_timeout_ms(
    uint32_t raw_ms);

int32_t fb_sec_tls_fill_version_range(
    uint16_t def_min,
    uint16_t def_max,
    uint16_t sup_min,
    uint16_t sup_max,
    uint32_t pref_min,
    uint32_t pref_max,
    uint16_t *out_min,
    uint16_t *out_max);

int64_t fb_sec_path_last_sep_len(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint8_t sep);

uint32_t fb_net_dns_normalize_socks_ver(
    uint8_t socks_nonempty,
    uint32_t ver);

int32_t fb_net_dns_disable_prefetch(
    uint8_t pref_disabled,
    uint32_t proxy_type,
    uint32_t manual_type);

int32_t fb_net_dns_forbidden_by_proxy(
    uint32_t flags,
    uint32_t ignore_bit,
    uint32_t proxy_type,
    uint32_t manual_type,
    uint32_t socks_ver,
    uint8_t socks4_remote,
    uint8_t socks5_remote,
    uint8_t is_ip_literal);

int32_t fb_net_dns_is_proxy_pref_name(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_dns_is_prefetch_pref_name(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_cookie_parent_access_kind(
    uint8_t has_entry,
    uint8_t allow_secure);

int32_t fb_cookie_parent_insecure_or_secure_origin(
    uint8_t is_secure,
    uint8_t has_entry,
    uint8_t allow_secure);

int32_t fb_cookie_parent_has_cookie(
    int32_t access_kind);

int32_t fb_cache_storage_can_remove(
    uint8_t is_shutdown,
    uint8_t only_unreferenced,
    uint8_t is_referenced);

/* Wave 65: nsEffectiveTLDService, DefaultURI, TRRQuery, CacheIOThread, HostRecordQueue */
int64_t fb_net_etld_trim_trailing_dot_len(
    const uint8_t* ptr,
    size_t len,
    int32_t* out_trailing_dot);

int32_t fb_net_etld_is_invalid_site(
    const uint8_t* ptr,
    size_t len,
    uint8_t is_file_scheme);

int32_t fb_net_etld_should_fallback_host(
    uint32_t rv,
    uint32_t err_ip,
    uint32_t err_insuff);

int32_t fb_net_etld_rule_etld_kind(
    int32_t rule,
    int32_t k_exception,
    int32_t k_wildcard,
    uint8_t has_prev,
    uint8_t has_next_dot);

int32_t fb_url_default_is_bracketed_ipv6(
    const uint8_t* ptr,
    size_t len);

int32_t fb_url_default_has_userpass(
    size_t user_len,
    size_t pass_len);

int32_t fb_url_default_path_prefix_action(
    uint8_t cannot_be_base,
    const uint8_t* ptr,
    size_t len);

int32_t fb_net_trr_q_pick_rectype(
    uint32_t rec_type,
    uint32_t rt_txt,
    uint32_t rt_httpssvc,
    uint32_t rt_svcb);

int32_t fb_net_trr_q_should_send_family(
    uint32_t af,
    uint32_t af_unspec,
    uint32_t af_target,
    uint8_t disable_ipv6,
    uint8_t is_aaaa);

int32_t fb_net_trr_q_definitive_unknown(
    uint8_t status_failed,
    uint32_t other_result,
    uint32_t this_result,
    uint32_t definitive_err);

int32_t fb_net_trr_q_needs_other_family(
    uint8_t status_failed,
    uint32_t status,
    uint32_t definitive_err,
    int32_t trr_a_used,
    int32_t trr_aaaa_used,
    int32_t init_state);

uint32_t fb_cache_io_queue_size(
    uint8_t high_prio,
    uint32_t open_prio,
    uint32_t read_prio,
    uint32_t mgmt,
    uint32_t open_q,
    uint32_t read_q);

int32_t fb_cache_io_events_pending(
    uint32_t lowest_waiting,
    uint32_t last_level,
    uint8_t has_xpcom);

int32_t fb_cache_io_can_yield(
    uint8_t is_current,
    uint32_t cur_level,
    uint32_t xpcom_level,
    uint8_t events_pending);

int32_t fb_net_dns_q_pick_dequeue(
    uint8_t high_empty,
    uint8_t med_empty,
    uint8_t low_empty,
    uint8_t high_only);

/* Wave 66: NetworkConnectivityService, CookieServiceChild, PKCS11Token, CacheFileContextEvictor, nsIncrementalDownload */
int32_t fb_net_ncs_is_nat64_well_known(
    uint32_t family,
    uint32_t af_inet6,
    uint8_t is_v4_mapped,
    uint8_t b12,
    uint8_t b13,
    uint8_t b14,
    uint8_t b15);

int32_t fb_net_ncs_nat64_prefix_eq(
    uint64_t a0,
    uint32_t a2,
    uint64_t b0,
    uint32_t b2);

int32_t fb_net_ncs_all_dns_done(
    uint8_t has_v4,
    uint8_t has_v6,
    uint8_t has_https,
    uint8_t has_nat64);

int32_t fb_net_ncs_observe_topic_kind(
    const uint8_t* ptr,
    size_t len);

int32_t fb_cookie_child_is_tp_behavior(
    uint32_t b,
    uint32_t b_rej_foreign,
    uint32_t b_lim_foreign,
    uint32_t b_rej_tracker,
    uint32_t b_part_foreign);

int32_t fb_cookie_child_should_overwrite_block(
    uint8_t is_httponly,
    uint8_t is_secure,
    uint8_t is_trustworthy);

int32_t fb_cookie_child_is_same_entry(
    uint8_t val_eq,
    int64_t exp_a,
    int64_t exp_b,
    uint8_t sec_a,
    uint8_t sec_b,
    int32_t ss_a,
    int32_t ss_b,
    uint8_t sess_a,
    uint8_t sess_b,
    uint8_t ho_a,
    uint8_t ho_b);

int32_t fb_cookie_child_is_chips_unpart(
    uint8_t chips_enabled,
    uint8_t blocking_all,
    uint8_t is_foreign,
    uint8_t storage_access);

int32_t fb_cookie_child_should_delete_stale(
    int64_t existing_exp,
    int64_t msg_exp);

int32_t fb_sec_pkcs11_can_have_password(
    uint8_t need_login,
    uint8_t need_user_init);

int32_t fb_sec_pkcs11_has_password(
    uint8_t need_login,
    uint8_t need_user_init);

int32_t fb_sec_pkcs11_need_init_pin(
    uint8_t old_empty,
    uint8_t need_user_init);

int32_t fb_cache_evictor_index_action(
    uint8_t has_entries,
    uint8_t up_to_date,
    uint8_t was_up_to_date,
    uint8_t is_evicting);

int64_t fb_net_incdl_range_end(
    int64_t size,
    int64_t max_size,
    int32_t chunk_size);

int32_t fb_net_incdl_should_fetch_range(
    int32_t interval,
    int64_t current_size);

/* Wave 67: CacheStorage, GetAddrInfo, nsBufferedStreams, PKCS11ModuleDB, ObliviousHttpChannel */
int32_t fb_cache_stor_can_open(
    uint8_t use_disk,
    uint8_t use_mem,
    uint8_t write_to_disk,
    uint32_t flags,
    uint32_t open_intercepted);

uint16_t fb_net_gai_filter_family(
    uint16_t addr_family,
    uint16_t af_unspec,
    uint16_t af_inet,
    uint16_t af_inet6,
    uint8_t skip_ipv6,
    uint8_t* out_disable_ipv4);

int32_t fb_net_gai_pr_flags(
    uint32_t dns_flags,
    uint32_t canon_flag,
    uint32_t ai_addrconfig,
    uint32_t ai_nocanon);

int32_t fb_net_gai_override_match(
    uint16_t req_family,
    uint16_t af_unspec,
    uint16_t ip_family);

int32_t fb_net_gai_has_dns_flags(
    uint32_t flags,
    uint32_t mask);

int32_t fb_net_bufstream_seek_abs(
    int32_t whence,
    int64_t offset,
    int64_t buf_start,
    uint32_t cursor,
    int32_t seek_set,
    int32_t seek_cur,
    int32_t seek_end,
    int64_t* out_abs);

int32_t fb_net_bufstream_in_buf(
    int64_t abs_pos,
    int64_t buf_start,
    uint32_t fill_point,
    uint8_t is_eof,
    uint32_t* out_off);

int32_t fb_net_bufstream_align_pad(
    uint64_t ptr_val,
    uint32_t align_mask,
    uint32_t rem,
    uint32_t req_len,
    uint32_t* out_pad);

uint32_t fb_net_bufstream_clamp_chunk(
    uint32_t count,
    uint32_t limit,
    uint32_t cursor);

int32_t fb_net_bufstream_is_cloneable(
    uint8_t has_buf,
    int64_t buf_start);

int64_t fb_net_bufstream_tell(
    int64_t buf_start,
    uint32_t cursor);

int32_t fb_net_bufstream_need_fill(
    int32_t whence,
    int32_t seek_set,
    int64_t offset);

int32_t fb_sec_pk11db_is_root_certs_u16(
    const uint16_t* ptr,
    size_t len);

int32_t fb_http_ohttp_is_2xx(
    uint32_t status);

int32_t fb_http_ohttp_merge_action(
    uint8_t has_entry,
    uint8_t merge);

/* Wave 68: 27 exports across 12 netwerk & security/manager/ssl files */
int32_t fb_net_cdns_block_speculate(
    uint8_t disable_prefetch,
    uint32_t flags,
    uint32_t speculate_flag);

uint32_t fb_net_cdns_strip_offline_flag(
    uint32_t flags,
    uint32_t offline_flag);

int32_t fb_net_cdns_is_pref_change_topic(
    const uint8_t* topic_ptr,
    size_t topic_len,
    const uint8_t* exp_ptr,
    size_t exp_len);

int32_t fb_net_cdns_has_valid_origin_arg(
    uint8_t argc,
    uint8_t is_object);

int32_t fb_net_dnsrc_can_get_canon(
    uint32_t flags,
    uint32_t canon_flag);

int32_t fb_net_dnsrc_has_more(
    uint32_t current,
    size_t total);

uint32_t fb_net_dnsrc_pick_type_code(
    uint16_t rec_type,
    uint32_t svcb_code,
    uint32_t httpssvc_code);

int32_t fb_net_dnsrc_next_addr_ok(
    uint32_t current,
    size_t total);

int32_t fb_cookie_dbq_coalesce(
    int32_t pending_op,
    int32_t new_op);

int32_t fb_cookie_dbq_should_schedule(
    uint8_t is_empty,
    uint8_t has_timer,
    uint32_t in_flight);

int32_t fb_cookie_dbq_batch_lists(
    int32_t op);

uint32_t fb_cookie_dbq_dec_inflight(
    uint32_t in_flight);

int32_t fb_cookie_log_samesite_kind(
    uint32_t ss,
    uint32_t v_none,
    uint32_t v_lax,
    uint32_t v_strict,
    uint32_t v_unset);

int32_t fb_cookie_log_scheme_mask(
    uint32_t scheme_map,
    uint32_t bit);

uint32_t fb_cache_crypto_gcm_out_len(
    uint32_t plain_len,
    uint32_t tag_len);

int32_t fb_cache_crypto_key_len_ok(
    size_t actual_len,
    uint32_t expected_len);

int32_t fb_http_wt_is_bidi(
    int32_t stream_type,
    int32_t bidi_val);

int32_t fb_http_wt_should_send(
    uint8_t needed);

int32_t fb_http_eh_is_anonymous(
    int32_t cors_mode,
    int32_t cors_anon);

int32_t fb_http_eh_can_preconnect(
    uint8_t enabled,
    uint8_t has_io);

uint8_t fb_sec_x509_time_tag(
    uint8_t is_utc,
    uint8_t utc_tag,
    uint8_t gen_tag);

uint32_t fb_sec_x509_time_item_type(
    uint8_t expected_tag,
    uint8_t utc_tag,
    uint32_t si_utc,
    uint32_t si_gen);

int32_t fb_sec_pk11mod_is_root_module(
    const uint8_t* name_ptr,
    size_t name_len,
    const uint8_t* root_ptr,
    size_t root_len);

int32_t fb_net_auth_can_set_username(
    uint32_t flags,
    uint32_t only_pw_flag);

int32_t fb_net_auth_can_set_domain(
    uint32_t flags,
    uint32_t need_domain_flag);

int32_t fb_cookie_notif_is_batch_deleted(
    int32_t action,
    int32_t batch_val);

uint32_t fb_cache_iter_norm_close_status(
    uint8_t succeeded,
    uint32_t status,
    uint32_t unexpected);

/* Wave 69: 24 exports across 10 netwerk & security/manager/ssl files */
int32_t fb_http_bauth_is_basic_prefix(
    const uint8_t* ptr,
    size_t len);

int32_t fb_http_st_param_kind(
    const uint8_t* ptr,
    size_t len);

int32_t fb_http_st_both_found(
    uint8_t found_dur,
    uint8_t found_desc);

int32_t fb_http_pti_is_active_usable(
    uint8_t has_trans,
    uint8_t is_null_trans,
    uint8_t can_reuse);

int32_t fb_http_pti_can_unclaim(
    uint8_t has_conn,
    uint8_t has_trans,
    uint8_t is_null_trans);

int32_t fb_http_ehs_rel_kind_u16(
    const uint16_t* ptr,
    size_t len);

int32_t fb_http_ehs_should_reset(
    uint32_t count);

int32_t fb_net_dnsrp_need_addl_info(
    size_t trr_len,
    int32_t port);

int32_t fb_net_dnsrp_want_canon(
    uint32_t flags,
    uint32_t canon_flag);

uint32_t fb_sec_sbui_apply_https_only(
    uint32_t state,
    uint32_t status,
    uint32_t f_uninit,
    uint32_t f_exempt,
    uint32_t f_upgraded_first,
    uint8_t is_https,
    uint32_t st_upgraded,
    uint32_t st_first,
    uint32_t st_failed);

uint32_t fb_sec_sbui_apply_mixed(
    uint32_t state,
    uint8_t is_secure,
    uint32_t mixed_mask,
    uint32_t st_broken);

int32_t fb_sec_sbui_is_ev_eligible(
    uint32_t state,
    uint32_t st_insecure,
    uint8_t is_ev);

int32_t fb_sec_sbui_has_flag(
    uint32_t bits,
    uint32_t mask);

uint32_t fb_sec_sbui_merge_state(
    uint32_t state,
    uint32_t win_flags);

int32_t fb_sec_sis_is_expired(
    int64_t now_us,
    int64_t exp_us);

int32_t fb_sec_sis_storage_type(
    uint8_t is_private,
    int32_t private_val,
    int32_t persist_val);

int32_t fb_sec_pk11slot_status(
    uint8_t is_disabled,
    uint8_t is_present,
    uint8_t need_login,
    uint8_t need_user_init,
    uint8_t is_logged_in);

int32_t fb_sec_pk11slot_is_internal_crypto(
    uint8_t is_internal,
    uint8_t is_key_slot);

int32_t fb_sec_pk11slot_series_changed(
    int32_t cur_series,
    int32_t cached_series);

int32_t fb_net_addr_map_family(
    uint16_t family,
    uint16_t af_inet,
    uint16_t af_inet6,
    uint16_t af_local,
    uint8_t has_unix);

int32_t fb_net_addr_port_kind(
    uint16_t family,
    uint16_t af_inet,
    uint16_t af_inet6,
    uint16_t af_local,
    uint8_t has_unix);

int32_t fb_net_addr_v6_only_status(
    uint16_t family,
    uint16_t af_inet,
    uint16_t af_inet6,
    uint16_t af_local,
    uint8_t has_unix);

int32_t fb_net_addr_is_inet6(
    uint16_t family,
    uint16_t af_inet6);

int32_t fb_net_dl_cleanup_temp(
    uint8_t has_loc,
    uint8_t is_temp);

/* Wave 70: 28 exports across 10 netwerk & security/manager/ssl files */
int32_t fb_net_bcs_read_action(
    uint32_t status,
    uint32_t closed_status,
    uint8_t is_closed,
    uint8_t is_nonblocking);

int32_t fb_net_bcs_async_wait_action(
    uint8_t has_callback,
    uint8_t is_closed);

int32_t fb_net_bcs_close_action(
    uint8_t is_closed);

uint64_t fb_net_abstream_slice_offset(
    uint64_t buflen,
    uint64_t byte_offset);

uint64_t fb_net_abstream_slice_len(
    uint64_t buflen,
    uint64_t offset,
    uint64_t req_len);

int32_t fb_net_abstream_len_too_large(
    uint64_t len);

uint64_t fb_net_abstream_available(
    uint8_t has_buf,
    uint64_t buf_len,
    uint64_t pos);

uint32_t fb_net_abstream_chunk_len(
    uint32_t req_count,
    uint32_t remaining);

int32_t fb_net_sloader_content_len_status(
    int64_t content_length,
    uint64_t size_max);

int32_t fb_net_sloader_should_replace(
    uint32_t rv,
    uint32_t adopted_status);

uint64_t fb_net_prestream_available(
    uint64_t avail,
    uint32_t mlen);

uint32_t fb_net_prestream_read_len(
    uint32_t mlen,
    uint32_t req_count);

int32_t fb_net_prestream_async_wait_mode(
    uint32_t mlen,
    uint8_t has_cb,
    uint8_t has_target);

int32_t fb_net_lci_is_anon(
    uint32_t load_flags,
    uint32_t anon_flag);

int32_t fb_net_ischan_need_avail(
    int64_t content_length);

int32_t fb_net_ischan_avail_action(
    uint32_t rv,
    uint32_t closed_status,
    uint8_t failed);

int32_t fb_http_quic_should_cancel(
    int32_t error_code);

uint32_t fb_http_quic_sec_state(
    uint32_t base_secure,
    uint32_t cert_overridden,
    uint8_t has_override,
    uint32_t override_cat,
    uint32_t error_unset);

uint16_t fb_http_quic_proto_byte(
    uint16_t proto_version);

int32_t fb_http_connbase_can_change_state(
    uint32_t next_state,
    uint32_t cur_state);

int32_t fb_http_connbase_should_skip_addr_metric(
    uint8_t is_public,
    uint8_t non_local_disabled,
    uint8_t using_proxy);

int32_t fb_http_connbase_tunnel_action(
    uint32_t state,
    uint32_t st_uninit,
    uint32_t st_setting_up,
    uint32_t st_request,
    uint8_t using_connect);

int32_t fb_http_connbase_handoff_action(
    uint8_t handed_off,
    uint8_t has_connect_start);

int32_t fb_http_nulltx_try_claim(
    uint8_t claimed);

int32_t fb_http_nulltx_status_kind(
    uint32_t status,
    uint32_t resolving,
    uint32_t resolved,
    uint32_t connecting,
    uint32_t connected,
    uint32_t tls_start,
    uint32_t tls_end);

int32_t fb_http_nulltx_distributor_active(
    uint8_t rv_ok,
    uint8_t is_active);

int32_t fb_sec_qwac_digest_action(
    uint32_t digest_alg,
    uint32_t sha256,
    uint32_t sha384,
    uint32_t sha512,
    uint32_t sha1);

int32_t fb_sec_qwac_rsa_bits_ok(
    uint32_t modulus_bits);

/* Wave 71: 27 exports across 14 netwerk, security/manager/ssl & xpcom/string files */
int32_t fb_net_scw_resume_should_open(
    uint32_t suspend_count,
    uint8_t outer_opened,
    uint8_t inner_opened);

uint32_t fb_net_scw_dec_suspend(
    uint32_t suspend_count);

int32_t fb_net_scw_is_pending_closed(
    uint32_t suspend_count);

int32_t fb_net_scw_async_open_action(
    uint8_t outer_opened,
    uint8_t inner_opened,
    uint32_t suspend_count);

int32_t fb_net_rcr_owner_matches(
    uint8_t found,
    uint64_t owner,
    uint64_t content_parent_id);

int32_t fb_net_simplechan_req_kind(
    uint8_t is_req,
    uint8_t is_cancelable);

int32_t fb_net_tutils_can_coalesce(
    uint8_t has_last,
    uint32_t last_status,
    uint32_t status);

uint64_t fb_net_ndc_add_bytes(
    uint64_t cur,
    int32_t rv);

int32_t fb_cache_purgelock_is_open(
    uint8_t handle_eq_err);

int32_t fb_cache_purgelock_is_default_proc(
    int32_t proc_type,
    int32_t default_type);

int32_t fb_cookie_3pcb_is_initialized(
    uint8_t is_initialized);

int32_t fb_http_spectx_has_rr(
    uint8_t has_rec,
    uint8_t has_prio);

uint32_t fb_http_spectx_norm_close_reason(
    uint32_t reason,
    uint32_t closed_status);

uint32_t fb_http_spectx_callback_reason(
    uint8_t tried_to_write,
    uint8_t failed,
    uint32_t reason,
    uint32_t err_failure);

int32_t fb_http_authmgr_use_private(
    uint8_t is_private);

int32_t fb_http_authmgr_lookup_by_path(
    uint64_t path_len);

int32_t fb_http_ehr_matches_parent(
    uint8_t has_ehp,
    uint8_t from_cp);

int32_t fb_sec_roottelem_is_valid_slot(
    uint8_t has_mod,
    int32_t slot_count);

int32_t fb_sec_roottelem_is_invalid_handle(
    uint8_t handle_eq_invalid);

int32_t fb_sec_pdf_revocation_action(
    int16_t rev_state,
    int16_t state_enforce);

int32_t fb_sec_pdf_digest_action(
    uint32_t digest_alg,
    uint32_t sha256,
    uint32_t sha384,
    uint32_t sha512,
    uint32_t sha1);

int32_t fb_sec_pdf_rsa_bits_ok(
    uint32_t modulus_bits);

int32_t fb_sec_pdf_curve_ok(
    uint32_t curve,
    uint32_t p256,
    uint32_t p384,
    uint32_t p521);

uint64_t fb_str_depsub_clamp_start(
    uint64_t start_pos,
    uint64_t str_len);

uint64_t fb_str_depsub_clamp_len(
    uint64_t req_len,
    uint64_t str_len,
    uint64_t start_pos);

uint64_t fb_str_tuple_head_len(
    uint64_t buf_len,
    uint64_t frag_b_len);

int32_t fb_str_tuple_add_fits(
    uint64_t a,
    uint64_t b,
    uint64_t max_val);

/* Wave 72: 32 exports across 16 netwerk & security/manager/ssl files */
uint32_t fb_net_sslist_data_rv(
    uint8_t succeeded,
    uint32_t write_count,
    uint32_t rv,
    uint32_t closed_status);

int32_t fb_net_data_should_strip_ws(
    uint8_t is_b64,
    uint8_t same_buf);

int32_t fb_net_data_should_notify(
    uint64_t bc_id,
    uint8_t is_top_level,
    uint8_t is_sys_principal);

int32_t fb_http_connatt_accepts(
    uint8_t urgent_start,
    uint32_t caps,
    uint32_t urgent_flag);

uint32_t fb_http_connatt_udp_len(
    uint8_t is_h3);

int32_t fb_http_bgreg_parent_eq(
    uint64_t cp_id,
    uint64_t bg_cp_id);

uint32_t fb_net_synclist_avail_clamp(
    uint64_t avail64,
    uint32_t buf_len);

int32_t fb_net_synclist_need_wait(
    uint8_t succeeded,
    uint64_t avail,
    uint8_t done);

uint32_t fb_net_synclist_wait_err_status(
    uint8_t cur_succeeded,
    uint32_t cur_status,
    uint32_t wait_rv);

uint32_t fb_net_dnspref_add_flags(
    uint32_t flags,
    uint8_t refresh_dns,
    uint32_t bypass_flag,
    uint8_t prefetch,
    uint32_t spec_flag);

int32_t fb_net_dnspref_need_info(
    int32_t port);

uint32_t fb_net_sltee_start_rv(
    uint32_t rv1,
    uint8_t rv1_ok,
    uint32_t rv2,
    uint8_t rv2_failed);

uint32_t fb_net_isload_report_count(
    uint64_t length);

int32_t fb_net_isload_consumed_action(
    uint32_t consumed,
    uint32_t report_count,
    uint64_t length);

int32_t fb_net_nvs_parse_action(
    uint8_t params_is_bool,
    uint8_t params_bool,
    uint8_t params_list_valid,
    uint8_t has_except);

int32_t fb_net_nvs_is_exact_fastpath(
    uint32_t rule,
    uint32_t exact_rule,
    uint8_t vary_on_key_order);

int32_t fb_net_nesteduri_eq_kind(
    uint8_t honor_ref);

uint64_t fb_http_altout_chunk_end(
    uint64_t cur_end,
    uint64_t total_len,
    uint64_t chunk_size);

int32_t fb_http_altout_should_delete(
    uint32_t refcnt,
    uint8_t ipc_open);

int32_t fb_http_altout_should_notify(
    uint8_t ipc_open,
    uint32_t flags,
    uint32_t wait_closure_only);

int32_t fb_http_rrres_is_alias_mode(
    uint64_t count,
    uint16_t priority,
    uint64_t name_len);

uint32_t fb_http_rrres_bypass_flags(
    uint32_t flags,
    uint8_t refresh_dns,
    uint32_t bypass_flag);

int32_t fb_http_caparse_close_len_ok(
    uint64_t payload_len);

int32_t fb_http_caparse_reason_too_long(
    uint64_t remaining);

int32_t fb_sec_nssks_wrap_len_ok(
    uint32_t wrap_len,
    uint32_t int_max);

int32_t fb_sec_app_revocation_action(
    int16_t rev_state,
    int16_t state_enforce);

int32_t fb_sec_app_digest_action(
    uint32_t digest_alg,
    uint32_t sha256,
    uint32_t sha384,
    uint32_t sha512,
    uint32_t sha1);

int32_t fb_sec_app_rsa_bits_ok(
    uint32_t modulus_bits);

int32_t fb_sec_app_curve_ok(
    uint32_t curve,
    uint32_t p256,
    uint32_t p384,
    uint32_t p521);

int32_t fb_sec_sdr_mech_is_des3(
    int32_t pref_val);

int32_t fb_sec_sdr_should_stop_decrypt(
    uint32_t rv,
    uint32_t not_avail);

int32_t fb_http_caparse_is_empty(
    uint64_t data_len);

/* Wave 73: 30 exports across 12 netwerk & security/manager/ssl files */
int32_t fb_http_ta_create_category(
    uint8_t is_private,
    uint8_t is_sys,
    uint8_t is_third_party,
    uint32_t cos_kind,
    uint32_t cos_leader,
    uint32_t cos_bg,
    uint32_t cos_other,
    uint32_t cls_kind,
    uint32_t cls_none,
    uint32_t cls_basic,
    uint32_t cls_content,
    uint32_t cls_fp);

uint32_t fb_http_ta_total_kb_u32(
    uint64_t bytes_read,
    uint64_t bytes_sent);

uint64_t fb_ws_base_pack_serial(
    uint64_t process_id,
    uint64_t ws_id);

uint64_t fb_ws_base_next_id(
    uint64_t cur_id);

uint32_t fb_ws_base_sec_to_ms(
    uint32_t seconds);

uint32_t fb_ws_base_ms_to_sec(
    uint32_t ms);

int32_t fb_net_reqproxy_should_cancel(
    uint8_t failed);

int32_t fb_net_redir_skip_dont_follow(
    uint32_t flags,
    uint32_t mask);

uint32_t fb_net_redir_dec_expected(
    uint32_t expected);

int32_t fb_net_redir_should_cb_on_fail(
    uint8_t cb_initiated,
    uint8_t failed,
    uint32_t expected);

uint32_t fb_net_redir_keep_first_err(
    uint8_t cur_ok,
    uint32_t cur_res,
    uint32_t new_res);

int32_t fb_net_lna_is_worker_client(
    uint32_t client_type,
    uint32_t shared_worker,
    uint32_t service_worker);

int32_t fb_net_lna_is_allowed_perm(
    uint8_t rv_ok,
    uint32_t perm,
    uint32_t allow_action);

uint64_t fb_net_diridx_avail_buf(
    int32_t offset,
    uint32_t buf_len);

int32_t fb_net_diridx_has_more(
    int32_t pos,
    int32_t count);

int32_t fb_net_sts_is_nonblocking(
    uint32_t flags,
    uint32_t open_blocking_flag);

uint32_t fb_net_sts_norm_close_reason(
    uint8_t succeeded,
    uint32_t reason,
    uint32_t closed_status);

uint32_t fb_net_copier_cancel_status(
    uint8_t succeeded,
    uint32_t status,
    uint32_t closed_status);

uint32_t fb_net_copier_chunk_size(
    uint32_t req_size,
    uint32_t default_size);

uint32_t fb_net_copier_init_mode(
    uint8_t source_buffered,
    uint32_t via_read,
    uint32_t via_write);

int32_t fb_http_chal_is_delim(
    uint8_t is_eof,
    uint8_t is_ws,
    uint8_t is_eol,
    uint8_t is_comma);

int32_t fb_http_chal_empty_token(
    uint8_t is_eq,
    uint8_t is_empty,
    uint8_t is_eof);

int32_t fb_http_ohttpsvc_config_action(
    uint8_t uri_changed,
    uint64_t cur_len);

int32_t fb_http_ohttpsvc_is_confirm_fail(
    uint8_t has_data,
    uint8_t matches);

int32_t fb_http_ice_is_status_200(
    uint16_t status);

uint32_t fb_http_ice_conn_status(
    uint8_t succeeded,
    uint8_t tunnel_open,
    uint32_t status,
    uint32_t err_interrupt);

int32_t fb_http_ice_handshake_ready(
    uint8_t tunnel_open);

int32_t fb_http_ice_should_reset_handle(
    uint8_t failed,
    uint8_t using_spdy,
    uint8_t using_h3);

int32_t fb_sec_pdfsig_valid_input(
    int32_t sig_type,
    int32_t adbe_pkcs7,
    uint64_t pkcs7_len,
    uint64_t data_len);

uint64_t fb_sec_pdfsig_signing_time_sec(
    int64_t signing_time_us);

/* Wave 74: 30 exports across 10 netwerk files */
int32_t fb_net_pollev_should_skip_signal(
    uint8_t on_socket_thread,
    uint8_t signaled,
    uint8_t force);

int32_t fb_net_pollev_clear_status(
    int32_t read_rv,
    int32_t err_code,
    int32_t would_block);

int32_t fb_net_pollev_is_alive(
    uint8_t write_failed,
    uint8_t signaled,
    uint8_t has_ts,
    uint8_t timeout_zero,
    double delay_ms,
    double timeout_ms);

int32_t fb_net_cp_is_active(
    uint8_t started,
    uint8_t enabled);

uint32_t fb_net_cp_next_delay(
    uint32_t delay,
    uint32_t slack_count,
    double backoff_factor,
    uint32_t max_interval);

int32_t fb_net_cp_complete_state(
    uint8_t unlocked,
    uint8_t ever_captive);

int32_t fb_net_cp_should_notify_change(
    int32_t old_state,
    int32_t new_state,
    int32_t st_unknown,
    int32_t st_not_captive,
    int32_t st_locked,
    int32_t st_unlocked);

int32_t fb_net_cp_should_skip_check(
    uint8_t in_progress,
    uint8_t initialized,
    uint8_t active);

uint64_t fb_net_rc_pack_id(
    uint32_t ns_id,
    uint64_t next_id);

uint32_t fb_net_rc_compute_delay(
    uint32_t quantum,
    uint32_t non_tail,
    uint8_t after_dcl,
    uint32_t delay_max);

uint32_t fb_net_rc_decay_max(
    uint32_t delay_max,
    uint32_t total_max,
    uint32_t since_begin);

int32_t fb_net_rc_should_untail_now(
    uint8_t after_dcl,
    uint32_t non_tail);

uint32_t fb_http_connpool_dec_unconnected(
    uint32_t cur);

int32_t fb_http_connpool_timeout_action(
    double delta_ms,
    double max_ms);

uint32_t fb_http_tunsetup_chunk_len(
    uint32_t req_count,
    uint32_t max_chunk);

int32_t fb_http_tunsetup_head_oversized(
    uint64_t buf_len,
    uint64_t max_size);

int32_t fb_http_tunsetup_unexpected_body(
    uint32_t consumed,
    uint64_t buf_len,
    uint16_t status);

int32_t fb_http_tunsetup_is_would_block(
    uint32_t rv,
    uint32_t wb_status);

int32_t fb_http_wtcert_hash_len_ok(
    uint8_t failed,
    uint64_t hash_len,
    uint64_t expected_len);

int32_t fb_http_het_decline_0rtt(
    uint8_t is_ws,
    uint8_t is_wt,
    uint8_t is_spdy,
    uint8_t is_h3);

int32_t fb_http_het_can_write_segments(
    uint8_t is_adopted);

int32_t fb_http_het_should_disqualify(
    uint8_t succeeded,
    uint8_t should_disq);

int32_t fb_http_het_carrier_kind(
    uint8_t is_h3,
    uint8_t is_spdy);

int32_t fb_http_bgchild_is_waiting(
    uint8_t start_received);

uint32_t fb_ws_parent_chunk_len(
    uint32_t count,
    uint32_t max_chunk);

int32_t fb_ws_parent_has_more(
    uint32_t remaining,
    uint32_t max_chunk);

uint32_t fb_ws_parent_ping_sec(
    uint32_t ping_ms);

int32_t fb_ws_parent_use_direct_send(
    uint32_t count,
    uint32_t max_chunk);

int32_t fb_net_mimestr_is_seek_reset(
    int32_t whence,
    int32_t seek_set,
    int64_t offset);

int32_t fb_net_mimestr_cb_conflict(
    uint8_t has_cur,
    uint8_t has_new,
    uint8_t same_ptr);

/* ---------- GARGO Wave 75: TLSServerSocket / ZeroRtt / ConnectUDP / TlsHandshaker / Activity / WS / PKCS12 / QWAC / NSSCert ---------- */

int32_t fb_net_tlssrv_should_req_cert(
    uint32_t mode,
    uint32_t req_never);

int32_t fb_net_tlssrv_req_cert_mode(
    uint32_t mode,
    uint32_t req_always,
    uint32_t req_first,
    uint32_t require_always,
    int32_t ssl_no_err,
    int32_t ssl_first,
    int32_t ssl_always,
    int32_t ssl_never);

int32_t fb_net_tlssrv_should_dispatch_hs(
    int16_t tls_ver,
    int16_t unknown_ver);

int32_t fb_http_0rtt_is_usable_txn(
    uint8_t has_txn,
    uint8_t closed,
    uint8_t has_conn);

uint32_t fb_http_0rtt_read_rv(
    uint32_t rv,
    uint32_t incomplete_status,
    uint32_t partial_err);

uint64_t fb_http_0rtt_advance_offset(
    uint64_t cur,
    uint32_t count_read);

int32_t fb_http_0rtt_should_abort_alpn(
    uint8_t restart,
    uint8_t alpn_changed,
    uint8_t is_h3);

int32_t fb_http_0rtt_should_disqualify(
    uint8_t is_nothing,
    uint8_t any_started);

int32_t fb_http_cudp_can_flush(
    int32_t recv_state,
    int32_t recv_done,
    uint8_t is_empty,
    uint8_t has_listener);

int32_t fb_http_cudp_send_gate(
    int32_t send_state,
    int32_t send_done,
    uint8_t paused,
    int32_t recv_state,
    int32_t before_hdr,
    int32_t read_hdr,
    int32_t read_interim);

int32_t fb_http_cudp_send_rv_action(
    uint32_t rv,
    uint32_t would_block,
    uint32_t not_avail,
    uint32_t paused_ok,
    uint8_t failed);

int32_t fb_http_cudp_is_closed(
    int32_t send_state,
    int32_t send_done);

int32_t fb_http_tlshs_disable_early_data(
    uint8_t using_proxy,
    uint8_t excluded);

int32_t fb_http_tlshs_allow_spdy(
    uint8_t h2_enabled,
    uint8_t to_proxy,
    uint32_t caps,
    uint32_t disallow_spdy,
    uint32_t disallow_h2_proxy);

int32_t fb_http_tlshs_drive_failed(
    uint8_t failed,
    uint32_t rv,
    uint32_t would_block);

int32_t fb_http_tlshs_early_data_done(
    int32_t state,
    int32_t used,
    int32_t cannot,
    int32_t not_avail,
    int32_t done_used,
    int32_t done_cannot,
    int32_t done_not_avail);

int32_t fb_http_tlshs_early_data_telem_bucket(
    int32_t state,
    int32_t not_avail,
    int32_t used,
    int32_t b_not_avail,
    int32_t b_used,
    int32_t b_unused);

int32_t fb_http_actdist_is_custom_port(
    int32_t port,
    uint8_t end_to_end_ssl);

int32_t fb_http_actdist_has_observers(
    uint64_t len);

int32_t fb_ws_evsvc_is_child(
    int32_t proc_type,
    int32_t default_type);

int32_t fb_ws_evsvc_has_listeners(
    uint32_t count);

uint32_t fb_ws_evsvc_dec_listeners(
    uint32_t count,
    uint32_t removed);

uint32_t fb_ws_evsvc_hdr_plus_payload(
    uint32_t hdr_len,
    uint32_t payload_len);

int32_t fb_ws_child_rel_action(
    uint64_t count);

int32_t fb_ws_child_ipc_is_opened(
    int32_t state,
    int32_t opened_state);

uint32_t fb_sec_p12_wide_bytes_len(
    uint32_t uni_len);

int32_t fb_sec_p12_read_done(
    uint32_t amount,
    uint32_t buf_size);

uint32_t fb_sec_p12_map_err(
    int32_t prerr,
    int32_t err_coll,
    int32_t err_inv,
    int32_t err_badpw,
    int32_t err_badder,
    int32_t err_pfx,
    int32_t err_mac,
    int32_t err_dup,
    uint32_t out_dup,
    uint32_t out_pw,
    uint32_t out_dec,
    uint32_t out_unk);

int32_t fb_sec_qwacs_both_statements(
    uint8_t has_compliance,
    uint8_t has_web_type);

uint32_t fb_sec_nsscert_trust_type(
    uint8_t has_nick,
    uint8_t any_user,
    uint8_t any_ca,
    uint8_t peer_srv,
    uint8_t peer_email,
    uint8_t has_email);

uint32_t fb_sec_nsscert_fallback_type(
    uint8_t is_ca,
    uint8_t has_email);

/* ---------- GARGO Wave 76: H3/H2 WebTransport / NTLM / NetworkMarker / PCL / PKCS11Child / DNSUnix / H3/H2 Tunnel / CapsuleEncoder ---------- */

int32_t fb_http_h3wt_is_wt_err(
    uint32_t rv,
    uint32_t base,
    uint32_t end);

int32_t fb_http_h3wt_is_done(
    int32_t send_state,
    int32_t send_done,
    int32_t recv_state,
    int32_t recv_done);

int32_t fb_http_h3wt_can_send_fin(
    uint8_t send_fin,
    uint8_t has_session,
    uint8_t has_reset);

int32_t fb_http_h3wt_can_reset(
    uint8_t has_reset,
    uint8_t has_session,
    uint8_t send_fin);

int32_t fb_http_h2wt_can_reset(
    uint8_t sent_reset,
    uint8_t has_session,
    int32_t send_state,
    int32_t send_done);

uint32_t fb_http_h2wt_clamp_write(
    uint32_t available,
    uint64_t rel_size,
    uint64_t total_recv);

uint64_t fb_http_h2wt_fc_limit(
    uint64_t sess_avail,
    uint64_t stream_avail);

int32_t fb_http_h2wt_reset_invalid(
    uint8_t has_rel,
    uint64_t size,
    uint64_t total_recv);

int32_t fb_http_ntlm_empty_creds(
    uint8_t user_empty,
    uint8_t pass_empty);

int32_t fb_http_ntlm_block_default_creds(
    uint8_t use_native,
    uint8_t empty_creds,
    uint8_t allow_default);

uint32_t fb_http_ntlm_b64_creds_len(
    uint32_t out_len);

int32_t fb_http_netmkr_redirect_kind(
    uint32_t flags,
    uint32_t flag_temp,
    uint32_t flag_perm,
    uint32_t flag_internal);

int32_t fb_http_netmkr_is_sts_upgrade(
    uint32_t flags,
    uint32_t flag_sts);

uint64_t fb_http_netmkr_trunc_cos_len(
    uint64_t len);

uint32_t fb_http_netmkr_chan_low32(
    uint64_t channel_id);

int32_t fb_http_pcl_should_drop_listener(
    uint8_t is_multipart);

int32_t fb_http_pcl_has_listener(
    uint8_t has_listener);

int32_t fb_sec_p11mc_cert_trust(
    uint32_t flags,
    uint32_t trusted_ca,
    uint32_t terminal);

int32_t fb_sec_p11mc_prot_auth_next(
    int32_t srv,
    int32_t sec_ok,
    int32_t sec_wb);

uint64_t fb_sec_p11mc_rsa_mech(
    uint8_t has_params,
    uint8_t has_digest_info,
    uint64_t data_len,
    uint64_t mech_pss,
    uint64_t mech_pkcs,
    uint64_t mech_raw);

int32_t fb_sec_p11mc_match_prompt_id(
    uint8_t has_prompt,
    uint64_t cur_id,
    uint64_t target_id);

int32_t fb_dns_unix_is_ipv4_loopback(
    uint32_t ip_host);

int32_t fb_dns_unix_res_state_valid(
    uint8_t has_res,
    uint32_t cached_gen,
    uint32_t cur_gen);

int32_t fb_dns_unix_skip_automation(
    uint8_t in_auto,
    uint8_t pref_enabled);

int32_t fb_http_h3tun_is_alive(
    uint8_t cond_ok,
    uint8_t has_stream,
    uint8_t closed);

uint32_t fb_http_h3tun_close_reason(
    uint32_t reason,
    uint8_t succeeded,
    uint32_t closed_err);

int32_t fb_http_h3tun_force_read(
    int32_t send_state,
    int32_t wait_act,
    uint8_t rv_ok,
    uint32_t rv,
    uint32_t would_block);

int32_t fb_http_h2tun_can_send(
    uint8_t cond_ok,
    uint8_t has_session);

int32_t fb_http_h2tun_should_fill_held(
    uint8_t can_recv,
    uint8_t read_in_win,
    uint8_t held_empty);

uint32_t fb_http_h2tun_held_read_len(
    uint32_t req_count,
    uint32_t held_len);

uint64_t fb_http_capenc_close_len(
    uint64_t reason_len);

uint64_t fb_http_capenc_stream_meta_len(
    uint64_t type_vlen,
    uint64_t len_vlen,
    uint64_t id_vlen);

uint64_t fb_http_capenc_reset_len(
    uint64_t id_vlen,
    uint64_t err_vlen,
    uint64_t rel_vlen);

/* ---------- GARGO Wave 77: ProxyAutoConfig / HttpBgChanParent / TLSClientAuth / LibSecret / OSKeyStore / PKCS11Parent / CT / IndexedToHTML ---------- */

uint64_t fb_net_pauto_cut_path_len(
    uint64_t total_len,
    int32_t path_len);

int32_t fb_net_pauto_lookup_done(
    uint8_t has_req,
    uint8_t is_shutdown);

int32_t fb_http_bgcp_can_dispatch(
    uint8_t ipc_opened,
    uint8_t on_bg_thread);

int32_t fb_http_bgcp_is_opened(
    uint8_t ipc_opened);

int32_t fb_sec_tlsca_has_non_rep(
    uint8_t key_usage,
    uint8_t ku_flag);

int32_t fb_sec_tlsca_can_remember(
    uint32_t provider_tls_flags,
    uint8_t has_svc);

int32_t fb_sec_libsec_del_failed(
    uint8_t has_err,
    uint32_t err_domain,
    uint32_t secret_quark,
    int32_t err_code,
    int32_t no_such_obj);

int32_t fb_sec_libsec_store_ok(
    uint8_t has_err,
    uint8_t stored);

int32_t fb_sec_osks_key_len_ok(
    uint64_t actual_len,
    uint64_t expected_len);

int32_t fb_sec_osks_decrypt_iv_valid(
    uint64_t in_len,
    uint64_t iv_len);

int32_t fb_sec_osks_is_not_avail(
    uint32_t rv,
    uint32_t not_avail);

int32_t fb_sec_p11mp_prompt_id_eq(
    uint8_t has_id,
    uint64_t cur_id,
    uint64_t target_id);

int32_t fb_sec_p11mp_user_ok(
    uint8_t clicked_ok);

int32_t fb_sec_ctobj_buf_overflow(
    uint64_t end_addr,
    uint64_t cur_addr,
    uint64_t length);

int32_t fb_sec_ctobj_size_overflow(
    uint64_t length,
    uint64_t max_val);

int32_t fb_sec_ctobj_tlv_hdr_len(
    uint64_t length);

uint8_t fb_sec_ctobj_tlv_b1(
    uint64_t length);

uint8_t fb_sec_ctobj_tlv_b2(
    uint64_t length);

int32_t fb_sec_mctv_check_embedded(
    uint64_t issuer_spki_len,
    uint64_t sct_len);

uint64_t fb_sec_mctv_sct_time_sec(
    uint64_t timestamp_ms);

int32_t fb_sec_mctv_origin_bucket(
    int32_t origin,
    int32_t orig_emb,
    int32_t orig_tls,
    int32_t orig_ocsp);

int32_t fb_sec_mctv_is_bad_sig(
    uint32_t rv,
    uint32_t bad_sig_rv);

int32_t fb_sec_ctlog_rsa_bits_ok(
    uint32_t bits);

int32_t fb_sec_ctlog_can_verify(
    uint8_t key_empty,
    uint8_t log_match,
    uint8_t has_cache);

uint32_t fb_sec_ctlog_map_verify_err(
    uint8_t is_fatal,
    uint32_t orig_rv,
    uint32_t bad_sig_rv);

int32_t fb_net_idxhtml_is_ascii(
    uint16_t ch);

uint8_t fb_net_idxhtml_sort_digit(
    uint32_t item_type,
    uint32_t type_symlink,
    uint32_t type_dir);

int32_t fb_net_idxhtml_is_file_or_unk(
    uint32_t item_type,
    uint32_t type_file,
    uint32_t type_unk);

int32_t fb_net_idxhtml_has_size(
    uint64_t size_u64);

int64_t fb_net_idxhtml_kb_ceil(
    int64_t in_size);

/* ---------- GARGO Wave 78: nsSocketTransport2 / TRRServiceChannel / DnsAndConnectSocket / nsNSSCertificateDB / nsMultiMixedConv / CertVerifier / nsTextFormatter / nsSocketTransportService2 ---------- */

uint32_t fb_net_sockt_event_prio(
    uint8_t is_trr,
    uint32_t prio_hi,
    uint32_t prio_norm);

int32_t fb_net_sockt_peek_needed(
    int32_t avail_n,
    int32_t err_code,
    int32_t not_impl_err);

uint32_t fb_net_sockt_read_closed_rv(
    uint32_t cond,
    uint32_t closed_rv,
    uint32_t ok_rv);

int32_t fb_net_sockt_should_notify_read(
    int32_t n);

int32_t fb_net_sockt_can_fire_callback(
    uint8_t cond_failed,
    uint32_t cb_flags,
    uint32_t wait_closure_only);

int32_t fb_net_sockt_is_would_block(
    int32_t code,
    int32_t wb_code);

int32_t fb_http_trrs_is_default_port(
    int32_t port,
    uint8_t is_https,
    int32_t https_def,
    int32_t http_def);

int32_t fb_http_trrs_should_skip_proxy(
    uint8_t has_proxy,
    uint8_t has_conn_info,
    uint32_t load_flags,
    uint32_t skip_mask);

int32_t fb_http_trrs_can_use_altsvc(
    uint8_t allow_alt,
    uint8_t h2_ok,
    uint8_t h3_ok,
    uint32_t load_flags,
    uint32_t fresh_flag,
    uint8_t ok_proxy,
    uint8_t ok_scheme);

int32_t fb_http_trrs_add_alt_used(
    uint32_t load_flags,
    uint32_t anon_flag,
    uint8_t is_private);

int32_t fb_http_trrs_is_last_ref(
    uint64_t count);

int32_t fb_http_dcs_should_arm_syn(
    uint16_t timeout,
    uint8_t speculative,
    uint8_t fallback_conn,
    uint8_t is_h3);

uint32_t fb_http_dcs_fixup_dns_status(
    uint8_t proxy_not_trans,
    uint32_t status,
    uint32_t unk_host,
    uint32_t unk_proxy);

int32_t fb_http_dcs_use_ip_hint(
    uint8_t rv_failed,
    uint8_t has_record);

int32_t fb_http_dcs_should_start_backup(
    uint8_t is_h3,
    int32_t state,
    int32_t resolving);

int32_t fb_http_dcs_is_res_primary_ready(
    uint8_t is_h3,
    uint8_t connecting_or_retry,
    uint8_t resolved);

int32_t fb_sec_nssdb_dbkey_len_ok(
    uint64_t decoded_len,
    uint32_t serial_len,
    uint32_t issuer_len);

int32_t fb_sec_nssdb_dbkey_min_len(
    uint64_t decoded_len);

int32_t fb_sec_nssdb_need_auth_retry(
    int32_t srv,
    int32_t sec_ok,
    int32_t pr_err,
    int32_t err_not_logged);

int32_t fb_sec_nssdb_trust_flag_set(
    uint32_t bits,
    uint32_t flag);

int32_t fb_net_mmix_has_status(
    uint8_t status_failed);

int32_t fb_net_mmix_is_disp_empty(
    uint8_t empty);

int32_t fb_sec_cver_dc_scheme_ok(
    uint32_t scheme,
    uint32_t s256,
    uint32_t s384,
    uint32_t s521);

int32_t fb_sec_cver_skip_ct(
    int32_t mode,
    int32_t disabled_mode,
    uint8_t is_builtin_root);

int32_t fb_sec_cver_use_cached_ct(
    uint8_t has_cached,
    uint64_t ocsp_len);

int32_t fb_sec_cver_domain_match(
    uint64_t host_len,
    uint64_t entry_len,
    uint8_t ends_with,
    uint8_t prev_ch);

int32_t fb_sec_cver_is_single_cert(
    uint64_t chain_len);

int32_t fb_str_txfmt_clamp_prec(
    int32_t prec);

uint8_t fb_str_txfmt_sign_char(
    int32_t flags,
    int32_t f_unsigned,
    int32_t f_neg,
    int32_t f_signed,
    int32_t f_spaced);

int32_t fb_str_txfmt_is_zero_empty(
    int32_t prec,
    uint64_t num);

int32_t fb_str_txfmt_clamp_str_prec(
    int32_t slen,
    int32_t prec);

int32_t fb_str_txfmt_zero_pad_width(
    int32_t flags,
    int32_t f_zeros,
    int32_t prec,
    int32_t width,
    int32_t cvt_width);

int32_t fb_str_txfmt_sci_mode(
    int32_t decpt,
    int32_t prec);

uint32_t fb_net_sts2_timeout_in(
    uint16_t poll_timeout,
    uint32_t start_epoch,
    uint32_t now,
    uint32_t max_timeout,
    uint32_t timeout_ticks);

int32_t fb_net_sts2_should_reset_epoch(
    uint32_t start_epoch,
    uint16_t poll_timeout);

int32_t fb_net_sts2_port_in_range(
    uint16_t port,
    uint16_t lo,
    uint16_t hi);

int32_t fb_net_sts2_is_hi_prio(
    uint32_t prio,
    uint32_t norm_prio);

uint32_t fb_net_sts2_fixup_dispatch_rv(
    uint32_t rv,
    uint32_t unexp,
    uint32_t not_init);

/* ---------- GARGO Wave 79: netwerk/protocol/http, netwerk/base, netwerk/cookie, security/certverifier ---------- */

int32_t fb_http_hcc_should_send_del(
    uint32_t kept_alive,
    uint32_t count,
    uint32_t can_send);

int32_t fb_http_hcc_fast_destroy(
    uint32_t both_called,
    uint32_t has_listener,
    uint32_t already_rel);

uint32_t fb_http_hcc_abort_status(
    uint32_t succeeded,
    uint32_t status,
    uint32_t abort_err);

int32_t fb_http_hcc_ignore_late_ipc(
    uint32_t start_called,
    uint32_t actor_deleted);

int32_t fb_http_hcc_should_set_status(
    uint32_t canceled,
    uint32_t succeeded);

int32_t fb_http_hcc_should_use_resp_head(
    uint32_t use_head,
    uint32_t canceled);

int32_t fb_http_hcc_should_wait_cookies(
    uint32_t should_wait,
    uint32_t recv_called);

int32_t fb_http_heca_prefer_v4_no_v6(
    uint32_t v6_state,
    uint32_t v6_na,
    uint32_t v4_state,
    uint32_t v4_ok);

uint32_t fb_http_heca_ip_pref(
    uint32_t v6_dis,
    uint32_t v4_dis,
    uint32_t pref_dis_v6,
    uint32_t pref_known,
    uint32_t pref_v4,
    uint32_t ncs_v4);

int32_t fb_http_heca_allow_h3(
    uint32_t h3_enabled,
    uint32_t using_socks,
    uint32_t caps,
    uint32_t disallow_h3);

int32_t fb_http_heca_need_altsvc_entry(
    uint32_t is_h3,
    uint32_t routed_empty);

int32_t fb_http_heca_validate_alt_direct(
    uint32_t is_h3,
    uint32_t routed_empty,
    uint32_t has_txn,
    uint32_t is_alt_val);

int32_t fb_http_heca_need_ip_lit_ts(
    uint32_t start_null,
    uint32_t is_ip_lit);

uint32_t fb_http_heca_classify_result(
    uint32_t is_0rtt_retry,
    uint32_t is_net_reset,
    uint32_t any_0rtt,
    uint32_t is_lna_denied,
    uint32_t is_sec_mod);

int32_t fb_http_heca_clear_client_auth(
    uint32_t paused,
    uint64_t id,
    uint64_t holder_id);

int32_t fb_http_hcp_barrier_wait(
    uint32_t new_barrier,
    uint32_t succeeded);

int32_t fb_http_hcp_can_get_sys_prompt(
    uint32_t has_browser,
    uint32_t is_auth1,
    uint32_t is_auth2);

int32_t fb_http_hcp_support_load_ctx(
    uint32_t is_load_ctx,
    uint32_t has_ctx);

int32_t fb_http_hcp_should_send_fail(
    uint32_t ipc_closed);

uint32_t fb_http_hcp_early_hint_rv(
    uint32_t linked,
    uint32_t ok_rv,
    uint32_t fail_rv);

int32_t fb_sec_cdbtd_skip_non_inherit(
    uint32_t trust,
    uint32_t inherits);

uint32_t fb_sec_cdbtd_nc_status(
    uint32_t srv_ok,
    uint32_t pr_err,
    uint32_t ext_not_found);

int32_t fb_sec_cdbtd_is_third_party_mod(
    uint32_t is_internal,
    uint32_t is_builtin,
    uint32_t is_os_client);

int32_t fb_net_loadi_should_check_client(
    uint32_t is_content,
    uint32_t has_client_info);

int32_t fb_net_loadi_is_exempt_ext_type(
    uint32_t ext_type,
    uint32_t dtd,
    uint32_t other,
    uint32_t spec,
    uint32_t save,
    uint32_t doc,
    uint32_t subdoc);

int32_t fb_net_loadi_sandbox_origin(
    uint32_t sandbox_flags,
    uint32_t sandbox_origin_flag);

uint32_t fb_net_loadi_upgrade_browser(
    uint32_t trustworthy,
    uint32_t is_loopback,
    uint32_t is_allowlisted,
    uint32_t upgrade_pref);

uint32_t fb_net_loadi_cookie_policy(
    uint32_t sec_flags,
    uint32_t mask,
    uint32_t def_val,
    uint32_t cors_inherit,
    uint32_t same_origin,
    uint32_t include_val);

int32_t fb_net_loadi_needs_real_cjs(
    uint32_t test_pref,
    uint32_t ctype,
    uint32_t favicon_type,
    uint32_t saveas_type);

uint32_t fb_net_loadi_set_include_cookies(
    uint32_t sec_flags,
    uint32_t mask,
    uint32_t include_val);

uint32_t fb_net_ckps_init_state(
    uint32_t initialized,
    uint32_t end_null,
    uint32_t init_db_conn);

int32_t fb_net_ckps_skip_init_db(
    uint32_t initialized,
    uint32_t init_db_conn);

int32_t fb_net_ckps_should_drop_valueless(
    uint32_t pref,
    uint32_t name_empty);

uint32_t fb_net_ckps_wal_checkpoint(
    uint32_t max_wal_bytes,
    int32_t page_size);

uint64_t fb_net_ckps_journal_size_limit(
    uint32_t max_wal_bytes,
    uint64_t overhead_bytes);

int32_t fb_sec_ev_valid_fp_len(
    uint64_t len,
    uint64_t expected);

int32_t fb_sec_ev_oid_len_ok(
    uint32_t oid_len,
    uint32_t max_bytes);

int32_t fb_sec_ev_policy_match(
    uint32_t policy_eq_cab,
    uint32_t policy_eq_entry);

/* ---------- GARGO Wave 80: webtransport, viewsource, url-classifier, res, ipc, file ---------- */

int32_t fb_net_wtsp_dtor_should_skip(
    uint32_t state,
    uint32_t neg_ok,
    uint32_t active,
    uint32_t close_pend);

int32_t fb_net_wtsp_is_active_with_session(
    uint32_t state,
    uint32_t active,
    uint32_t has_session);

int32_t fb_net_wtsp_sf_char_valid(
    uint8_t c);

int32_t fb_net_wtsp_can_retarget(
    uint32_t state,
    uint32_t init_state);

int32_t fb_net_wtsp_h2_disabled(
    uint32_t is_h2,
    uint32_t h2_enabled);

uint32_t fb_net_wtsp_stats_mode(
    uint32_t stop_called,
    uint32_t state,
    uint32_t done_state,
    uint32_t active_state,
    uint32_t has_cached,
    uint32_t has_session);

int32_t fb_net_wtsp_can_queue_sendgroup(
    uint32_t has_session,
    uint32_t state,
    uint32_t init_state,
    uint32_t neg_state);

uint32_t fb_net_wtsp_close_action(
    uint32_t state,
    uint32_t init_state,
    uint32_t done_state,
    uint32_t neg_state,
    uint32_t neg_ok,
    uint32_t active,
    uint32_t ccb_pend);

int32_t fb_net_vsc_set_doc_flag(
    uint32_t load_flags,
    uint32_t doc_flag);

uint32_t fb_net_vsc_or_doc_flag(
    uint32_t load_flags,
    uint32_t is_doc,
    uint32_t doc_flag);

uint32_t fb_net_vsc_principal_state(
    uint32_t has_uri,
    uint32_t is_vs_scheme);

int32_t fb_net_vsc_need_add_req(
    uint32_t has_lg);

int32_t fb_net_aucc_should_lookup(
    uint32_t state,
    uint32_t unclass);

uint32_t fb_net_aucc_next_table_state(
    uint32_t is_empty,
    uint32_t no_match,
    uint32_t match_val);

int32_t fb_net_aucc_complete_skip(
    uint32_t state,
    uint32_t no_match,
    uint32_t entity_match);

int32_t fb_net_aucc_should_check_exc(
    uint32_t tbl_empty,
    uint32_t has_exc);

uint64_t fb_net_aucc_trunc_len(
    uint64_t len,
    uint64_t max_len);

uint32_t fb_net_exph_stream_action(
    uint32_t canceled,
    uint32_t has_stream);

uint32_t fb_net_exph_fd_action(
    uint32_t canceled,
    uint32_t fd_valid);

uint32_t fb_net_exph_need_singleton_init(
    uint32_t has_singleton,
    uint32_t on_main);

int32_t fb_net_exph_allow_ext_res(
    uint32_t is_packaged,
    uint32_t app_contains);

int32_t fb_net_exph_should_check_dir(
    uint32_t is_dir);

uint32_t fb_net_neckop_pb_override(
    uint32_t is_not_null,
    uint32_t is_priv_valid,
    uint32_t is_priv,
    uint32_t unset,
    uint32_t priv_val,
    uint32_t not_priv);

uint32_t fb_net_neckop_ws_listener_action(
    uint32_t has_wgp,
    uint32_t same_parent);

int32_t fb_net_neckop_load_ctx_match(
    uint32_t has_ctx,
    uint32_t is_load_ctx_iid);

int32_t fb_net_neckop_is_open_args(
    uint32_t arg_type,
    uint32_t open_type);

int32_t fb_net_neckop_has_browser(
    uint32_t has_browser);

uint8_t fb_net_subph_unescape_2x(
    uint8_t c1,
    uint8_t c2);

int32_t fb_net_subph_is_query_or_ref(
    uint8_t c);

int32_t fb_net_subph_is_jar_flag(
    uint32_t flags,
    uint32_t jar_flag);

int32_t fb_net_subph_allow_scheme(
    uint32_t enforce,
    uint32_t is_file,
    uint32_t is_jar,
    uint32_t is_app,
    uint32_t is_res);

int32_t fb_net_subph_has_dot_dot(
    uint32_t found_mid,
    uint32_t ends_dot_dot);

int32_t fb_net_subph_same_port(
    int32_t port,
    int32_t src_port);

int32_t fb_net_subph_is_content_proc(
    uint32_t proc_type,
    uint32_t content_type);

int32_t fb_net_subph_need_dot_prefix(
    uint32_t ends_slash);

int32_t fb_net_fch_copy_chunk(
    int64_t len,
    int32_t chunk);

int32_t fb_net_fch_copy_full(
    uint32_t result,
    int32_t num);

uint32_t fb_net_fch_close_status(
    uint32_t failed,
    uint32_t status,
    uint32_t closed_rv);

int32_t fb_net_fch_dir_missing_async(
    uint32_t is_async,
    uint32_t rv,
    uint32_t not_found_rv);

int32_t fb_net_fch_mime_missing(
    uint32_t has_mime,
    uint32_t failed,
    uint32_t is_empty);

/* ---------- GARGO Wave 81: DocumentLoadListener, DataChannel, StreamConverterService, DocumentChannel*, ChannelClassifier* ---------- */

uint32_t fb_net_dll_effective_sandbox(
    uint32_t base_flags,
    uint32_t sec_flags,
    uint32_t err_page_flag);

uint32_t fb_net_dll_sec_flags_err(
    uint32_t is_err_page,
    uint32_t sec_flags,
    uint32_t err_flag);

int32_t fb_net_dll_should_force_inherit(
    uint32_t inherit_attrs,
    uint32_t is_data);

int32_t fb_net_dll_is_unknown_ct(
    uint32_t is_unk,
    uint32_t is_empty);

int32_t fb_net_dll_is_binary_ct(
    uint32_t has_hint,
    uint32_t img_ok,
    uint32_t is_guess,
    uint32_t is_octet,
    uint32_t is_bin_oct);

int32_t fb_net_dll_can_handle_ct(
    uint32_t can_handle,
    uint32_t unsupported);

uint64_t fb_net_dc_clamp_advance(
    uint64_t pos,
    uint64_t offset,
    uint64_t len);

uint64_t fb_net_dc_clamp_mms(
    uint64_t mms,
    uint64_t max_remote);

int32_t fb_net_dc_should_override_mms(
    int32_t pref_val,
    uint64_t cur_mms);

int32_t fb_net_dc_is_ts_close_state(
    uint32_t state,
    uint32_t closed,
    uint32_t none,
    uint32_t err);

uint32_t fb_net_dc_stream_step_action(
    uint16_t i,
    uint16_t ceiling,
    uint16_t id);

int32_t fb_net_dc_is_sctp_match(
    uint32_t is_sctp,
    uint32_t same_id);

int32_t fb_net_dc_can_send_pkt(
    uint32_t id_empty,
    uint32_t has_handler);

int32_t fb_net_scs_parse_locs_ok(
    int32_t from_loc,
    int32_t to_loc);

int32_t fb_net_scs_from_len(
    int32_t from_loc,
    int32_t to_loc);

int32_t fb_net_scs_is_white(
    uint32_t color,
    uint32_t white);

int32_t fb_net_scs_convert_null_arg(
    uint32_t has_from,
    uint32_t has_ft,
    uint32_t has_tt,
    uint32_t has_rv);

int32_t fb_net_scs_empty_graph(
    uint32_t vertex_count);

int32_t fb_net_dch_flags_match(
    uint32_t cur_flags,
    uint32_t new_flags,
    uint32_t may_change);

uint32_t fb_net_dch_may_change_flags(
    uint32_t is_obj,
    uint32_t was_opened,
    uint32_t doc_uri,
    uint32_t inherited);

int32_t fb_net_dch_is_fake_html_obj(
    uint32_t load_flags,
    uint32_t html_obj_flag,
    uint32_t doc_uri_flag);

int32_t fb_net_dch_should_remove_lg(
    uint32_t status,
    uint32_t lg_status);

int32_t fb_net_dch_is_doc_scheme_ok(
    uint32_t is_js,
    uint32_t is_crash);

int32_t fb_net_dcc_remote_uri_blocked(
    uint32_t is_not_remote,
    uint32_t allowed);

int32_t fb_net_dcc_should_add_lg(
    uint32_t is_not_dl,
    uint32_t has_lg);

int32_t fb_net_dcc_bc_invalid(
    uint32_t has_bc,
    uint32_t is_discarded);

int32_t fb_net_dcc_is_recursive_err(
    uint32_t status,
    uint32_t rec_err);

uint32_t fb_net_dcc_disconnect_mode(
    uint32_t cont_nav,
    uint32_t is_doc,
    uint32_t has_shell,
    uint32_t in_bfcache);

int32_t fb_net_ccu_is_match(
    uint32_t a,
    uint32_t b);

uint32_t fb_net_ccu_decision_event(
    uint32_t decision,
    uint32_t replaced,
    uint32_t rep_evt,
    uint32_t allow_evt);

int32_t fb_net_ccu_is_replaced(
    uint32_t decision,
    uint32_t replaced);

int32_t fb_net_ccu_should_notify_ann(
    uint32_t valid_flags,
    uint32_t third_party);

int32_t fb_net_ccu_use_cancel_by_uc(
    uint32_t has_http,
    uint32_t is_blocking_err);

uint32_t fb_net_ccu_fallback_state(
    uint32_t state,
    uint32_t unsafe_state);

int32_t fb_net_nccl_no_classifier_svc(
    uint32_t rv,
    uint32_t not_reg,
    uint32_t not_avail);

int32_t fb_net_nccl_skip_mark_entry(
    uint32_t is_blocking,
    uint32_t is_allowlisted);

int32_t fb_net_nccl_should_cache_ok(
    uint32_t succeeded);

int32_t fb_net_nccl_skip_not_cache(
    uint32_t failed,
    uint32_t from_cache);

int32_t fb_net_nccl_host_empty(
    uint32_t failed,
    uint32_t empty);

uint64_t fb_net_nccl_trunc_spec(
    uint64_t len,
    uint64_t max_len);

/* ---------- GARGO Wave 82: DataChannelDcSctp, URLPatternGlue, SFV, UrlClassifier*, nsAboutProtocolHandler, WebTransportStreamProxy ---------- */

int32_t fb_net_dcsctp_should_count_buf(
    uint32_t ppid,
    uint32_t empty_str,
    uint32_t empty_bin);

int32_t fb_net_dcsctp_send_errno(
    uint32_t status,
    uint32_t k_empty,
    uint32_t k_too_big,
    uint32_t k_res_ex,
    uint32_t k_shutdown,
    int32_t e_inval,
    int32_t e_msgsize,
    int32_t e_nobufs,
    int32_t e_pipe);

int32_t fb_net_dcsctp_is_control(
    uint32_t ppid,
    uint32_t ctrl_ppid);

uint32_t fb_net_dcsctp_route_msg(
    uint32_t is_ctrl,
    uint32_t has_chan,
    uint32_t has_pre);

uint16_t fb_net_dcsctp_min_streams(
    uint16_t in_max,
    uint16_t out_max);

uint32_t fb_net_dcsctp_conn_state_act(
    uint32_t state,
    uint32_t connecting,
    uint32_t open_st);

int32_t fb_net_dcsctp_reset_ok(
    uint32_t status,
    uint32_t performed);

int32_t fb_net_upgl_empty_match(
    uint32_t is_empty);

int32_t fb_net_upgl_group_idx_ok(
    uint64_t i,
    uint64_t group_len,
    uint64_t match_len);

int32_t fb_net_upgl_is_init_input(
    uint32_t input_type,
    uint32_t init_type);

int32_t fb_net_upgl_is_i_flag(
    uint16_t ch);

int32_t fb_net_upgl_can_unroot(
    uint32_t has_root);

int32_t fb_net_sfv_has_handle(
    uint32_t has_ptr);

int32_t fb_net_sfv_is_self_assign(
    uint32_t is_same);

int32_t fb_net_sfv_parse_failed(
    uint32_t failed);

int32_t fb_net_ucff_is_parent(
    uint32_t is_parent);

int32_t fb_net_ucff_has_name(
    uint32_t is_empty);

int32_t fb_net_ucc_is_doc_policy(
    uint32_t policy_type,
    uint32_t doc_type);

int32_t fb_net_ucc_can_trigger_uri(
    uint32_t is_content_prin,
    uint32_t is_http_s);

int32_t fb_net_ucc_can_use_prin(
    uint32_t has_prin,
    uint32_t is_content_prin);

int32_t fb_net_ucc_is_worker_client(
    uint32_t ctype,
    uint32_t shared_w,
    uint32_t svc_w);

uint32_t fb_net_ucc_default_flag(
    uint32_t flags,
    uint32_t default_flag);

int32_t fb_net_ucc_should_skip_feat(
    uint32_t has_flag,
    uint32_t skip_pref,
    uint32_t skip_pb,
    uint32_t is_pb);

uint64_t fb_net_ucc_trunc_spec(
    uint64_t len,
    uint64_t max_len);

uint32_t fb_net_abph_flags_for_uri(
    uint32_t base_flags,
    uint32_t mod_flags,
    uint32_t safe_bit,
    uint32_t linkable_bit,
    uint32_t trustworthy_bit,
    uint32_t dangerous_bit,
    uint32_t loadable_bit);

int32_t fb_net_abph_is_safe_module(
    uint32_t is_blank,
    uint32_t is_srcdoc);

int32_t fb_net_abph_is_not_reg(
    uint32_t rv,
    uint32_t not_reg);

int32_t fb_net_abph_is_safe_untrusted(
    uint32_t flags,
    uint32_t safe_bit);

int32_t fb_net_abph_loadinfo_mismatch(
    uint32_t a_eq_b);

int32_t fb_net_abph_has_base_uri(
    uint32_t has_ptr);

int32_t fb_net_abph_is_nested_type(
    uint32_t type_val,
    uint32_t nested_type);

int32_t fb_net_abph_inner_ok(
    uint32_t is_about,
    uint32_t is_content_acc);

int32_t fb_net_wtstr_has_writer(
    uint32_t has_writer);

int32_t fb_net_wtstr_has_reader(
    uint32_t has_reader);

int32_t fb_net_wtstr_should_close(
    uint32_t recv_done,
    uint64_t available);

int32_t fb_net_wtstr_is_on_sock(
    uint32_t on_sock);

/* ---------- GARGO Wave 83: ParentProcessDocumentChannel, ChannelClassifierService, WebTransportEventService, nsFileProtocolHandler, ConnectionDiagnostics, ChannelEventQueue, UrlClassifierExceptionList ---------- */

int32_t fb_net_ppdc_is_doc_load(
    uint32_t ctype,
    uint32_t obj_type);

uint32_t fb_net_ppdc_verify_action(
    uint32_t failed,
    uint32_t canceled);

int32_t fb_net_ppdc_should_disconnect(
    uint32_t cont_nav);

int32_t fb_net_ppdc_already_canceled(
    uint32_t canceled);

int32_t fb_net_ppdc_skip_observe(
    uint32_t has_chan,
    uint32_t same_chan);

int32_t fb_net_ppdc_should_set_sh(
    uint32_t is_doc,
    uint32_t has_shell,
    uint32_t has_sh);

uint64_t fb_net_ccs_chan_id(
    uint32_t has_chan,
    uint64_t id);

int32_t fb_net_ccs_no_listener(
    uint32_t has_svc,
    uint32_t has_lis);

int32_t fb_net_ccs_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_ccs_has_feat(
    uint32_t has_feat);

int32_t fb_net_wtes_has_listeners(
    uint64_t count);

int32_t fb_net_wtes_should_remove_win(
    uint32_t is_empty);

uint64_t fb_net_wtes_dec_count(
    uint64_t count,
    uint64_t delta);

uint32_t fb_net_wtes_observe_action(
    uint32_t is_shutdown,
    uint32_t is_destroyed,
    uint32_t has_lis);

int32_t fb_net_wtes_need_init_obs(
    uint32_t on_main);

int32_t fb_net_fph_host_non_empty(
    uint32_t is_empty);

int32_t fb_net_fph_is_desktop_bad(
    uint32_t failed,
    uint32_t ends_desktop);

int32_t fb_net_fph_not_file(
    uint32_t failed,
    uint32_t is_file);

int32_t fb_net_fph_url_bad(
    uint32_t failed,
    uint32_t is_empty);

int32_t fb_http_cdiag_ping_expired(
    uint32_t now,
    uint32_t sent,
    uint32_t timeout);

int32_t fb_http_cdiag_has_ping(
    uint32_t sent);

int64_t fb_http_cdiag_h3_metric(
    uint32_t has_sess,
    int64_t val);

uint32_t fb_http_cdiag_elapsed_ms(
    uint32_t now,
    uint32_t since);

int32_t fb_net_ceq_can_take(
    uint32_t suspended,
    uint32_t is_empty);

int32_t fb_net_ceq_suspend_empty(
    uint32_t suspend_cnt);

int32_t fb_net_ceq_resume_clear(
    uint32_t is_empty,
    uint32_t forced_cnt);

int32_t fb_net_ceq_skip_suppress(
    uint32_t on_main,
    uint32_t checked,
    uint32_t for_xhr);

int32_t fb_net_ceq_is_async_xhr(
    uint32_t ctype,
    uint32_t async_xhr_type);

int32_t fb_net_ceq_doc_suppressed(
    uint32_t has_doc,
    uint32_t suppressed);

int32_t fb_net_ceq_should_resume_other(
    uint32_t need_resume);

int32_t fb_net_ucel_pattern_site_match(
    uint32_t pat_empty,
    uint32_t site_empty);

int32_t fb_net_ucel_is_global(
    uint32_t top_empty);

uint64_t fb_net_ucel_match_len(
    uint64_t start,
    uint64_t end);

int32_t fb_net_ucel_has_exc(
    uint32_t has_ptr);

int32_t fb_net_ucel_is_empty(
    uint32_t is_empty);

int32_t fb_net_ucel_has_top_uri(
    uint32_t has_ptr);

/* ---------- GARGO Wave 84: ProfileKek, AIProtocolHandler, UrlClassifierFeatureEmailTrackingDataCollection, UrlClassifierFeatureTrackingProtection, UrlClassifierFeatureHarmfulAddonProtection, nsAboutCache, nsAboutCacheEntry, PageThumbProtocolHandler, MozNewTabWallpaperProtocolHandler ---------- */

int32_t fb_sec_pkek_choose_sync(
    uint32_t kek_exists,
    uint32_t kek_unlocked,
    uint32_t token_has_pw);

int32_t fb_sec_pkek_is_skippable(
    uint32_t sync_kind);

int32_t fb_sec_pkek_skip_on_pref(
    uint32_t pref_enabled);

int32_t fb_sec_pkek_continue_no_unlock(
    uint32_t pref_enabled);

int32_t fb_sec_pkek_needs_migrate(
    uint32_t has_local_kek,
    uint32_t created_ok);

int32_t fb_net_aiph_port_invalid(
    uint32_t port_failed,
    int32_t port);

int32_t fb_net_aiph_allowed_request(
    uint32_t pref_enabled,
    uint32_t valid_uri,
    uint32_t is_private);

int32_t fb_net_aiph_is_root_path(
    uint64_t path_len,
    uint8_t first_byte);

int32_t fb_net_aiph_needs_fallback_rv(
    uint32_t rv_succeeded,
    uint32_t is_not_num_err);

int32_t fb_net_aiph_use_shared_web(
    uint32_t fission_auto,
    int32_t strategy);

int32_t fb_net_aiph_is_doc_policy(
    uint32_t is_doc,
    uint32_t is_subdoc);

int32_t fb_net_ucetdc_skip_create(
    uint32_t pref_enabled,
    uint32_t is_third_party);

int32_t fb_net_ucetdc_no_bc(
    uint32_t has_bc,
    uint32_t is_discarded);

int32_t fb_net_ucetdc_is_content_tracker(
    uint32_t flags,
    uint32_t content_mask);

int32_t fb_net_ucetdc_should_notify_base(
    uint32_t email_tp_enabled);

int32_t fb_net_ucetdc_is_blocklist(
    uint32_t list_type,
    uint32_t blocklist_type);

int32_t fb_net_uctp_skip_create(
    uint32_t pref_enabled,
    uint32_t is_third_party);

int32_t fb_net_uctp_should_continue_after_allow(
    uint32_t is_allow_listed);

int32_t fb_net_uctp_should_continue_after_proc(
    uint32_t should_process);

int32_t fb_net_uctp_should_continue_decision(
    uint32_t is_blocked);

int32_t fb_net_uchap_skip_create(
    uint32_t pref_enabled,
    uint32_t addon_trig,
    uint32_t addon_load);

int32_t fb_net_uchap_is_recommended(
    uint32_t has_policy,
    uint32_t has_rec);

int32_t fb_net_uchap_should_continue_decision(
    uint32_t is_blocked);

int32_t fb_net_uchap_is_blocklist(
    uint32_t list_type,
    uint32_t blocklist_type);

int32_t fb_net_uchap_has_etld(
    uint32_t rv_failed,
    uint32_t is_empty);

int32_t fb_net_abc_is_overview(
    uint64_t storage_len);

uint64_t fb_net_abc_to_kib(
    uint64_t bytes);

int32_t fb_net_abc_storage_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_abc_expiry_kind(
    uint32_t exp_time);

int32_t fb_net_abc_show_list_link(
    uint32_t is_overview,
    uint32_t entry_count);

int32_t fb_net_abce_hexdump_row_max(
    int32_t remaining,
    int32_t max_rows);

int32_t fb_net_abce_glyph_kind(
    uint8_t b);

int32_t fb_net_abce_expiry_kind(
    uint32_t exp_time);

int32_t fb_net_abce_should_linkify(
    uint32_t new_uri_ok,
    uint32_t is_js,
    uint32_t is_data);

uint32_t fb_net_abce_uri_flags(
    uint32_t hide_flag,
    uint32_t safe_flag);

int32_t fb_net_ptph_host_allowed(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_ptph_query_bad(
    int32_t query_index);

int32_t fb_net_ptph_url_missing(
    uint32_t found,
    uint32_t is_void);

int32_t fb_net_ptph_new_stream_bad_args(
    uint32_t has_uri,
    uint32_t has_term);

int32_t fb_net_ptph_scheme_bad(
    uint32_t rv_failed,
    uint32_t is_scheme);

int32_t fb_net_ntwp_safe_component(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_ntwp_path_kind(
    uint64_t path_len,
    uint8_t first_byte);

int32_t fb_net_ntwp_new_stream_bad_args(
    uint32_t has_uri,
    uint32_t has_term);

int32_t fb_net_ntwp_scheme_bad(
    uint32_t rv_failed,
    uint32_t is_scheme);

int32_t fb_net_ntwp_host_bad(
    uint32_t rv_failed,
    uint32_t is_empty);

int32_t fb_net_ntwp_is_not_file(
    uint32_t is_file_scheme);

/* ---------- GARGO Wave 85: UrlClassifierExceptionListEntry, UrlClassifierFeatureBase, UrlClassifierFeature{Email,Social,Fingerprinting,Cryptomining}Protection, UrlClassifierFeature{ConsentManager,AntiFraud}Annotation, nsResProtocolHandler, NeckoChild ---------- */

int32_t fb_net_ucele_valid_category(
    uint32_t cat,
    uint32_t c_int,
    uint32_t c_base,
    uint32_t c_conv);

int32_t fb_net_ucele_category_allowed(
    uint32_t cat,
    uint32_t c_int,
    uint32_t c_base,
    uint32_t c_conv,
    uint32_t baseline_on,
    uint32_t conv_on);

int32_t fb_net_ucele_skip_private(
    uint32_t is_private,
    uint32_t pb_only);

int32_t fb_net_ucele_should_check_pref(
    uint32_t rv_ok,
    uint32_t is_empty);

int32_t fb_net_ucele_top_mismatch(
    uint32_t has_matcher,
    uint32_t has_top_uri,
    uint32_t top_matches);

int32_t fb_net_ucele_needs_comma(
    uint32_t is_empty);

int32_t fb_net_ucfb_valid_list_type(
    uint32_t list_type,
    uint32_t blocklist,
    uint32_t entitylist);

int32_t fb_net_ucfb_should_copy_table_name(
    uint32_t found);

int32_t fb_net_ucfb_clear_exc_list(
    uint32_t webcompat_on);

int32_t fb_net_ucfb_pref_non_empty(
    uint32_t is_empty);

int32_t fb_net_ucetp_skip_first_party(
    uint32_t is_third_party);

int32_t fb_net_ucetp_continue_allow(
    uint32_t is_allow_listed);

int32_t fb_net_ucetp_continue_proc(
    uint32_t should_process);

int32_t fb_net_ucetp_continue_decision(
    uint32_t is_blocked);

int32_t fb_net_ucstp_skip_first_party(
    uint32_t is_third_party);

int32_t fb_net_ucstp_continue_allow(
    uint32_t is_allow_listed);

int32_t fb_net_ucstp_continue_proc(
    uint32_t should_process);

int32_t fb_net_ucstp_continue_decision(
    uint32_t is_blocked);

int32_t fb_net_ucfpp_skip_first_party(
    uint32_t is_third_party);

int32_t fb_net_ucfpp_skip_passive(
    uint32_t is_passive);

int32_t fb_net_ucfpp_continue_allow(
    uint32_t is_allow_listed);

int32_t fb_net_ucfpp_continue_proc(
    uint32_t should_process);

int32_t fb_net_ucfpp_continue_decision(
    uint32_t is_blocked);

int32_t fb_net_uccma_skip_create(
    uint32_t pref_on,
    uint32_t tp_on);

int32_t fb_net_uccma_skip_first_party(
    uint32_t is_third_party);

int32_t fb_net_uccma_is_blocklist(
    uint32_t list_type,
    uint32_t blocklist_type);

int32_t fb_net_uccma_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_uccmp_skip_first_party(
    uint32_t is_third_party);

int32_t fb_net_uccmp_continue_allow(
    uint32_t is_allow_listed);

int32_t fb_net_uccmp_continue_proc(
    uint32_t should_process);

int32_t fb_net_uccmp_continue_decision(
    uint32_t is_blocked);

int32_t fb_net_ucafa_skip_create(
    uint32_t af_on,
    uint32_t fp_on);

int32_t fb_net_ucafa_skip_first_party(
    uint32_t is_third_party);

int32_t fb_net_ucafa_is_blocklist(
    uint32_t list_type,
    uint32_t blocklist_type);

int32_t fb_net_ucafa_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_resph_allow_content(
    uint32_t flags,
    uint32_t allow_mask);

int32_t fb_net_resph_special_host(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_resph_has_app_uri(
    uint64_t app_len);

uint64_t fb_net_resph_trim_len(
    uint64_t len);

int32_t fb_net_resph_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_neckoc_need_init(
    uint32_t has_global,
    uint32_t cpc_shutting_down);

int32_t fb_net_neckoc_has_obs(
    uint32_t has_ptr);

int32_t fb_net_neckoc_has_dns(
    uint32_t has_ptr);

int32_t fb_net_neckoc_is_child(
    uint32_t is_child);

/* ---------- GARGO Wave 86: WebSocketFrame, RemoteStreamGetter, DocumentChannelParent, nsViewSourceHandler, UrlClassifierFeature{Tracking,SocialTracking,Fingerprinting,Cryptomining}Annotation, UrlClassifierFeaturePhishingProtection, nsNetworkLinkService ---------- */

int32_t fb_net_wsf_null_out(
    uint32_t has_ptr);

int32_t fb_net_wsf_ipc_read_ok(
    uint32_t has_ts,
    uint32_t has_fin,
    uint32_t has_rsv1,
    uint32_t has_rsv2,
    uint32_t has_rsv3,
    uint32_t has_mask_bit);

int32_t fb_net_wsf_ipc_tail_ok(
    uint32_t op_ok,
    uint32_t mask_ok,
    uint32_t payload_ok);

int32_t fb_net_rsg_already_canceled(
    uint32_t is_canceled);

int32_t fb_net_rsg_has_pump(
    uint32_t has_pump);

int32_t fb_net_rsg_no_stream(
    uint32_t is_nothing);

int32_t fb_net_rsg_stream_null(
    uint32_t has_stream);

int32_t fb_net_rsg_is_canceled(
    uint32_t is_canceled);

int32_t fb_net_dcp_stale_epoch(
    uint64_t arg_epoch,
    uint64_t ctx_epoch);

int32_t fb_net_dcp_has_speculative(
    uint32_t has_listener);

int32_t fb_net_dcp_is_doc_load(
    uint32_t arg_type,
    uint32_t doc_type);

int32_t fb_net_dcp_has_client_info(
    uint32_t is_some);

int32_t fb_net_dcp_upgrade_failed(
    uint32_t is_resolve,
    uint32_t is_null_or_discarded);

int32_t fb_net_dcp_can_send(
    uint32_t can_send);

int32_t fb_net_vsh_has_nested(
    uint32_t has_ptr);

uint32_t fb_net_vsh_merge_ext_flag(
    uint32_t base_flags,
    uint32_t is_loadable,
    uint32_t ext_flag);

int32_t fb_net_vsh_no_colon(
    int32_t colon_idx);

int32_t fb_net_vsh_inner_start(
    int32_t colon_idx);

int32_t fb_net_vsh_has_instance(
    uint32_t has_ptr);

int32_t fb_net_ucta_skip_create(
    uint32_t pref_on);

int32_t fb_net_ucta_is_content_level2(
    uint32_t flags,
    uint32_t content_mask);

uint32_t fb_net_ucta_pick_notification(
    uint32_t flags,
    uint32_t content_mask,
    uint32_t lv2_evt,
    uint32_t lv1_evt);

int32_t fb_net_ucta_is_blocklist(
    uint32_t list_type,
    uint32_t blocklist_type);

int32_t fb_net_ucta_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_ucsta_is_blocklist(
    uint32_t list_type,
    uint32_t blocklist_type);

int32_t fb_net_ucsta_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_ucsta_name_matches(
    uint32_t is_eq);

int32_t fb_net_ucfpa_skip_passive(
    uint32_t is_passive);

int32_t fb_net_ucfpa_is_blocklist(
    uint32_t list_type,
    uint32_t blocklist_type);

int32_t fb_net_ucfpa_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_ucfpa_name_matches(
    uint32_t is_eq);

int32_t fb_net_uccma2_is_blocklist(
    uint32_t list_type,
    uint32_t blocklist_type);

int32_t fb_net_uccma2_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_uccma2_name_matches(
    uint32_t is_eq);

int32_t fb_net_ucpp_should_init(
    uint32_t has_feat,
    uint32_t pref_on);

int32_t fb_net_ucpp_should_shutdown(
    uint32_t has_feat);

int32_t fb_net_ucpp_include_feature(
    uint32_t pref_on);

int32_t fb_net_ucpp_name_matches(
    uint32_t pref_on,
    uint32_t is_eq);

int32_t fb_net_nls_has_netlink(
    uint32_t has_ptr);

int32_t fb_net_nls_should_notify_change(
    uint32_t pref_on);

int32_t fb_net_nls_has_obs(
    uint32_t has_ptr);

int32_t fb_net_nls_is_shutdown_topic(
    uint32_t is_eq);

uint32_t fb_net_nls_unknown_link_type(
    uint32_t unknown_const);

int32_t fb_net_nls_has_data(
    uint32_t has_ptr);

int32_t fb_net_nls_status_known(
    uint32_t is_known);

/* ---------- GARGO Wave 87: WebSocketEventListener{Parent,Child}, UrlClassifierFeatureCustomTables, ParentChannelWrapper, ProxyConfigLookup, UrlClassifierFeatureGlobalCache, nsSOCKSSocketProvider, ConnectionHandle, MozSrcProtocolHandler, DNSUtils, DataStorageManager ---------- */

int32_t fb_net_wselp_has_service(
    uint32_t has_ptr);

int32_t fb_net_wselp_frame_null(
    uint32_t has_ptr);

int32_t fb_net_wselp_should_unregister(
    uint32_t has_ptr);

int32_t fb_net_wselc_has_service(
    uint32_t has_ptr);

int32_t fb_net_wselc_can_dispatch(
    uint32_t has_service);

int32_t fb_net_ucct_list_kind(
    uint32_t list_type,
    uint32_t blocklist,
    uint32_t entitylist);

int32_t fb_net_ucct_has_out(
    uint32_t has_ptr);

int32_t fb_net_ucct_is_blocklist(
    uint32_t list_type,
    uint32_t blocklist);

int32_t fb_net_pcw_has_registrar(
    uint32_t has_ptr);

int32_t fb_net_pcw_has_classified(
    uint32_t has_ptr);

int32_t fb_net_pcw_should_split_list(
    uint32_t has_classified);

int32_t fb_net_pcl_is_trr_channel(
    uint32_t is_trr);

int32_t fb_net_pcl_has_http_internal(
    uint32_t has_ptr);

int32_t fb_net_pcl_use_pps2(
    uint32_t has_pps2);

int32_t fb_net_pcl_has_out_cancel(
    uint32_t has_ptr);

int32_t fb_net_ucgc_skip_create(
    uint32_t pref_on);

int32_t fb_net_ucgc_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_ucgc_name_matches(
    uint32_t is_eq);

int32_t fb_net_ucgc_need_init(
    uint32_t has_ptr);

int32_t fb_net_socks_pick_family(
    int32_t req_family,
    uint32_t is_file_uri,
    int32_t af_local);

int32_t fb_net_socks_is_file_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_socks_sock_null(
    uint32_t has_ptr);

int32_t fb_net_socks_layer_ok(
    uint32_t rv_succeeded);

int32_t fb_net_socks_add_failed(
    uint32_t rv_failed);

int32_t fb_http_chdl_has_conn(
    uint32_t has_ptr);

int32_t fb_http_chdl_reclaim_failed(
    uint32_t rv_failed);

int32_t fb_http_chdl_is_persistent(
    uint32_t is_pers);

int32_t fb_net_msrc_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_msrc_run_on_main(
    uint32_t is_main);

int32_t fb_net_msrc_resolve_ok(
    uint32_t has_gre);

int32_t fb_net_msrc_subst_ok(
    uint32_t resolve_ok);

int32_t fb_net_dnsu_is_main_thread(
    uint32_t is_main);

int32_t fb_net_dnsu_need_handler_init(
    uint32_t has_handler);

int32_t fb_net_dnsu_has_main_target(
    uint32_t has_ptr);

int32_t fb_net_dnsu_has_handler(
    uint32_t has_ptr);

int32_t fb_sec_dsm_not_main_thread(
    uint32_t is_main);

uint64_t fb_sec_dsm_value_len(
    uint32_t storage_kind,
    uint32_t hsts_kind);

int32_t fb_sec_dsm_already_created(
    uint32_t created_flag);

int32_t fb_sec_dsm_alt_svc_slot(
    uint32_t storage_kind,
    uint32_t expected);

int32_t fb_sec_dsm_valid_kind(
    uint32_t storage_kind,
    uint32_t k0,
    uint32_t k1,
    uint32_t k2,
    uint32_t k3);

int32_t fb_sec_dsm_is_hsts(
    uint32_t storage_kind,
    uint32_t hsts_kind);

/* ---------- GARGO Wave 88: AltDataOutputStreamParent, nsURLHelperUnix, WebSocketProtocolHandler, SimpleURIUnknownSchemes, LinkServiceCommon, nsSocketProviderService, nsWifiAccessPoint, ReplacedHttpResponse, FIPSUtils, CapsuleDecoder, nsNetworkInterface, NeckoCommon ---------- */

int32_t fb_http_adosp_should_send_err(
    uint32_t status_failed,
    uint32_t ipc_open);

int32_t fb_http_adosp_has_stream(
    uint32_t has_ptr);

int32_t fb_http_adosp_status_failed(
    uint32_t rv_failed);

int32_t fb_http_adosp_ipc_open(
    uint32_t is_open);

int32_t fb_net_urlhu_use_utf8(
    uint32_t eq_roundtrip);

int32_t fb_net_urlhu_escaped_ok(
    uint32_t esc_ok);

int32_t fb_net_urlhu_part_non_empty(
    uint32_t is_empty);

int32_t fb_net_urlhu_has_embedded_nul(
    uint64_t str_len,
    uint64_t c_len);

int32_t fb_net_wsph_is_encrypted(
    uint32_t enc);

int32_t fb_net_wsph_chan_kind(
    uint32_t is_child,
    uint32_t is_enc);

int32_t fb_net_wsph_is_child(
    uint32_t is_child);

int32_t fb_net_suus_contains(
    uint32_t is_found);

int32_t fb_net_suus_has_pref_str(
    uint32_t is_empty);

int32_t fb_net_lsc_has_seed(
    uint32_t has_seed);

int32_t fb_net_lsc_no_unseeded(
    uint32_t has_unseeded);

int32_t fb_net_lsc_skip_match(
    uint32_t id_empty,
    uint32_t parse_ok);

int32_t fb_net_lsc_digest_matches(
    uint32_t b64_ok,
    uint32_t is_eq);

int32_t fb_net_sps_provider_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_net_sps_has_singleton(
    uint32_t has_ptr);

int32_t fb_net_sps_run_on_main(
    uint32_t is_main);

int32_t fb_net_sps_nss_ready(
    uint32_t is_parent,
    uint32_t nss_ok);

int32_t fb_net_wap_cmp_u32(
    uint32_t a,
    uint32_t b);

int32_t fb_net_wap_cmp_i32(
    int32_t a,
    int32_t b);

int32_t fb_net_wap_is_equal(
    int32_t cmp_res);

int32_t fb_net_wap_has_out(
    uint32_t has_ptr);

int32_t fb_http_rhr_in_visit(
    uint32_t visit_depth);

uint32_t fb_http_rhr_visit_next(
    uint32_t visit_depth,
    int32_t delta);

int32_t fb_sec_fips_nss_ready(
    uint32_t is_init);

int32_t fb_sec_fips_has_module(
    uint32_t has_ptr);

int32_t fb_sec_fips_delete_ok(
    uint32_t is_sec_success);

int32_t fb_sec_fips_has_out(
    uint32_t has_ptr);

int32_t fb_http_cdec_u32_ok(
    uint32_t ok);

int32_t fb_http_cdec_varint_ok(
    uint32_t ok);

int32_t fb_http_cdec_bytes_ok(
    uint32_t ok);

int32_t fb_net_nintf_is_parent(
    uint32_t is_parent);

int32_t fb_net_nintf_has_mac(
    uint32_t has_ptr);

int32_t fb_net_ncom_failed(
    uint32_t rv_failed);

int32_t fb_net_ncom_skip_data(
    uint32_t rv_failed);

uint32_t fb_net_ncom_pick_status(
    uint32_t rv_ok,
    uint32_t param_status,
    uint32_t rv_status);

int32_t fb_net_ncom_has_multi(
    uint32_t has_ptr);

/* ---------- Wave 89: netwerk/ & security/ zero-alloc O(1) (45 exports) ---------- */
int32_t fb_net_serh_stream_ok(uint32_t has_stream);
int32_t fb_net_serh_can_finish(uint32_t rv_failed);
int32_t fb_net_serh_can_read_obj(uint32_t decode_failed, uint32_t stream_failed);
int32_t fb_net_b64e_should_append(uint32_t count);
int32_t fb_net_b64e_finish_truncate(uint32_t rv_failed);
uint32_t fb_net_abtbl_uri_flags(uint32_t safe_flag, uint32_t linkable_flag, uint32_t hide_flag);
int32_t fb_net_abtbl_has_uri(uint32_t has_uri);
int32_t fb_net_abtbl_step_ok(uint32_t rv_failed);
int32_t fb_net_dnslp_should_prioritize(uint32_t pref_on, uint32_t features, uint32_t supports_prio_flag);
uint32_t fb_net_dnslp_pick_priority(uint32_t should_prio, uint32_t high_prio, uint32_t normal_prio);
int32_t fb_net_dnslp_dispatch_failed(uint32_t rv_failed);
int32_t fb_sec_ctask_can_dispatch(uint32_t nss_ok, uint32_t has_target);
int32_t fb_sec_ctask_run_bg(uint32_t is_main_thread);
int32_t fb_sec_ctask_target_ready(uint32_t has_target);
int32_t fb_net_ucfr_out_uri_ok(uint32_t has_ptr);
int32_t fb_net_ucfr_out_feature_ok(uint32_t has_ptr);
int32_t fb_net_cps_should_touch_stale(uint32_t is_stale);
int32_t fb_net_cps_loop_limit(uint64_t raw_len);
int32_t fb_sec_rng_buf_ok(uint32_t has_buf);
int32_t fb_sec_rng_slot_ok(uint32_t has_slot);
int32_t fb_sec_rng_sec_ok(uint32_t is_sec_success);
int32_t fb_net_eomt_run_inline(uint32_t is_main_thread);
int32_t fb_net_eomt_needs_init(uint32_t has_singleton);
int32_t fb_net_eomt_is_on_thread(uint32_t is_main_thread);
uint32_t fb_sec_tlssp_map_rv(uint32_t rv_failed, uint32_t err_create_failed, uint32_t ok_code);
uint32_t fb_sec_sslsp_map_rv(uint32_t rv_failed, uint32_t err_create_failed, uint32_t ok_code);
int32_t fb_net_mnl_connect_action(uint32_t is_blocked, uint32_t is_paused, uint32_t has_override);
int32_t fb_net_mnl_send_blocked(uint32_t is_paused);
uint32_t fb_net_mnl_poll_mask(uint32_t in_flags, uint32_t write_flag, uint32_t is_paused);
int32_t fb_net_mnl_close_fd_ok(uint32_t has_fd);
int32_t fb_net_mnl_sendto_action(uint32_t is_failed, uint32_t is_reset, uint32_t is_would_block, uint32_t is_blocked);
int32_t fb_net_mnl_recvfrom_drop(int32_t count, uint32_t is_blocked);
int32_t fb_net_mnl_needs_init(uint32_t has_methods_ptr);
int32_t fb_sec_nch_main_thread_ok(uint32_t is_main_thread);
int32_t fb_sec_nch_l10n_action(uint32_t has_l10n, uint32_t past_shutdown);
int32_t fb_sec_nch_result_state(uint32_t error_failed, uint32_t is_void);
int32_t fb_sec_nch_use_utf8(uint32_t is_utf8);
int32_t fb_http_aconn_release_action(uint32_t new_count);
int32_t fb_http_aconn_delete_inline(uint32_t on_socket_thread);
int32_t fb_http_aconn_dispatch_failed(uint32_t rv_failed);
int32_t fb_net_phi_has_unsupported_flag(uint32_t flags, uint32_t unsupported_mask);
int32_t fb_net_phi_static_flags_match(uint32_t static_flags, uint32_t dynamic_flags, uint32_t dynamic_mask);
int32_t fb_net_phi_use_dynamic(uint32_t has_dynamic, uint32_t has_qi);
int32_t fb_net_slw_has_listener(uint32_t has_ptr);
int32_t fb_net_slw_should_forward(uint32_t has_retargetable);

/* ---------- Wave 90: netwerk/, security/ & xpcom/string/ (47 exports) ---------- */
uint64_t fb_net_wmon_next_poll_id(uint64_t cur_id);
int32_t fb_net_wmon_should_poll_type(uint32_t link_type, uint32_t wimax, uint32_t mobile, uint32_t unknown);
int32_t fb_net_wmon_observe_action(uint32_t was_polling, uint32_t should_poll);
int32_t fb_net_wmon_poll_id_stale(uint64_t req_id, uint64_t cur_id);
int32_t fb_net_wmon_should_resched(uint64_t req_id, uint64_t cur_id, uint32_t period_ms);
int32_t fb_net_wmon_listener_ok(uint32_t has_listener);
int32_t fb_net_wmon_has_entry(uint32_t has_entry);
int32_t fb_net_wmon_dec_poll_count(uint32_t should_poll);
int32_t fb_net_wmon_use_delayed(uint32_t wait_ms);
int32_t fb_net_wmon_len_changed(uint64_t new_len, uint64_t old_len);
int32_t fb_net_wmon_notify_listener(uint32_t has_sent, uint32_t changed);
int32_t fb_net_wmon_needs_thread(uint32_t has_thread);
int32_t fb_net_wmon_has_main_thread(uint32_t has_target);
int32_t fb_net_fuzz_size_ok(uint64_t size);
uint32_t fb_net_fuzz_poll_result(uint32_t in_flags, uint32_t read_flag, uint32_t write_flag, uint32_t has_buf, uint32_t allow_read);
int32_t fb_net_fuzz_recv_gate(uint32_t has_buf, uint32_t allow_read, uint32_t conn_closed, uint64_t buf_size);
int32_t fb_net_fuzz_clamp_amount(uint64_t buf_size, int32_t amount);
int32_t fb_net_fuzz_should_consume(uint32_t flags, uint32_t peek_flag);
int32_t fb_net_fuzz_done_action(uint32_t no_wait);
int32_t fb_net_fuzz_close_action(uint32_t has_unused_req, uint32_t main_done);
int32_t fb_net_fuzz_needs_init(uint32_t has_methods_ptr);
int32_t fb_sec_ndlg_confirm_args_ok(uint32_t has_cert, uint32_t has_trust, uint32_t has_confirm);
uint32_t fb_sec_ndlg_trust_mask(uint32_t trust_ssl, uint32_t ssl_flag, uint32_t trust_email, uint32_t email_flag);
int32_t fb_sec_ndlg_should_read_pw(uint32_t confirmed);
int32_t fb_sec_ndlg_prompt_ok(uint32_t has_prompt);
int32_t fb_sec_ndlg_should_assign_pw(uint32_t rv_ok, uint32_t has_retval);
int32_t fb_sec_ndh_watcher_ok(uint32_t rv_failed);
int32_t fb_sec_ndh_need_active_win(uint32_t has_parent);
int32_t fb_sec_ndh_pick_modal(uint32_t is_modal);
int32_t fb_sec_nmod_process_ok(uint32_t parent_only, uint32_t is_parent);
int32_t fb_sec_nmod_nss_ok(uint32_t nss_ready);
int32_t fb_sec_nmod_thread_ok(uint32_t main_only, uint32_t is_main);
int32_t fb_sec_nmod_should_qi(uint32_t rv_succeeded);
int32_t fb_net_mnlc_has_controller(uint32_t has_ptr);
int32_t fb_net_mnlc_init_ok(uint32_t rv_failed);
int32_t fb_net_mnlc_addr_family_kind(uint32_t family, uint32_t af_inet, uint32_t af_inet6);
int32_t fb_net_mnlc_needs_singleton(uint32_t has_ptr);
int32_t fb_str_tstr_index_in_bounds(uint32_t index, uint32_t length);
int32_t fb_str_tstr_mutable_ok(uint32_t is_mutable);
int32_t fb_http_wtsb_async_wait_ok(uint32_t rv_failed);
uint32_t fb_http_wtsb_state_after_init(uint32_t rv_failed, uint32_t waiting_state, uint32_t cur_state);
int32_t fb_http_wtss_has_listener(uint32_t has_ptr);
int32_t fb_http_wtss_has_internal(uint32_t has_ptr);
int32_t fb_net_trrli_out_arg_ok(uint32_t has_ptr);
int32_t fb_net_fsc_out_ok(uint32_t has_ptr);
int32_t fb_net_fsc_has_callback(uint32_t has_ptr);
uint32_t fb_http_mha_merge_auth_flags(uint32_t cur_flags, uint32_t conn_based_flag);

/* ---------- Wave 91: netwerk/ & security/ zero-alloc O(1) (47 exports) ---------- */
int32_t fb_net_nls2_addr_family_ok(uint32_t family, uint32_t af_inet, uint32_t af_inet6);
uint32_t fb_net_nls2_addr_size(uint32_t family, uint32_t af_inet, uint32_t sz4, uint32_t sz6);
int32_t fb_net_nls2_prefix_in_range(int32_t bits, int32_t addr_size);
uint8_t fb_net_nls2_prefix_mask(int32_t bits);
int32_t fb_net_nls2_neigh_init_ok(uint32_t has_dst);
int32_t fb_net_nls2_addr_init_ok(uint32_t has_addr);
int32_t fb_net_nls2_link_is_up(uint32_t flags, uint32_t running_flag, uint32_t loopback_flag);
int32_t fb_net_nls2_link_init_ok(uint32_t has_name);
uint64_t fb_net_nls2_mac_copy_len(uint64_t payload_len, uint64_t eth_alen);
int32_t fb_net_nls2_route_gw_match(uint32_t has_gw, uint32_t fam_a, uint32_t fam_b);
int32_t fb_net_nls2_route_src_match(uint32_t has_src, uint32_t fam_a, uint32_t fam_b);
int32_t fb_net_nls2_is_scope_universe(uint32_t scope, uint32_t universe_flag);
int32_t fb_sec_lks_init_gate(uint32_t is_main, uint32_t past_shutdown, uint32_t nss_ok);
int32_t fb_sec_lks_open_state(uint32_t is_shutdown, uint32_t has_keystore, uint32_t path_empty);
int32_t fb_sec_lks_has_profile(uint32_t is_empty);
int32_t fb_sec_lks_has_singleton(uint32_t has_ptr);
int32_t fb_sec_lks_should_shutdown(uint32_t is_shutdown);
int32_t fb_sec_lks_has_keystore(uint32_t has_ptr);
int32_t fb_sec_lks_should_wipe(uint64_t len);
int32_t fb_sec_lks_promise_ok(uint32_t rv_failed);
int32_t fb_sec_lks_migrate_warn(uint32_t rv_failed);
int32_t fb_sec_lks_dir_ok(uint32_t rv_failed, uint32_t has_dir);
int32_t fb_sec_osr_cx_ok(uint32_t has_cx);
int32_t fb_sec_osr_promise_ok(uint32_t rv_failed);
int32_t fb_sec_osr_has_target(uint32_t has_ptr);
int32_t fb_sec_osr_dispatch_failed(uint32_t rv_failed);
int32_t fb_sec_osr_should_reject(uint32_t rv_failed);
int32_t fb_sec_osr_has_last_changed_hi(uint64_t len);
int32_t fb_sec_eroots_has_module(uint32_t has_ptr);
int32_t fb_sec_eroots_off_main_ok(uint32_t is_main_thread);
int32_t fb_sec_eroots_cert_found(uint64_t handle, uint64_t invalid_handle);
int32_t fb_sec_eroots_is_root_flag(uint32_t is_root);
int32_t fb_sec_eroots_valid_slot_count(int32_t count);
int32_t fb_net_nmod_out_ptr_ok(uint32_t has_ptr);
int32_t fb_net_nmod_create_ok(uint32_t rv_failed);
int32_t fb_net_nmod_qi_failed(uint32_t rv_failed);
int32_t fb_net_nmod_https_init_ok(uint32_t rv_failed);
int32_t fb_net_dbusw_is_wifi_dev(uint32_t dev_type, uint32_t wifi_type);
int32_t fb_net_dbusw_ssid_len_ok(uint64_t len, uint64_t max_len);
int32_t fb_net_dbusw_signal_dbm(uint32_t strength_pct);
int32_t fb_net_dbusw_has_proxy(uint32_t has_ptr);
int32_t fb_net_dbusw_mac_tok_ok(uint32_t has_tok);
int32_t fb_http_nullc_has_timed_iface(uint32_t has_ptr);
int32_t fb_http_nullc_csec_ok(uint32_t rv_failed);
int32_t fb_http_nullc_stamp_is_null(uint32_t is_null);
int64_t fb_http_nullc_time_usec(int64_t creation_usec, double delta_sec);
int32_t fb_http_hecmd_has_h1(uint32_t has_ptr);

/* ---------- Wave 92: mega hot-path netwerk/ & security/ (46 exports) ---------- */
int32_t fb_net_cks_samesite_action(uint32_t same_site, uint32_t strict_v, uint32_t none_v, uint32_t unset_v, uint32_t lax_by_default);
int32_t fb_net_cks_allow_boomerang(uint32_t lax_by_default, uint32_t is_unset, uint32_t had_cross_site_redir, uint32_t pref_on);
int32_t fb_net_cks_lax_post_ok(int64_t current_us, int64_t update_us, int64_t timeout_sec);
int32_t fb_net_cks_storage_kind(uint32_t in_shutdown, uint32_t no_persistent);
int32_t fb_net_cks_use_child(uint32_t is_child);
int32_t fb_net_cks_init_cookie_ok(uint32_t rv_succeeded);
int32_t fb_net_cks_pb_behavior_pick(uint32_t has_pb_pref, uint32_t has_reg_pref);
int32_t fb_net_cks_retire_ok(uint32_t has_persistent);
int32_t fb_net_cks_should_close(uint32_t has_persistent);
uint32_t fb_net_trr2_priority(uint32_t high_prio_pref, uint32_t high_val, uint32_t norm_val);
int32_t fb_net_trr2_type_allowed(uint32_t trr_type, uint32_t t_a, uint32_t t_aaaa, uint32_t t_ns, uint32_t t_txt, uint32_t t_svcb, uint32_t t_httpssvc);
int32_t fb_net_trr2_should_check_blocklist(uint32_t trr_type, uint32_t t_a, uint32_t t_aaaa, uint32_t eff_mode, uint32_t only_mode);
int32_t fb_net_trr2_query_prefix_kind(uint32_t query_empty);
uint32_t fb_net_trr2_fresh_conn_flags(uint32_t base_flags, uint32_t use_fresh, uint32_t fresh_flag);
int32_t fb_net_trr2_should_fail_run(uint32_t has_service, uint32_t send_failed);
int32_t fb_net_trr2_is_timeout_timer(uint32_t timer_eq);
int32_t fb_net_trr2_can_send_http(uint32_t is_cancelled, uint32_t type_ok, uint32_t blocked);
int32_t fb_net_trr2_channel_ok(uint32_t rv_failed, uint32_t has_chan);
int32_t fb_net_trr2_has_packet(uint32_t has_ptr);
int32_t fb_http_ccv_brotli_need_dict(uint32_t mode, uint32_t dict_mode);
int32_t fb_http_ccv_dict_ready_ok(uint32_t dict_ready);
int32_t fb_http_ccv_should_attach_dict(uint64_t dict_len);
int32_t fb_http_ccv_should_end_zlib(uint32_t stream_init, uint32_t stream_ended);
int32_t fb_http_ccv_should_report_err(uint32_t is_private);
int32_t fb_http_ccv_zstd_is_dict_mode(uint32_t mode, uint32_t dict_mode);
int32_t fb_http_ccv_has_retarget_req(uint32_t has_ptr);
int32_t fb_sec_sscv_override_allowed(uint32_t is_ipv6);
int32_t fb_sec_sscv_has_sss(uint32_t has_ptr);
int32_t fb_sec_sscv_has_pkps(uint32_t has_ptr);
int32_t fb_sec_sscv_has_pool(uint32_t has_ptr);
int32_t fb_sec_sscv_step_ok(uint32_t rv_failed);
uint32_t fb_sec_tsi_old_error_category(uint32_t is_untrusted, uint32_t is_domain, uint32_t is_time, uint32_t c_trust, uint32_t c_domain, uint32_t c_time, uint32_t c_unset);
int32_t fb_sec_tsi_has_error_name(uint32_t has_ptr);
int32_t fb_sec_tsi_write_ok(uint32_t rv_failed);
uint32_t fb_sec_tsi_pick_u16(uint32_t is_some, uint32_t val);
int32_t fb_sec_tsi_pick_bool(uint32_t is_some, uint32_t val);
int32_t fb_sec_tsi_status_present(uint32_t present);
int32_t fb_sec_tsi_iid_match(uint32_t eq);
int32_t fb_sec_tsi_has_cert_qi(uint32_t has_cert, uint32_t has_qi);
int32_t fb_net_sks_path_fits(uint64_t buf_size, uint64_t path_len);
int32_t fb_net_sks_str_fits(uint64_t str_len, uint64_t max_len);
int32_t fb_net_sks_addr_family_kind(uint32_t family, uint32_t af_inet, uint32_t af_inet6);
int32_t fb_net_sks_is_connected(uint32_t state, uint32_t connected_state);
int32_t fb_net_sks_has_pending_err(int32_t err_code);
int32_t fb_net_itp_can_notify(uint32_t has_listener, uint32_t has_transport);
int32_t fb_net_itp_notify_ok(uint32_t rv_succeeded);

/* Wave 93: netwerk/cache2, netwerk/protocol/http, netwerk/dns, netwerk/base, security/manager/ssl */
int32_t fb_net_cfio_can_dispatch_release(uint32_t has_io_man, uint32_t has_io_thread, uint32_t on_io_thread);
int32_t fb_net_cfio_release_should_delete(uint32_t new_refcnt);
int32_t fb_net_cfio_set_pinned_outcome(uint32_t pinned, uint32_t doom_when_pinned, uint32_t doom_when_non_pinned);
int32_t fb_net_cfio_should_close_in_dtor(uint32_t is_closed, uint32_t has_io_man);
int32_t fb_net_cfio_handle_is_usable(uint32_t has_handle, uint32_t is_doomed);
int32_t fb_net_cfio_should_remove_entry(uint32_t entry_is_empty);
int32_t fb_net_cfio_active_handle_include(uint32_t is_doomed);
int32_t fb_net_cfio_wait_async(uint32_t async_running);
int32_t fb_http_hdl_can_init_in_shutdown(uint32_t in_shutdown, uint32_t has_xpcshell_env);
int32_t fb_http_hdl_should_shutdown(uint32_t prev_shutdown_called);
int32_t fb_http_hdl_include_jxl(uint32_t jxl_enabled);
int32_t fb_http_hdl_doc_include_images(uint32_t include_images);
int32_t fb_http_hdl_need_app_name_fallback(uint64_t app_name_len, uint32_t has_app_info);
int32_t fb_http_hdl_should_init_conn_mgr(uint32_t is_child, uint32_t has_conn_mgr);
int32_t fb_http_hdl_can_make_token_bucket(uint32_t has_conn_mgr, uint32_t is_child);
int32_t fb_http_hdl_use_qlog_dir(uint32_t qlog_enabled);
int32_t fb_http_hdl_parental_should_cache(uint32_t in_shutdown_confirmed);
uint32_t fb_net_css_pool_limit_bytes(uint32_t raw_limit);
int32_t fb_net_css_pool_limit_clipped(uint32_t raw_limit);
int32_t fb_net_css_should_set_service(uint32_t flags, uint32_t dont_report_flag);
int32_t fb_net_css_walk_mem_done(uint64_t next_idx, uint64_t len, uint32_t canceled);
uint64_t fb_net_css_walk_mem_capacity_bytes(uint64_t capacity_kb);
uint64_t fb_net_css_walk_disk_size_bytes(uint64_t size_kb);
int32_t fb_net_css_walk_disk_should_continue(uint32_t canceled, uint32_t shutting_down);
int32_t fb_net_css_is_on_mgmt_thread(uint32_t rv_succeeded, uint32_t current_thread);
int32_t fb_net_dns2_has_cname_flag(uint32_t flags, uint32_t cname_flag);
int32_t fb_net_dns2_cname_source(uint32_t has_addr_info, uint32_t cname_empty);
int32_t fb_net_dns2_is_trr(uint32_t has_addr_info, uint32_t info_is_trr);
double fb_net_dns2_trr_duration(uint32_t has_addr_info, uint32_t info_is_trr, double dur);
int32_t fb_net_dns2_port_for_family(uint32_t family, uint32_t af_inet, uint32_t af_inet6);
int32_t fb_net_dns2_iter_gencnt_mismatch(int32_t iter_gencnt, int32_t record_gencnt);
int32_t fb_net_dns2_can_report_unusable(uint32_t has_addr_info, int32_t iter_gencnt, int32_t record_gencnt, uint32_t has_iter);
int32_t fb_net_udps_can_post_event(uint32_t has_sts);
int32_t fb_net_udps_stream_close_state(uint32_t is_closed, uint32_t sock_closed);
int32_t fb_net_udps_stream_status(uint32_t is_closed);
int32_t fb_net_udps_write_guard(uint32_t is_closed, uint32_t sock_closed, uint32_t has_fd);
int32_t fb_net_udps_msg_close_action(uint32_t cond_failed, uint32_t attached);
int32_t fb_net_udps_poll_error(uint32_t out_flags, uint32_t hup_flag, uint32_t nval_flag);
int32_t fb_net_udps_init_port_clamp(int32_t port);
int32_t fb_net_udps_addr_family_valid(uint32_t family, uint32_t af_inet, uint32_t af_inet6);
int32_t fb_sec_pk11_can_get_singleton(uint32_t is_main_thread, uint32_t in_xpcom_shutdown);
int32_t fb_sec_pk11_module_op_guard(uint32_t is_main_thread, uint32_t name_empty);
int32_t fb_sec_pk11_nss_ready_for_op(uint32_t nss_initialized);
int32_t fb_sec_pk11_sec_status_ok(int32_t srv, int32_t sec_success);
int32_t fb_sec_pk11_list_skip_internal(uint32_t is_internal);
int32_t fb_sec_pk11_should_use_utility_proc(uint32_t utility_enabled, uint32_t in_safe_mode);
int32_t fb_sec_pk11_can_dispatch_task(uint32_t has_nss, uint32_t rv_succeeded);
int32_t fb_sec_pk11_add_module_result(uint32_t is_resolve, uint32_t rv_succeeded);

/* ---------- GARGO Wave 4: PLDHashTable / nsTArray / Props / WildCard ---------- */


/* ---------- GARGO Wave 4: xpcom/ds, xpcom/io (restored from 9e65155) ---------- */

uint32_t fb_xpcom_pld_hash1(
    uint32_t hash0,
    uint32_t hash_shift);

uint32_t fb_xpcom_pld_hash2(
    uint32_t hash0,
    uint32_t hash_shift,
    uint32_t *out_mask);

uint32_t fb_xpcom_pld_max_load(
    uint32_t cap);

uint32_t fb_xpcom_pld_max_load_growth_fail(
    uint32_t cap);

uint32_t fb_xpcom_pld_min_load(
    uint32_t cap);

uint32_t fb_xpcom_pld_compute_key_hash(
    uint32_t scrambled);

int32_t fb_xpcom_tarray_twice_fits_u32(
    uint64_t capacity,
    uint64_t elem_size);

int32_t fb_xpcom_props_is_eol_u16(
    uint16_t ch);

int32_t fb_xpcom_wildcard_alpha(
    uint32_t ch);

int32_t fb_xpcom_wildcard_alnum(
    uint32_t ch);

uint32_t fb_xpcom_wildcard_lower(
    uint32_t ch);

uint32_t fb_xpcom_wildcard_upper(
    uint32_t ch);

uint32_t fb_dom_flac_header_block_len_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_flac_is_header_block_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_flac_parse_streaminfo_tail_u8(
    const uint8_t* src_ptr,
    uint64_t src_len,
    uint32_t* out_rate,
    uint32_t* out_channels,
    uint32_t* out_bps,
    uint64_t* out_frames);

int32_t fb_dom_wave_riff_header_byte_valid(
    int32_t pos,
    uint8_t byte_val);

uint32_t fb_dom_wave_read_u32_be(
    const uint8_t* src_ptr,
    uint64_t src_len);

uint32_t fb_dom_wave_read_u32_le(
    const uint8_t* src_ptr,
    uint64_t src_len);

uint16_t fb_dom_wave_read_u16_le(
    const uint8_t* src_ptr,
    uint64_t src_len);

uint32_t fb_dom_webm_vint_length(
    uint8_t first_byte,
    uint32_t* out_mask);

int32_t fb_dom_matroska_is_mime_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_mp4_is_h264_mime_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_mp4_is_aac_mime_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);

int32_t fb_dom_mp4_is_hevc_mime_u8(
    const uint8_t* src_ptr,
    uint64_t src_len);
/* ---------- GARGO Wave 5: SlicedStream / Deque / Storage / INI / Irish / Unichar / Lwbrk ---------- */

uint64_t fb_xpcom_sliced_adjust_range(
    uint64_t cur_pos,
    uint64_t start,
    uint64_t length,
    uint64_t req_range);

uint64_t fb_xpcom_deque_wrap_idx(
    uint64_t origin,
    uint64_t offset,
    uint64_t cap);

int32_t fb_xpcom_is_pow2_u32(
    uint32_t val);

int32_t fb_xpcom_ini_contains_null(
    const uint8_t *ptr,
    uint64_t len);

uint8_t fb_xpcom_irish_get_class(
    uint32_t ch,
    uint8_t is_gen_letter);

uint8_t fb_xpcom_irish_state_step(
    uint8_t cls,
    uint8_t state);

int32_t fb_xpcom_unicode_is_punct_word_select(
    uint16_t ch,
    uint8_t cat,
    uint8_t stop_at_underscore);

uint32_t fb_xpcom_to_lower_ascii_u32(
    uint32_t ch);

uint32_t fb_xpcom_to_upper_ascii_u32(
    uint32_t ch);

int32_t fb_xpcom_lwbrk_use_default_seg(
    uint8_t word_break,
    uint8_t level,
    uint8_t is_cjk);

int32_t fb_xpcom_lwbrk_strictness_to_int(
    uint8_t rule);

int32_t fb_xpcom_lwbrk_word_option_to_int(
    uint8_t rule);

/* Wave 6: dom/media/platforms/agnostic/bytestreams/{Adts,AnnexB,H264},
 *         dom/media/mp4/{Box,MP4Decoder}, dom/canvas/WebGLValidateStrings */
int32_t fb_dom_adts_get_freq_index(
    uint32_t sample_rate);

int32_t fb_dom_adts_matches_sync(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_adts_header_size(
    uint32_t have_crc);

int32_t fb_dom_adts_parse_frame_header(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t *out_fields);

int32_t fb_dom_annexb_is_annexb(
    const uint8_t *src_ptr,
    uint64_t src_len);

int64_t fb_dom_annexb_find_start_code(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint32_t prev_zero,
    uint64_t *out_start_size);

uint32_t fb_dom_h264_sps_colorspace(
    int32_t primaries,
    int32_t transfer,
    int32_t matrix);

uint32_t fb_dom_h264_sps_color_depth(
    uint32_t bit_depth_luma_minus8);

uint32_t fb_dom_mp4_box_offset(
    uint32_t atom_type);

int32_t fb_dom_mp4_is_type_valid_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_webgl_is_valid_glsl_char(
    uint8_t c);

int32_t fb_dom_webgl_is_valid_preproc_or_glsl(
    uint8_t c);
/* ---------- GARGO Wave 6: nsEscape / Base64 / Dafsa / Tokenizer / VerCmp / Charset ---------- */

int32_t fb_xpcom_escape_dont_need(
    uint16_t ch,
    uint32_t flags);

int32_t fb_xpcom_b64_decode_4to3(
    uint8_t w,
    uint8_t x,
    uint8_t y,
    uint8_t z,
    uint8_t *out);

int32_t fb_xpcom_b64_decode_3to2(
    uint8_t w,
    uint8_t x,
    uint8_t y,
    uint8_t *out);

uint8_t fb_xpcom_b64_decode_2to1(
    uint8_t w,
    uint8_t x);

int32_t fb_xpcom_dafsa_is_eol(
    uint8_t b);

int32_t fb_xpcom_dafsa_is_end_match(
    uint8_t b,
    uint8_t key_ch);

int32_t fb_xpcom_dafsa_get_return_val(
    uint8_t b,
    int32_t *out_val);

int32_t fb_xpcom_tok_contains_u8(
    const uint8_t *list,
    uint8_t needle);

int32_t fb_xpcom_tok_contains_u16(
    const uint16_t *list,
    uint16_t needle);

int32_t fb_xpcom_ver_cmp_i32(
    int32_t a,
    int32_t b);

int32_t fb_xpcom_ver_strnncmp(
    const uint8_t *a_ptr,
    uint32_t a_len,
    const uint8_t *b_ptr,
    uint32_t b_len);

int32_t fb_xpcom_is_stateful_charset(
    const uint8_t *ptr);

/* Wave 7: dom/media/{bytestreams/H265,webcodecs,wave,flac,webm,ogg,mp3,ADTS} */
uint32_t fb_dom_h265_max_luma_ps(
    uint8_t level_idc);

uint32_t fb_dom_h265_dpb_max_pic_buf(
    uint8_t profile_idc);

int32_t fb_dom_webcodecs_codec_type_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_webcodecs_wav_codec_id_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_webcodecs_is_known_audio_codec_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_wave_is_mime_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_wave_is_supported_codec_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_flac_is_mime_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_webm_mime_kind_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_ogg_is_mime_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_ogg_codec_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_adts_is_mime_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_mp3_is_mime_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);
/* ---------- GARGO Wave 7: Unichar / Escape / CRT / Dafsa / VerCmp / Deque / Bundle / XmlDecl ---------- */

int32_t fb_xpcom_is_seg_break_skip(
    uint32_t u,
    uint8_t is_eaw_fhw_no_emoji,
    uint8_t is_hangul);

int32_t fb_xpcom_is_ea_punct(
    uint32_t u,
    uint8_t is_eaw_fhw,
    uint8_t is_punct);

int32_t fb_xpcom_esc_is_html_special(
    uint8_t ch);

uint8_t fb_xpcom_esc_classify_action(
    uint8_t filtered,
    uint8_t kept);

int32_t fb_xpcom_crt_is_delim_bit(
    uint8_t mask_byte,
    uint8_t ch);

uint8_t fb_xpcom_crt_set_delim_bit(
    uint8_t mask_byte,
    uint8_t ch);

int32_t fb_xpcom_dafsa_is_match(
    uint8_t b,
    uint8_t key_ch);

int32_t fb_xpcom_ver_strcmp(
    const uint8_t *a_ptr,
    const uint8_t *b_ptr);

uint64_t fb_xpcom_deque_prev_origin(
    uint64_t origin,
    uint64_t cap);

uint64_t fb_xpcom_deque_grow_bytes(
    uint64_t cap,
    uint64_t elem_size);

int32_t fb_xpcom_is_content_bundle(
    const uint8_t *ptr,
    uint64_t len);

int32_t fb_xpcom_xml_decl_extract_enc(
    const uint8_t *ptr,
    int32_t len,
    int32_t *out_start,
    int32_t *out_len);

/* Wave 8: dom/base/{WindowFeatures,BodyUtil,MimeType,DirectionalityUtils},
 *         dom/crypto/{CryptoBuffer,KeyAlgorithmProxy} */
int32_t fb_dom_window_feature_is_sep(
    uint8_t c);

int32_t fb_dom_window_feature_parse_bool_lit_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_body_push_over_crlf_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_body_is_form_data_mime_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_body_is_urlencoded_mime_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_http_is_ws_u8(
    uint8_t c);

int32_t fb_dom_http_is_token_point_u8(
    uint8_t c);

int32_t fb_dom_http_is_quoted_token_point_u8(
    uint8_t c);

int32_t fb_dom_mime_is_base64_param_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_mime_is_base64_param_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int64_t fb_dom_mime_find_comma_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_crypto_read_be_u64(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t max_bytes,
    uint64_t *out_val);

int32_t fb_dom_webcrypto_jwk_alg_id_u16(
    const uint16_t *alg_ptr,
    uint64_t alg_len,
    const uint16_t *param_ptr,
    uint64_t param_len,
    uint32_t aes_len);

uint32_t fb_dom_dir_next_codepoint_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint64_t start_idx,
    uint64_t *out_end_idx);
/* ---------- GARGO Wave 8: PLDHash / Snappy / nsID / Unichar / LangScript ---------- */

int32_t fb_xpcom_pld_match_slot_keyhash(
    uint32_t slot_hash,
    uint32_t key_hash);

uint32_t fb_xpcom_pld_next_probe_idx(
    uint32_t hash1,
    uint32_t hash2,
    uint32_t size_mask);

int32_t fb_xpcom_pld_should_shrink(
    uint32_t removed,
    uint32_t entry_count,
    uint32_t capacity,
    uint32_t min_cap,
    uint32_t min_load);

int32_t fb_xpcom_pld_grow_delta_log2(
    uint32_t removed,
    uint32_t capacity);

int32_t fb_xpcom_pld_is_live_hash(
    uint32_t slot_hash);

uint32_t fb_xpcom_pld_next_slot_masked(
    uint32_t idx,
    uint32_t mask);

int32_t fb_xpcom_snappy_header_ok(
    uint64_t source_len,
    uint64_t hdr_len);

uint64_t fb_xpcom_snappy_max_frame_len(
    uint64_t hdr_len,
    uint64_t crc_len,
    uint64_t max_comp_len);

int32_t fb_xpcom_nsid_stamp_uuid_v4(
    uint16_t m2,
    uint8_t m3_0,
    uint16_t *out_m2,
    uint8_t *out_m3_0);

int32_t fb_xpcom_nsid_is_valid_len(
    uint64_t len);

int32_t fb_xpcom_unichar_is_ascii(
    uint32_t ch);

int32_t fb_xpcom_lang_script_group_id(
    const uint8_t *ptr,
    uint64_t len);

/* Wave 9: dom/html/HTMLInputElement, dom/html/input/DateTimeInputTypes,
 *         dom/fetch/InternalHeaders, dom/svg/SVGDataParser, dom/media/TimeUnits */
int32_t fb_dom_html_months_since_1970(
    uint32_t year,
    uint32_t month);

int32_t fb_dom_html_is_leap_year(
    uint32_t year);

uint32_t fb_dom_html_day_of_week(
    uint32_t year,
    uint32_t month,
    uint32_t day,
    uint32_t iso_week);

uint32_t fb_dom_html_max_week_in_year(
    uint32_t year);

uint32_t fb_dom_html_days_in_month(
    uint32_t month,
    uint32_t year);

int64_t fb_dom_html_days_since_epoch_from_week(
    uint32_t year,
    uint32_t week);

int32_t fb_dom_html_digit_substr_to_u32(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint32_t start,
    uint32_t sub_len,
    uint32_t *out_val);

int32_t fb_dom_datetime_get_time_from_ms(
    double value,
    uint16_t *out_h,
    uint16_t *out_m,
    uint16_t *out_s,
    uint16_t *out_ms);

int32_t fb_dom_fetch_is_priv_nocors_header_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_svg_skip_wsp_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint64_t *out_consumed);

int32_t fb_dom_media_mult_s64_u32(
    int64_t a,
    int64_t b,
    int64_t *out_high,
    uint32_t *out_low);

int32_t fb_dom_media_timeunit_cmp(
    int64_t a_ticks,
    int64_t a_base,
    int64_t b_ticks,
    int64_t b_base);
/* ---------- GARGO Wave 9: MemReporter / StringStream / StorageStream / Properties ---------- */

uint64_t fb_xpcom_mem_heap_overhead(
    uint64_t waste,
    uint64_t bookkeeping,
    uint64_t pages_dirty,
    uint64_t bin_unused);

int64_t fb_xpcom_mem_overhead_frac(
    uint64_t overhead,
    uint64_t allocated);

uint64_t fb_xpcom_strstream_remaining(
    uint64_t len,
    uint64_t offset);

uint32_t fb_xpcom_strstream_clamp_read(
    uint32_t req,
    uint64_t max_count);

int32_t fb_xpcom_strstream_seek_pos(
    int32_t whence,
    int64_t offset,
    uint64_t cur,
    uint64_t len,
    uint64_t *out_pos);

uint32_t fb_xpcom_storage_write_clamp(
    uint32_t req,
    uint32_t max_len,
    uint32_t logical_len);

int32_t fb_xpcom_storage_seg_trim_last(
    int32_t new_seg,
    int32_t seg_offset);

int64_t fb_xpcom_storage_seek_resolve(
    int32_t pos,
    uint32_t logical_len);

int32_t fb_xpcom_props_is_comment_start(
    uint16_t ch);

int32_t fb_xpcom_props_is_key_delim(
    uint16_t ch);

int32_t fb_xpcom_props_is_unicode_esc(
    uint16_t ch);

uint16_t fb_xpcom_props_escape_char_out(
    uint16_t ch);

/* ---------- GARGO Wave 10: BinaryStream / Variant / Linebreak / Multiplex / Props ---------- */

uint16_t fb_xpcom_bswap16_if_le(
    uint16_t val,
    uint8_t is_le);

uint32_t fb_xpcom_bswap32_if_le(
    uint32_t val,
    uint8_t is_le);

uint64_t fb_xpcom_bswap64_if_le(
    uint64_t val,
    uint8_t is_le);

uint64_t fb_xpcom_variant_array_elem_size(
    uint16_t vtype,
    uint64_t ptr_size);

int32_t fb_xpcom_variant_is_pod_array(
    uint16_t vtype);

int32_t fb_xpcom_variant_num_class(
    uint16_t vtype);

int32_t fb_xpcom_linebreak_is_simple_copy(
    uint64_t src_len,
    uint64_t dst_len);

int32_t fb_xpcom_linebreak_new_len(
    int32_t in_len,
    int32_t num_breaks,
    int32_t src_len,
    int32_t dst_len);

int32_t fb_xpcom_binstream_check_count(
    uint32_t actual,
    uint32_t expected);

int32_t fb_xpcom_multiplex_valid_index(
    uint32_t index,
    uint64_t length);

int32_t fb_xpcom_props_is_multiline_char(
    uint16_t ch);

uint16_t fb_xpcom_props_hex_step(
    uint16_t cur,
    int32_t digit);
/* Wave 10: dom/svg/{SVGAnimatedOrient,SVGAnimatedViewBox,SVGContentUtils,SVGPathSegUtils},
 *          dom/canvas/CanvasRenderingContext2D */
uint16_t fb_dom_svg_angle_unit_type_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_svg_angle_is_valid_unit(
    uint16_t unit);

float fb_dom_svg_angle_deg_per_unit(
    uint16_t unit);

int32_t fb_dom_svg_viewbox_is_none_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

double fb_dom_svg_norm_hypot(
    double width,
    double height);

double fb_dom_svg_axis_length(
    double width,
    double height,
    uint32_t axis);

float fb_dom_svg_angle_bisect(
    float a1,
    float a2);

double fb_dom_svg_calc_dist_f32(
    float x1,
    float y1,
    float x2,
    float y2);

double fb_dom_svg_quad_bezier_length(
    float x0,
    float y0,
    float x1,
    float y1,
    float x2,
    float y2);

double fb_dom_svg_cubic_bezier_length(
    float x0,
    float y0,
    float x1,
    float y1,
    float x2,
    float y2,
    float x3,
    float y3);

int32_t fb_dom_canvas_validate_rect(
    double x,
    double y,
    double w,
    double h,
    uint32_t zero_ok,
    double *out_xywh);

float fb_dom_canvas_quantize_font_size(
    float size);
/* ---------- GARGO Media Wave 10: exthandler / docshell / extensions / places ---------- */

int32_t fb_media_ext_is_non_decodable_enc(
    const uint8_t *ext_ptr,
    uint64_t ext_len,
    const uint8_t *enc_ptr,
    uint64_t enc_len);

int32_t fb_media_ext_is_desc_overwrite(
    const uint8_t *ext_ptr,
    uint64_t ext_len);

int32_t fb_media_ext_is_forbidden_primary_ext(
    const uint8_t *ext_ptr,
    uint64_t ext_len);

int32_t fb_media_ext_is_ignore_mime_ext_pair(
    const uint8_t *mime_ptr,
    uint64_t mime_len,
    const uint8_t *ext_ptr,
    uint64_t ext_len);

int32_t fb_media_ext_is_forced_mime(
    const uint8_t *mime_ptr,
    uint64_t mime_len);

int32_t fb_media_ext_is_media_mime_prefix(
    const uint8_t *mime_ptr,
    uint64_t mime_len);

int32_t fb_media_ext_is_binary_mime(
    const uint8_t *mime_ptr,
    uint64_t mime_len);

int32_t fb_media_ext_needs_download_suffix_u16(
    const uint16_t *ext_ptr,
    uint64_t ext_len);

int32_t fb_media_ext_trim_trailing_ch_u16(
    uint16_t ch);

uint32_t fb_media_ext_safe_utf16_len(
    uint32_t all_bits,
    uint32_t max_len);

uint64_t fb_media_ext_utf8_len_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_about_is_crash_path(
    const uint8_t *path_ptr,
    uint64_t path_len,
    int32_t allow_android);

int32_t fb_media_wep_is_newtab_or_home(
    const uint8_t *name_ptr,
    uint64_t name_len);

int32_t fb_media_wep_is_about_blank(
    const uint8_t *spec_ptr,
    uint64_t spec_len);

int32_t fb_media_places_is_javascript_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* GARGO Wave 11 (xpcom/io, xpcom/base, parser/htmlparser, intl/locale): */
uint32_t fb_xpcom_segbuf_grow_bytes(uint32_t seg_count, uint32_t ptr_size);
uint32_t fb_xpcom_fixedbuf_clamp_write(uint64_t length, uint64_t offset, uint32_t count);
uint32_t fb_xpcom_unichar_read_amt(uint32_t len, uint32_t pos, uint32_t count);
uint32_t fb_xpcom_scriptable_read_count(uint64_t avail, uint32_t req);
uint32_t fb_xpcom_pipe_buf_seg_count(int32_t write_seg, int32_t read_seg);
uint8_t fb_xpcom_pipe_is_below_limit(int32_t write_seg, uint32_t max_advance);
int32_t fb_xpcom_unique_max_root_len(int32_t root_len, int32_t path_headroom, int32_t leaf_headroom);
uint16_t fb_xpcom_scanner_end_filter(const uint16_t* chars);
uint8_t fb_xpcom_html_elem_is_container(uint32_t tag_id);
uint8_t fb_xpcom_html_elem_is_block(uint32_t tag_id);
uint8_t fb_xpcom_assert_behavior(const uint8_t* s, uint64_t len);
uint32_t fb_xpcom_debug_fixedbuf_len(uint32_t cur_len, uint64_t a_len, uint32_t buf_size);
int32_t fb_xpcom_os_pref_style(int32_t fmt);
uint8_t fb_xpcom_skeleton_hc_map(uint8_t is_24h, uint8_t ch);
/* ---------- GARGO Media Wave 11: docshell / url-classifier / antitracking ---------- */

int32_t fb_media_ds_is_iframe_type_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ds_is_nav_target_self_parent_top_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ds_is_target_blank_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ds_rel_token_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ds_is_webext_browsers_group_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ds_is_reftest_host(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_provider_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_is_proto_table(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_is_known_etp_category(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_media_uc_v5_threat_type_bit(
    int32_t threat_type);

uint32_t fb_media_uc_v5_clamp_cache_sec(
    int64_t sec);

int32_t fb_media_uc_header_check(
    uint32_t magic,
    uint32_t expected_magic,
    uint32_t version,
    uint32_t expected_version);

int32_t fb_media_at_is_empty_json_obj(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_at_is_inactive_status(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* Wave 11: dom/base/{nsAttrValue,Element}, dom/html/{HTMLScriptElement,
 *          HTMLTextAreaElement,nsHTMLDocument,HTMLLinkElement,HTMLInputElement},
 *          dom/events/EventStateManager */
int32_t fb_dom_attr_clamp_int_bounds(
    int32_t val,
    uint32_t flags,
    int32_t min_v,
    int32_t max_v,
    int32_t *out_val);

int32_t fb_dom_attr_clamp_int_fallback(
    int32_t val,
    uint32_t flags,
    int32_t def_v,
    int32_t max_v,
    int32_t *out_val);

int32_t fb_dom_attr_clamp_nonneg_int(
    int32_t val,
    uint32_t flags,
    int32_t def_v,
    int32_t min_v,
    int32_t max_v,
    int32_t *out_val);

int32_t fb_dom_attr_is_valid_nonneg_int(
    int32_t val,
    uint32_t flags);

int32_t fb_dom_attr_is_valid_pos_int(
    int32_t val,
    uint32_t flags);

uint32_t fb_dom_element_adjacent_pos_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_script_supports_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint32_t spec_rules_enabled);

int32_t fb_dom_textarea_clamp_rows(
    uint32_t has_int_attr,
    int32_t attr_rows,
    int32_t default_rows);

int32_t fb_dom_textarea_is_too_long(
    int32_t max_len,
    int32_t text_len);

int32_t fb_dom_textarea_is_too_short(
    int32_t min_len,
    int32_t text_len);

uint32_t fb_dom_html_doc_mime_kind_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_link_is_css_mime_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_input_accept_filter_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_esm_round_down(
    double val);

int32_t fb_dom_esm_outside_drag_threshold(
    int32_t dx,
    int32_t dy,
    int32_t thresh_x,
    int32_t thresh_y);

/* ---------- GARGO Media Wave 12: sessionstore / places / rfp / telemetry / rep ---------- */

int32_t fb_media_ss_capability_id(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ss_is_session_data_key_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ss_is_session_restore_url(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ss_is_file_type_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ss_is_autocomplete_off_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ss_is_bool_type_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ss_is_javascript_cap(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ss_is_dom_title_changed_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_journal_mode(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_root_guid_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_is_root_favicon_path(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_rfp_is_chrome_or_resource_scheme(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_tel_is_main_store(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_rep_scheme_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* GARGO Wave 12 (xpcom/base, xpcom/ds, xpcom/io): */
int32_t fb_xpcom_vmflag_index(uint8_t c0, uint8_t c1);
int32_t fb_xpcom_smaps_field_index(const uint8_t* name, uint64_t len);
uint32_t fb_xpcom_smaps_perms_bits(uint8_t r, uint8_t w, uint8_t x, uint8_t ps);
int32_t fb_xpcom_log_mb_to_bytes(int32_t megabytes);
int32_t fb_xpcom_log_rotate_bytes(int32_t megabytes, uint32_t num_files);
uint8_t fb_xpcom_log_option_id(const uint8_t* name, uint64_t len);
uint64_t fb_xpcom_atom_short_sig_u8(const uint8_t* s, uint64_t len);
uint64_t fb_xpcom_atom_short_sig_u16(const uint16_t* s, uint64_t len);
uint64_t fb_xpcom_atom_short_index(uint64_t sig, uint32_t log_sets);
uint8_t fb_xpcom_atom_next_way(uint8_t cur, uint32_t ways);
uint32_t fb_xpcom_consume_avail(uint64_t avail64, uint32_t max_count);
uint8_t fb_xpcom_checked_add_u32(uint32_t a, uint32_t b, uint32_t* out);
uint8_t fb_xpcom_mem_pct_is_low(uint64_t avail, uint64_t total, uint32_t thresh_pct, uint64_t thresh_mb);
uint8_t fb_xpcom_psi_avg_valid(uint64_t avg10, uint64_t avg60, uint64_t avg300);
/* Wave 12: dom/html/{HTMLDialogElement,HTMLTemplateElement,nsGenericHTMLElement,
 *          ImageDocument,HTMLFormSubmission,TextControlState,HTMLInputElement,
 *          HTMLMetaElement,HTMLLinkElement} */
uint32_t fb_dom_dialog_close_event_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_template_marker_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_html_is_until_found_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_html_autofill_state_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_imgdoc_event_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_mailto_subject_state_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_textctl_is_backward_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_input_is_username_or_webauthn_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_input_is_charset_name_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_input_is_step_any_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_meta_is_csp_report_only_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_link_is_image_as_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

/* ---------- GARGO Media Wave 13: bc / dsuri / mailcap / gnome / btp / places / tel ---------- */

int32_t fb_media_bc_special_target_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ds_is_image_jpeg_mime(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_os_mailcap_opt_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_os_is_needsterminal_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_gnome_is_octet_stream(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ext_is_text_plain_mime(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_btp_is_cookie_or_exc_type(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_at_is_http_or_https(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_tel_is_exceed_limit_key(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_is_www_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_table_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_is_place_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* GARGO Wave 13 (xpcom/base, xpcom/io, xpcom/ds): */
uint8_t fb_xpcom_memwatch_topic_id(const uint8_t* topic, uint64_t len);
uint32_t fb_xpcom_shutdown_phase_from_pref(int32_t pref_val);
uint8_t fb_xpcom_shutdown_in_or_beyond(uint32_t cur_phase, uint32_t target_phase);
uint64_t fb_xpcom_snappy_clamp_block(uint64_t block_size, uint64_t max_block);
uint32_t fb_xpcom_snappy_write_remaining(uint32_t block_size, uint32_t next_byte);
uint32_t fb_xpcom_snappy_chunk_to_read(uint32_t remaining, uint32_t count);
uint32_t fb_xpcom_snappy_read_amt(uint64_t uncomp, uint64_t next_byte, uint32_t count);
uint8_t fb_xpcom_snappy_can_prefetch_hdr(uint64_t avail, uint32_t read_len, uint32_t hdr_len);
uint64_t fb_xpcom_snappy_uncomp_len(uint64_t uncomp, uint64_t next_byte);
uint8_t fb_xpcom_appdir_prop_id(const uint8_t* prop, uint64_t len);
uint8_t fb_xpcom_ini_detect_bom(const uint8_t* data, uint64_t len);
uint8_t fb_xpcom_ini_line_kind(uint8_t first_byte);
int64_t fb_xpcom_usec_to_msec(int64_t usec);
uint8_t fb_xpcom_observer_has_more(int32_t idx, int32_t count);

/* Wave 13: dom/events/{PointerEvent,DataTransfer},
 *          dom/base/{DOMImplementation,nsContentUtils,Document} */
uint16_t fb_dom_pointer_type_from_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint32_t trusted);

int32_t fb_dom_dt_drop_effect_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_dt_effect_allowed_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_dt_is_cursor_default_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_dt_real_format_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_impl_doc_ns_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_cu_is_json_mime_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_cu_is_autocomplete_off_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_cu_is_about_error_name_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_doc_is_design_mode_toggle_u16(
    const uint16_t *src_ptr,
    uint64_t src_len,
    uint32_t editable);

int32_t fb_dom_doc_is_content_readonly_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_doc_is_insert_br_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

/* ---------- GARGO Media Wave 14: webrequest / ss / startup / glean / places / rfp / ext ---------- */

int32_t fb_media_ext_is_content_type_header(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ss_is_about_reader_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_startup_ends_with_app_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_glean_is_internal_thread(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_glean_is_value_key(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_glean_is_tab_process(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint64_t fb_media_places_strip_scheme_prefix_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_is_www_prefix_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_store_table_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_is_chrome_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_rfp_ends_with_left_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ext_starts_with_double_slash_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ext_is_single_slash(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_wep_is_about_blank_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);
/* GARGO Wave 14 (parser, intl/uconv, intl/locale, xpcom/base): */
uint32_t fb_xpcom_parser_mime_doctype(const uint8_t* mime, uint64_t len);
uint32_t fb_xpcom_uconv_read_avail(uint32_t data_len, uint32_t offset);
uint32_t fb_xpcom_uconv_clamp_read(uint32_t avail, uint32_t count);
uint32_t fb_xpcom_uconv_init_buf_size(int32_t buf_size, uint32_t default_size);
uint8_t fb_xpcom_uconv_is_fatal(uint16_t replacement_char);
uint8_t fb_xpcom_uconv_write_ok(uint64_t expected, uint32_t actual);
uint8_t fb_xpcom_html5_attrs_same_len(uint64_t len_a, uint64_t len_b);
uint8_t fb_xpcom_html5_buf_len_ok(uint64_t len);
uint8_t fb_xpcom_html5_is_enabled(uint32_t blocked);
uint8_t fb_xpcom_memtel_events_ready(uint64_t num_events, uint32_t threshold);
uint8_t fb_xpcom_mem_flush_due(uint64_t delta_usec, uint64_t min_usec);
uint8_t fb_xpcom_langneg_strategy_valid(int32_t strategy);
uint8_t fb_xpcom_locale_quality_pos(int32_t pos);

/* Wave 14: dom/base/Selection, dom/events/Event,
 *          dom/canvas/{CanvasUtils,CanvasRenderingContextHelper,OffscreenCanvas,CanvasRenderingContext2D},
 *          dom/svg/SVGAnimatedBoolean, dom/xhr/XMLHttpRequestMainThread */
uint32_t fb_dom_sel_alter_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_sel_direction_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_sel_granularity_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_event_is_mouse_as_pointer_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_canvas_context_type_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_canvas_is_quality_mime_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_canvas_fill_rule_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_canvas_repeat_mode_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_svg_parse_bool_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_xhr_nonhttp_hdr_kind_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_xhr_is_req_body_hdr_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_xhr_is_auth_or_referer_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* Wave 15: dom/crypto/WebCryptoTask, dom/fetch/{Request,Fetch},
 *          dom/websocket/WebSocket, dom/workers/RuntimeService,
 *          dom/svg/SVGAnimatedPathSegList */
uint32_t fb_dom_wc_hash_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_wc_hash_block_size_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_wc_aes_alg_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_wc_sig_alg_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_wc_is_valid_aes_key_bits(
    uint32_t bits);

int32_t fb_dom_wc_is_valid_sym_key_bytes(
    uint64_t len);

int32_t fb_dom_wc_is_hmac_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_fetch_is_head_or_get_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_dom_fetch_is_wildcard_mime_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_ws_scheme_kind_u8(
    const uint8_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_worker_low_mem_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint32_t fb_dom_svg_path_seg_is_move_or_arc_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_preload_as_kind(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_preload_is_compression_dict_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_preload_is_modulepreload_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_preload_is_module_type_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_is_mozilla_provider(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_moztest_simple_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_is_google_or_google4(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_is_local_update_url(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_is_localhost_prefix(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_skeleton_theme_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_is_safe_mode_version(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_is_wayland_crash_msg(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_is_x_error_detail_line(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_ends_with_bin_suffix(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* GARGO Wave 15 (xpcom/ds, xpcom/base, xpcom/io, parser/html, intl/lwbrk): */
uint8_t fb_xpcom_obs_http_on_allowed(const uint8_t* topic, uint64_t len);
int32_t fb_xpcom_log_pref_level_id(const uint8_t* val, uint64_t len);
uint32_t fb_xpcom_log_config_pref_id(const uint8_t* name, uint64_t len);
uint32_t fb_xpcom_html5_bom_first_byte(uint8_t byte, uint8_t allow_xml_utf16);
uint8_t fb_xpcom_html5_is_html_or_plain_u16(const uint16_t* ptr, uint64_t len);
uint8_t fb_xpcom_html5_is_encoding_err_msg(const uint8_t* msg, uint64_t len);
uint32_t fb_xpcom_html5_pack_line(uint32_t high, uint32_t low);
uint32_t fb_xpcom_tok_load_bytes(uint32_t count, uint32_t remainder);
uint8_t fb_xpcom_comarr_range_valid(uint32_t index, uint32_t count, uint32_t length);
uint8_t fb_xpcom_comarr_can_insert(uint32_t index, uint32_t length);
uint64_t fb_xpcom_sliced_clamp_start(uint64_t start, uint64_t max_pos);
uint64_t fb_xpcom_sliced_clamp_len(uint64_t len, uint64_t start, uint64_t max_pos);
uint8_t fb_xpcom_wordbrk_in_bounds(uint32_t pos, uint32_t len);
uint32_t fb_xpcom_seek_pos_clamp(uint32_t cur, uint32_t target, uint8_t forward);
uint32_t fb_xpcom_tee_bytes_left(uint32_t remaining, uint32_t written);
/* GARGO Wave 16 (intl/unicharutil, xpcom/base, xpcom/io, parser/html): */
uint8_t fb_xpcom_greek_is_letter_or_mark(uint8_t cat);
uint8_t fb_xpcom_greek_accent_next_state(uint8_t state);
uint8_t fb_xpcom_greek_lower_iota_diphthong(uint8_t state);
uint8_t fb_xpcom_greek_lower_upsilon_diphthong(uint8_t state);
int32_t fb_xpcom_console_log_level_to_moz(uint32_t level);
uint8_t fb_xpcom_console_topic_id(const uint8_t* topic, uint64_t len);
uint8_t fb_xpcom_console_should_evict(uint32_t cur_size, uint32_t max_size);
uint8_t fb_xpcom_cc_timer_mode(const uint8_t* env, uint64_t len);
uint32_t fb_xpcom_cc_idle_pct(double idle_sec, double dur_sec);
uint64_t fb_xpcom_gz_bytes_pending(uint64_t buf_size, uint32_t avail_out);
uint8_t fb_xpcom_gz_state_ok(uint8_t initialized, uint8_t finished, uint8_t want_init);
uint8_t fb_xpcom_uuid_is_js_safe(uint64_t val);
uint8_t fb_xpcom_uuid_is_valid_len(uint64_t len);
uint32_t fb_xpcom_ppipe_read_len(uint32_t count, uint32_t avail);
uint8_t fb_xpcom_ppipe_should_rekick(uint32_t avail, uint8_t has_cb, uint8_t closure_only);

int32_t fb_media_cc_request_type_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_bgtask_is_updating(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_bgtask_is_ephemeral(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_bgtask_is_no_output(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_addon_csp_scheme_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_addon_csp_host_is_local_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ca_action_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ca_verdict_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_addon_manifest_type_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_addon_is_content_accessible(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_proxy_default_port(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_proxy_is_wildcard_noproxy(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_wb_drag_event_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_wb_tooltip_event_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);
/* Wave 16 DOM pure-value helpers (WebCrypto, Cache, Storage, ServiceWorker) */
uint32_t fb_dom_wc_key_format_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_wc_is_kdf_alg_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_wc_is_rsa_alg_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_wc_jwk_use_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_cache_is_trusted_scheme_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_cache_is_corp_hdr_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_cache_corp_kind_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_cache_is_get_or_head_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_cache_sqlite_file_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_storage_journal_ok_u8(const uint8_t* src_ptr, uint64_t src_len, uint32_t is_wal);
int32_t fb_dom_sw_parse_bool_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_cache_is_star_u8(const uint8_t* src_ptr, uint64_t src_len);

int32_t fb_media_cc_is_feature_selection_pref(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_cc_test_list_pref_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_cc_is_test_block_name(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_amo_is_allowed_host(
    const uint8_t *src_ptr,
    uint64_t src_len,
    int32_t allow_test,
    int32_t is_thunderbird);

int32_t fb_media_unixproxy_mode_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_unixproxy_scheme_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_winproxy_is_local_override(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_winproxy_is_loopback_ip(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_profile_is_dev_edition(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ac_is_http_scheme(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_mod_signed_by_kind_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_mod_is_jitpi_dll_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_mod_is_ms_corp_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_proxy_mask_ipv6(
    uint8_t *addr_ptr,
    uint16_t mask_len);

/* GARGO Wave 17 (parser/html/nsHtml5FragmentFastPath, intl/l10n, xpcom/base/nsSystemInfo): */
uint64_t fb_xpcom_frag_presize_len(uint64_t span_len, uint64_t max_presized);
uint8_t fb_xpcom_frag_num_charref_ok(uint32_t val);
uint16_t fb_xpcom_frag_named_entity_u16(const uint16_t* ptr, uint64_t rem, uint64_t* out_len);
uint16_t fb_xpcom_frag_to_lower_u16(uint16_t ch);
uint8_t fb_xpcom_frag_is_attr_name_stop_u16(uint16_t c);
uint8_t fb_xpcom_frag_is_attr_name_end_u16(uint16_t c);
uint8_t fb_xpcom_frag_is_unquoted_val_stop_u16(uint16_t c);
uint8_t fb_xpcom_frag_is_reserved_attr_u16(const uint16_t* ptr, uint64_t len);
uint8_t fb_xpcom_frag_is_tag_end_u16(uint16_t c);
uint8_t fb_xpcom_frag_is_ws_or_gt_u16(uint16_t c);
uint8_t fb_xpcom_frag_depth_ok(uint32_t depth, uint32_t max_depth);
uint8_t fb_xpcom_l10n_is_locales_changed_topic(const uint8_t* topic, uint64_t len);
uint8_t fb_xpcom_l10n_is_pseudo_pref_u16(const uint16_t* pref, uint64_t len);
uint8_t fb_xpcom_sysinfo_is_glibcxx_prefix(const uint8_t* name, uint64_t len);
int32_t fb_xpcom_sysinfo_cmp_semver(int32_t a_maj, int32_t a_min, int32_t a_pat, int32_t b_maj, int32_t b_min, int32_t b_pat);
/* Wave 17 DOM pure-value helpers (Quota, IndexedDB, FS, SW, LS, Cred, Push) */
uint32_t fb_dom_quota_origin_scheme_kind_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_quota_is_universal_file_origin_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_quota_is_ok_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_quota_is_in_browser_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_quota_is_one_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_quota_is_app_id_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_idb_keypath_prop_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_idb_is_delete_journal_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_idb_is_chrome_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_fs_is_valid_name_u16(const uint16_t* src_ptr, uint64_t src_len, uint32_t reject_backslash);
uint32_t fb_dom_sw_is_tp_perm_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_ls_is_about_blank_key_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_cred_is_public_key_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_push_is_root_path_u8(const uint8_t* src_ptr, uint64_t src_len);

int32_t fb_media_dll_is_extended_unc_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_dll_is_dos_drive_path_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_dll_observe_topic_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_bhm_is_script_frame(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_bhm_observe_topic_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_satchel_observe_topic_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_eps_observe_topic_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_eps_pref_change_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_shistory_is_evict_topic(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_alerts_server_cap_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_geo_observe_topic_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_libproxy_is_direct_scheme(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_is_thunderbird_profile(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_is_zero_flag(
    const uint8_t *src_ptr,
    uint64_t src_len);


/* GARGO Wave 18 (parser/htmlparser, xpcom/base, xpcom/io, parser/html): */
int32_t fb_xpcom_expat_catalog_idx_u16(const uint16_t* ptr, uint64_t len);
int64_t fb_xpcom_cclog_find_match(const uint8_t* hay, uint64_t hlen, const uint8_t* needle, uint64_t nlen);
uint64_t fb_xpcom_cclog_buf_size(int64_t max_chunk, int64_t cc_size, int64_t gc_size);
uint32_t fb_xpcom_cclog_read_amt(uint64_t buf_size, int64_t total_size, int64_t offset);
uint8_t fb_xpcom_cclog_str_bounds(const uint8_t* hay, uint64_t hlen, uint64_t inner_idx, uint64_t* out_start, uint64_t* out_end);
uint32_t fb_xpcom_ccrt_oom_state_id(uint32_t state);
uint8_t fb_xpcom_ccrt_is_oom_reported(uint32_t state);
uint8_t fb_xpcom_filepref_prefix_boundary(uint64_t path_len, uint64_t prefix_len, uint16_t next_ch, uint16_t sep);
uint8_t fb_xpcom_filepref_is_unc_u16(const uint16_t* ptr, uint64_t len);
uint8_t fb_xpcom_html5_bom_match_byte(uint32_t state, uint8_t byte);
uint64_t fb_xpcom_html5_bom_replay_len(uint32_t step, uint64_t idx);
uint8_t fb_xpcom_frag_is_ascii_alnum_u16(uint16_t c);
uint8_t fb_xpcom_frag_is_ascii_digit_u16(uint16_t c);
uint8_t fb_xpcom_frag_is_ascii_alpha_u16(uint16_t c);
uint8_t fb_xpcom_frag_attrs_full(uint64_t cur_count, uint64_t max_attrs);

int32_t fb_media_uc_v2_ctrl_line_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_db_observe_topic_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_docshell_error_page_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_docshell_is_ext_plus_scheme(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_rfp_is_disabled_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_rfp_is_both_wildcard(
    const uint8_t *a_ptr,
    uint64_t a_len,
    const uint8_t *b_ptr,
    uint64_t b_len);

int32_t fb_media_xre_is_sm_arg_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_places_hash_mode_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_cc_is_trackers_name(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_remote_is_open_url(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_at_is_idle_daily(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_at_is_last_pb_exited(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_is_mozilla_pkg_prefix_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);
/* Wave 18 DOM pure-value helpers (Performance, Clients, File, Console, XHR, CookieStore, DataTransfer) */
uint32_t fb_dom_perf_timing_attr_id_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_perf_entry_type_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_client_is_about_special_url_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_client_scheme_kind_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_file_is_blob_scheme_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_console_is_empty_obj_src_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xhr_method_kind_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xhr_is_jar_scheme_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xhr_mime_kind_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xhr_is_nav_cancel_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_cookie_is_root_path_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_dt_is_url_format_u16(const uint16_t* src_ptr, uint64_t src_len);

int32_t fb_media_about_crash_spec_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_about_is_config_path(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ext_observe_topic_kind(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ext_ends_with_part_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_ext_ends_with_app_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_is_one_flag(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_is_show_selector_topic(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_xre_is_message_key(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_uc_is_pref_or_shutdown_threads(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_rep_is_quit_app_topic(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_addon_is_chrome_manifests_topic(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_addon_ends_with_slash(
    const uint8_t *src_ptr,
    uint64_t src_len);

int32_t fb_media_addon_is_empty_or_star_u16(
    const uint16_t *src_ptr,
    uint64_t src_len);

uint64_t fb_media_cc_trim_trailing_dots_len(
    const uint8_t *src_ptr,
    uint64_t src_len);

/* Wave 19 DOM pure-value helpers (XML, SMIL, Animation, XPath) */
uint32_t fb_dom_xml_doctype_kind_u16(const uint16_t* pub_ptr, uint64_t pub_len, const uint16_t* name_ptr, uint64_t name_len);
uint32_t fb_dom_xml_is_view_cmd_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xml_pi_target_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xml_is_css_mime_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xml_is_yes_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_smil_metric_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_smil_sync_kw_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_smil_dur_kw_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_anim_is_normal_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_anim_keyframe_prop_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_anim_is_auto_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xpath_node_type_u16(const uint16_t* src_ptr, uint64_t src_len);

/* Wave 21: pure numeric/value/bitwise media/toolkit/docshell helpers */
uint64_t fb_media_bcg_pack_id(uint64_t child_id, uint64_t id, uint64_t flags);
uint64_t fb_media_bcg_id_flags(uint64_t id);
int64_t fb_media_places_sync_change_delta(uint16_t source, uint16_t source_sync);
int32_t fb_media_places_initial_sync_status(
    uint16_t source,
    uint16_t source_sync,
    uint16_t source_restore,
    int32_t status_normal,
    int32_t status_unknown,
    int32_t status_new);
int32_t fb_media_places_compare_prtime(int64_t a, int64_t b);
int32_t fb_media_places_compare_u32(uint32_t a, uint32_t b);
int32_t fb_media_at_should_partition_access(
    int32_t access,
    int32_t part_trackers,
    int32_t part_foreign);
int32_t fb_media_at_should_partition_reason(
    uint32_t reason,
    uint32_t r_tracker,
    uint32_t r_social,
    uint32_t r_foreign);
int32_t fb_media_uc_is_allowed_on_platform(
    uint32_t threat_type,
    int32_t is_android,
    uint32_t pha,
    uint32_t malicious,
    uint32_t csd_whitelist);
int32_t fb_media_xre_normalize_child_pause(
    int32_t has_env,
    int32_t parsed_pause,
    int32_t is_win,
    int32_t is_unix);
int32_t fb_media_ds_should_update_session_history(
    uint32_t load_type,
    uint32_t cmd_reload,
    int32_t is_force_reload,
    int32_t is_subframe,
    int32_t should_update_global);
int32_t fb_media_ds_should_update_global_history(
    uint32_t load_type,
    uint32_t bypass_history,
    uint32_t error_page,
    uint32_t cmd_history);
uint16_t fb_media_rfp_viewport_size_to_angle(
    int32_t width,
    int32_t height,
    int32_t is_android);
uint32_t fb_media_rfp_collapse_max_touch_points(uint32_t max_touch_points);

/* GARGO Wave 19 (intl/hyphenation/glue, parser/htmlparser, xpcom/io, parser/html): */
uint32_t fb_xpcom_hyph_mem_kb(uint64_t total_bytes);
uint8_t fb_xpcom_hyph_is_mem_pressure_topic(const uint8_t* topic, uint64_t len);
uint8_t fb_xpcom_hyph_has_dict_ext(const uint8_t* path, uint64_t len);
uint8_t fb_xpcom_hyph_is_precompiled(const uint8_t* path, uint64_t len);
uint8_t fb_xpcom_hyph_size_ok(uint64_t avail, uint64_t max_bytes);
uint32_t fb_xpcom_hyph_utf8_lead_len(uint8_t lead);
uint32_t fb_xpcom_hyph_utf16_step(uint8_t lead);
uint8_t fb_xpcom_hyph_allow_cap(uint8_t hyph_cap, uint8_t first_letter);
uint32_t fb_xpcom_hyph_encode_utf8_len(uint32_t ch);
uint8_t fb_xpcom_hyph_is_hyphen_bit(uint8_t val);
uint8_t fb_xpcom_hyph_has_hyph_prefix(const uint8_t* s, uint64_t len);
uint8_t fb_xpcom_scanner_cap_ok(uint32_t cap, uint32_t max_cap);
uint32_t fb_xpcom_scanner_split_len(uint32_t data_len, uint32_t split_off);
int64_t fb_xpcom_stream_avail_to_i64(uint64_t avail);
uint8_t fb_xpcom_stream_is_closed_or_err(uint32_t rv, uint32_t closed_rv, uint32_t not_avail_rv, uint32_t would_block_rv);

/* Wave 20 DOM pure-value helpers (Events, IME, FrameLoader, Node, Fetch, XSLT, WebAuthn, SVG, Attr) */
uint32_t fb_dom_event_create_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_ime_is_awesomebar_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_frameloader_is_on_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_node_is_star_ns_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_fetch_is_h2_or_h3_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xslt_is_v1_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_webauthn_is_null_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_svg_motion_rotate_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_svg_is_percent_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_attr_is_transparent_u16(const uint16_t* src_ptr, uint64_t src_len);

/* Wave 22: pure numeric/value/bitwise shistory, telemetry, antitracking, dl, ww, docloader */
uint32_t fb_media_sh_calc_max_viewers(uint64_t bytes, double bias);
int32_t fb_media_sh_can_go(
    int32_t index,
    int32_t offset,
    int32_t count,
    int32_t has_history,
    int32_t require_user_interaction);
int32_t fb_media_tel_is_single_store(uint32_t store_count, uint16_t store_index);
int32_t fb_media_tel_scalar_is_single_main_store(
    uint32_t store_count,
    uint32_t store_offset,
    uint32_t max_static);
int32_t fb_media_tel_is_expired_sentinel(const uint8_t *src_ptr);
int32_t fb_media_at_partitioning_enabled_access(
    int32_t access,
    int32_t part_foreign,
    int32_t cookie_behavior,
    int32_t behavior_part_foreign);
int32_t fb_media_at_partitioning_enabled_reason(
    uint32_t reason,
    uint32_t reason_part_foreign,
    int32_t cookie_behavior,
    int32_t behavior_part_foreign);
int32_t fb_media_places_needs_tombstone(int32_t sync_status, int32_t status_normal);
int32_t fb_media_rfp_viewport_orientation_is_landscape(int32_t width, int32_t height);
int32_t fb_media_dl_flags_possibly_web(
    uint32_t flags,
    uint32_t dangerous,
    uint32_t ui_resource,
    uint32_t local_file);
int32_t fb_media_ww_should_open_popup(
    int32_t has_popup,
    int32_t popup_val,
    int32_t location,
    int32_t toolbar,
    int32_t menubar,
    int32_t resizable,
    int32_t scrollbars,
    int32_t status);
int32_t fb_media_ds_is_docloader_busy(
    int32_t children_in_onload_empty,
    int32_t has_oop_loading,
    int32_t is_flushing_layout);

/* GARGO Wave 20 (xpcom/base, intl/l10n, parser/html, intl/unicharutil/util): */
uint64_t fb_xpcom_phc_bytes_to_mb(uint64_t total_bytes);
uint8_t fb_xpcom_phc_should_enable(uint8_t enabled, uint64_t mem_mb, uint64_t min_mb);
uint64_t fb_xpcom_phc_size_bytes(uint64_t size_kb);
uint8_t fb_xpcom_phc_pref_id(const uint8_t* name, uint64_t len);
uint8_t fb_xpcom_logcli_arg_kind(const uint8_t* arg, uint64_t len);
uint64_t fb_xpcom_logcli_val_offset(const uint8_t* arg, uint64_t len);
uint8_t fb_xpcom_fluent_has_sig_digits(int32_t min_sig, int32_t max_sig);
uint8_t fb_xpcom_fluent_components_empty(uint32_t mask);
uint8_t fb_xpcom_hl_should_flush_ops(uint64_t op_len);
int32_t fb_xpcom_hl_clamp_title_len(uint32_t title_len);
uint8_t fb_xpcom_hl_is_line_break_u16(uint16_t ch);
uint8_t fb_xpcom_hl_handle_buf_full(uint32_t used, uint32_t cap);
uint8_t fb_xpcom_hl_needs_rewind(uint64_t stack_len);
uint8_t fb_xpcom_icu_is_full_parse(int32_t parsed_end, int32_t value_len);
int32_t fb_xpcom_icu_fallback_step(int32_t cur_idx);

/* Wave 23: pure numeric/value/bitwise docshell, uc, telemetry, bhm, sessionstore, places */
int32_t fb_media_ds_sandbox_implies_cookies(
    uint32_t sandbox_flags,
    uint32_t sandboxed_origin,
    uint32_t sandboxed_scripts);
int32_t fb_media_ds_has_all_flags(uint32_t current, uint32_t mask);
int32_t fb_media_ds_is_script_closable(
    int32_t top_by_content,
    int32_t has_history,
    int32_t history_count);
int32_t fb_media_uc_be_u32_lt(uint32_t a, uint32_t b);
uint64_t fb_media_uc_bitbuf_remaining_bits(
    uint64_t byte_count,
    uint64_t byte_offset,
    uint64_t bit_offset);
uint32_t fb_media_uc_reader_remaining(uint32_t data_len, uint32_t pos);
int32_t fb_media_tel_is_valid_enum_id(uint32_t id, uint32_t count);
int32_t fb_media_tel_is_valid_scalar_id(
    int32_t is_dynamic,
    uint32_t id,
    uint64_t dynamic_len,
    uint32_t static_count);
int32_t fb_media_tel_stack_u64_lt(uint64_t a, uint64_t b);
int32_t fb_media_tel_stack_u32_lt(uint32_t a, uint32_t b);
int32_t fb_media_bhm_hex4_should_disable(
    const uint8_t *src_ptr,
    uint64_t src_len,
    uint64_t modulo);
int32_t fb_media_bhm_pc_lt(uint64_t a, uint64_t b);
int32_t fb_media_bhm_pc_eq(uint64_t a, uint64_t b);
int32_t fb_media_ss_scroll_has_data(int32_t scroll_x, int32_t scroll_y);
int32_t fb_media_ss_scroll_is_empty(int32_t has_data, int32_t children_empty);
int32_t fb_media_places_is_containers_query(
    uint16_t result_type,
    uint16_t r_date,
    uint16_t r_date_site,
    uint16_t r_tags_root,
    uint16_t r_site,
    uint16_t r_roots,
    uint16_t r_left_pane);
/* Wave 21 DOM pure-value helpers (DOMWindowUtils, GlobalWindowCommands, EventSource, ScreenOrientation, JSEnv) */
uint32_t fb_dom_winutils_viewport_fit_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_winutils_gesture_msg_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_winutils_pseudo_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_winutils_omta_prop_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_gwc_cmd_kind_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_sse_field_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_sse_parse_retry_u16(const uint16_t* src_ptr, uint64_t src_len, uint32_t min_ms, uint32_t max_ms, uint32_t* out_ms);
uint32_t fb_dom_screen_is_pagehide_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_jsenv_mem_pressure_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
int32_t fb_dom_mathml_named_space_i32(const uint16_t* src_ptr, uint64_t src_len, uint32_t allow_negative);
uint32_t fb_dom_mathml_dir_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_mathml_displaystyle_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_mathml_is_normal_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xul_menubar_event_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xul_sort_hint_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xul_sort_dir_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xul_popup_event_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xul_script_attr_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_script_type_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_script_is_ignored_type_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_script_for_is_window_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_script_event_is_onload_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_sw_is_lifecycle_event_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_onnx_is_parallel_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_onnx_opt_level_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_ppm_is_shutdown_topic_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_ppm_hint_topic_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_proto_pi_target_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_nodata_is_standard_scheme_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_window_target_origin_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xmlser_is_preserve_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xhtmlser_is_content_type_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_wakelock_event_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_webgpu_feature_level_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xr_allow_choice_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_focus_pref_kind_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_contentsink_is_css_mime_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_persist_is_xml_stylesheet_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_persist_is_stylesheet_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_browserparent_event_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_contentchild_is_disable_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_content_ns_prefix_kind_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_windestroy_topic_kind_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_payment_is_https_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_wgc_is_blank_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_idb_is_auto_locale_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_fs_is_filter_sensitive_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_fs_is_dotdot_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_nodeinfo_is_android_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_fmm_is_data_scheme_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_copy_is_text_plain_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_tip_is_on_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_specrules_is_mime_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_popup_is_allowed_events_pref_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_popover_is_close_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_doc_is_wildcard_ns_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_wt_is_avail_protocols_hdr_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_sw_is_get_method_u8(const uint8_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_xul_is_star_attr_u16(const uint16_t* src_ptr, uint64_t src_len);
uint32_t fb_dom_webgl_stencil_masks_match(uint32_t write_front, uint32_t write_back, uint32_t val_front, uint32_t val_back, int32_t ref_front, int32_t ref_back, uint32_t stencil_max);
uint32_t fb_dom_webgl_clamp_mipmap_base(uint32_t base_level, uint32_t immut_count);
uint32_t fb_dom_webgl_clamp_mipmap_max(uint32_t max_level, uint32_t base_level, uint32_t immut_count);
uint32_t fb_dom_webgl_clamp_driver_level(uint32_t level, uint32_t max_level);
float fb_dom_webgl_clamp_blur_stddev(float val);
float fb_dom_clamp_unit_f32(float val);
float fb_dom_clamp_f32(float val, float lo, float hi);
float fb_dom_clamp_finite_f32(float val);
int32_t fb_dom_clamp_i32(int32_t val, int32_t lo, int32_t hi);
int64_t fb_dom_clamp_i64(int64_t val, int64_t lo, int64_t hi);
int32_t fb_dom_add_clamp_i32_nonneg(int32_t base, int32_t delta);
uint32_t fb_dom_svg_rect_is_empty(float width, float height);
float fb_dom_svg_rect_clamp_radius(float r, float dim);
float fb_dom_svg_spot_cone_angle(float angle, uint32_t is_set);
float fb_dom_svg_geom_point_dist(float distance, float zoom, float total_len);
int32_t fb_dom_svg_turbulence_octaves(int32_t octaves, int32_t max_octaves);
uint32_t fb_dom_svg_turbulence_valid(float fx, float fy, int32_t octaves);
float fb_dom_svg_len_vmin(float w, float h);
float fb_dom_svg_len_vmax(float w, float h);
int32_t fb_dom_content_clamp_font_size(int32_t val);
double fb_dom_idle_remaining_ms(double deadline, double now);
float fb_dom_doc_vp_clamp_dim(float dim);
float fb_dom_doc_vp_clamp_scale(float scale, float min_s, float max_s);
float fb_dom_doc_vp_clamp_size(float w, float min_w, float max_w);
int32_t fb_dom_pip_clamp_extent(int32_t ext, int32_t min_ext, int32_t max_ext);
int64_t fb_dom_smil_clamp_dur(int64_t dur, int64_t min_d, int64_t max_d);
double fb_dom_meter_clamp_max(double max_v, double min_v);
double fb_dom_meter_clamp_val(double val, double min_v, double max_v);
double fb_dom_meter_position(double val, double min_v, double max_v);
uint64_t fb_dom_dt_webgl_span_bytes(int32_t width, int32_t height, uint64_t stride, int32_t bpp);
uint32_t fb_dom_dt_webgl_fits_shared_page(int32_t width, int32_t height, int32_t page_size);
int32_t fb_dom_esm_clamp_hotspot(int32_t val, int32_t img_dim);
double fb_dom_anim_overall_progress(double cur_time, double end_time);
double fb_dom_meter_clamp_high(double high, double low, double max_v);
uint32_t fb_dom_min_u32(uint32_t a, uint32_t b);
uint32_t fb_dom_max_u32(uint32_t a, uint32_t b);
int32_t fb_dom_min_i32(int32_t a, int32_t b);
int32_t fb_dom_max_i32(int32_t a, int32_t b);
uint64_t fb_dom_min_u64(uint64_t a, uint64_t b);
uint64_t fb_dom_max_u64(uint64_t a, uint64_t b);
float fb_dom_min_f32(float a, float b);
float fb_dom_max_f32(float a, float b);
double fb_dom_canvas_clip_origin(double coord, double bound_min);
double fb_dom_canvas_clip_span(double end_v, double bound_max, double start);
float fb_dom_canvas_roundrect_scale(float w, float h, float top, float right, float bottom, float left);
uint32_t fb_dom_dt_webgl_below_min_dim(int32_t w, int32_t h, int32_t min_dim);
uint32_t fb_dom_dt_webgl_exceeds_max_dim(int32_t w, int32_t h, int32_t max_dim);
uint64_t fb_dom_dt_webgl_pbo_evict_target(uint64_t max_mem, uint64_t buf_size);
int32_t fb_dom_editctx_min_dim(int32_t dim);
uint32_t fb_dom_editctx_offset_sub_ctx(uint32_t val, uint32_t ctx);
uint32_t fb_dom_idb_backoff_ms(uint32_t sleep_ms, uint32_t max_sleep_ms);
uint64_t fb_dom_idb_freelist_batch(uint64_t freelist_count);
uint32_t fb_dom_idb_clamp_delay_u32(double delta);
int32_t fb_dom_idb_worker_threads(int32_t num_cpus);
double fb_dom_idb_clamp_safe_num_key(double key);
uint32_t fb_dom_idb_copy_chunk(uint32_t max_size, uint32_t avail);
float fb_dom_svg_nonneg_f32(float v);
float fb_dom_svg_filter_clamp_kernel(float k, float max_sz);
uint32_t fb_dom_svg_list_clamp_idx(uint32_t idx, uint32_t len);
int32_t fb_dom_ceh_ensure_pos_dim(int32_t dim);
float fb_dom_ceh_max_scale_f32(float x_scale, float y_scale);
double fb_dom_anim_clamp_iter_progress(double progress);
int32_t fb_dom_workers_max_per_domain(int32_t val);
uint32_t fb_dom_workers_hw_concurrency(uint32_t unclamped, uint32_t max_val);
double fb_dom_ccgc_pct_half_done(double running_ms, double max_icc_ms);
double fb_dom_ccgc_pct_blocked(double blocked_ms, double max_lock_ms);
double fb_dom_ccgc_budget_max3(double delay_ms, double later_ms, double base_ms);
double fb_dom_ccgc_clamp_budget(double rem_ms, double min_ms);
int64_t fb_dom_quota_nonneg_i64(int64_t usage);
uint32_t fb_dom_quota_batch_end(uint32_t batch_start, uint32_t batch_size, uint32_t total);
int64_t fb_dom_quota_group_limit(int64_t limit_bytes);
uint32_t fb_dom_enc_read_chunk(uint32_t count, uint32_t block_len, uint32_t offset);
uint32_t fb_dom_enc_write_chunk(uint32_t count, uint32_t max_len, uint32_t offset);
uint64_t fb_dom_enc_new_logical_pos(uint64_t offset, uint64_t written, uint64_t cur_pos);
uint64_t fb_dom_enc_new_logical_size(uint64_t cur_size, uint64_t pos);
uint32_t fb_dom_fetch_prefix_consume(uint32_t prefix_bytes, uint32_t cur_len, uint32_t count);
int32_t fb_dom_headers_min_idx(int32_t first_idx, int32_t idx);
uint32_t fb_dom_xhr_init_capacity(uint32_t count, uint32_t min_size);
uint32_t fb_dom_storage_site_quota_bytes(uint32_t default_kb, uint32_t site_kb);
uint32_t fb_dom_sw_cap_repeats(uint32_t repeats);
float fb_dom_svg_path_threshold(float vx, float vy);
uint32_t fb_dom_svg_path_axis_active(float vx, float vy);
uint64_t fb_dom_dt_webgl_sub_pbo_mem(uint64_t used, uint64_t buf_size);
int32_t fb_dom_dt_webgl_max_surface_dim(int32_t pref_max, int32_t tex_max);
uint32_t fb_dom_dt_webgl_dim_exceeds(int32_t w, int32_t h, int32_t max_size);
uint32_t fb_dom_svg_rect_nonneg_radii_nonzero(float rx, float ry);
int64_t fb_dom_idb_max_store_id(int64_t last_id, int64_t cur_id);
int64_t fb_dom_idb_max_index_id(int64_t last_id, int64_t cur_id);
uint32_t fb_dom_idb_seg_read_count(uint32_t remaining, uint32_t requested);
uint32_t fb_dom_ceh_clamp_xp_end(uint32_t content_end, uint32_t xp_end);
uint32_t fb_dom_ceh_clamp_end_offset(uint32_t frame_end, uint32_t end_off);
uint32_t fb_dom_ceh_max_end_offset(uint32_t k_end, uint32_t offset);
uint32_t fb_dom_editctx_range_start(uint32_t a, uint32_t b);
uint32_t fb_dom_editctx_range_end(uint32_t a, uint32_t b);
uint32_t fb_dom_dt_webgl_rect_oversize(int32_t src_w, int32_t src_h, int32_t limit);
float fb_dom_svg_clamp_min_bbox(float cur, float candidate);
float fb_dom_svg_clamp_max_bbox(float cur, float candidate);
uint32_t fb_dom_html_input_max_digits(uint32_t a, uint32_t b);
double fb_dom_anim_hold_after(double prev_cur, double effect_end);
double fb_dom_anim_hold_before(double prev_cur);
uint32_t fb_dom_clist_should_populate(uint32_t idx, uint32_t count, uint32_t is_up_to_date);
uint32_t fb_dom_clist_prefetch(uint32_t idx, uint32_t count);
uint32_t fb_dom_clist_populate_end(uint32_t idx, uint32_t prefetch);
double fb_dom_io_next_update(double next_t, double last_t, double delay);
double fb_dom_io_ratio(double inter_area, double target_area, uint32_t is_intersecting);
uint32_t fb_dom_io_should_use_ratio(double target_area);
int8_t fb_dom_range_max_linebreak(int8_t cur, int8_t count);
int32_t fb_dom_wheel_max_scroll_amt(int32_t w, int32_t h);
double fb_dom_progress_clamp_val(double val, double max_v);
double fb_dom_html_progress_max(double val, uint32_t is_valid);
int32_t fb_dom_imgbmp_dest_offset(int32_t portion, int32_t origin);
uint32_t fb_dom_webgl_has_attempt_size(int32_t w, int32_t h);
int32_t fb_dom_webgl_attempt_dim(int32_t dim);
double fb_dom_svg_vp_nonneg_f64(double dim);
uint32_t fb_dom_webauthn_adjust_timeout(uint32_t timeout_ms, uint32_t was_passed);
uint64_t fb_dom_streams_max_bytes_copy(uint64_t queue_total, uint64_t byte_len, uint64_t bytes_filled);
uint64_t fb_dom_streams_max_bytes_filled(uint64_t bytes_filled, uint64_t max_bytes_to_copy);
uint64_t fb_dom_streams_pull_size(uint64_t available, uint64_t desired);
uint64_t fb_dom_streams_capped_pull_size(uint64_t available, uint64_t desired);
double fb_dom_perf_event_min_dur(double threshold, double min_dur, double default_dur, uint32_t was_passed);
double fb_dom_perf_worker_start_or_max(double worker, double dmax);
double fb_dom_perf_res_start_time(double async_open, double redirect, double worker);
uint64_t fb_dom_dt_webgl_sub_tex_mem(uint64_t max_bytes, uint64_t margin);
uint32_t fb_dom_dt_webgl_should_prune(uint64_t used_mem, uint64_t max_bytes, uint64_t num_handles, uint64_t max_items);
float fb_dom_dt_webgl_grad_min_dist(float dist0, float dist_x, float dist_y);
float fb_dom_dt_webgl_grad_max_dist(float dist0, float dist_x, float dist_y, float len);
uint32_t fb_dom_dt_webgl_grad_sublen_small(float sub_len, float area);
uint32_t fb_dom_ceh_start_xp_offset(uint32_t content_off, uint32_t xp_start);
uint32_t fb_dom_ceh_rect_count(uint32_t end_off, uint32_t offset);
uint32_t fb_dom_ceh_advance_step(uint32_t remaining);
uint32_t fb_dom_ceh_clamp_range_end(uint32_t end_val, uint32_t is_valid, uint32_t max_end);
int32_t fb_dom_event_min_hidden_level(int32_t max_hidden, int32_t cur_hidden);
float fb_dom_svg_calc_nonneg_f32(float val);
uint32_t fb_dom_svg_rect_both_zero_nonneg(float rx, float ry);
uint32_t fb_dom_webgl_mip_next_dim(uint32_t dim);
uint32_t fb_dom_webgl_mip_is_base_3d(uint32_t w, uint32_t h, uint32_t d);
uint32_t fb_dom_webgl_mip_is_base_2d(uint32_t w, uint32_t h);
uint32_t fb_dom_webgl_mip_largest_dim(uint32_t w, uint32_t h, uint32_t d, uint32_t is_3d);
uint32_t fb_dom_webgl_mip_num_levels(uint32_t largest_dim);
uint32_t fb_dom_webgl_mip_is_dim_defined(uint32_t w, uint32_t h);
uint32_t fb_dom_webgl_clamp_level_hi(uint32_t lvl, uint32_t max_lvl);
uint32_t fb_dom_blob_skip_past_len(uint64_t skip_start, uint64_t len);
uint64_t fb_dom_blob_slice_upper(uint64_t avail, uint64_t length);
uint64_t fb_dom_blob_rem_after_part(uint64_t length, uint64_t part_len);
uint32_t fb_dom_mblob_init_buf_len(uint32_t cur_len);
uint32_t fb_dom_mblob_needs_grow(uint32_t cur_len, uint32_t needed);
uint64_t fb_dom_dbschema_batch_len(uint64_t max_per_stmt, uint64_t remaining);
uint64_t fb_dom_dbschema_next_pos(uint64_t pos, uint64_t curr_len);
int32_t fb_dom_cdb_align_len_u16(int32_t len, uint32_t ptr_low32, uint32_t align_mask);
uint32_t fb_dom_cdb_is_non_8bit(uint16_t ch);
uint32_t fb_dom_sel_rel_start(uint32_t start_off, uint32_t content_off);
uint32_t fb_dom_sel_rel_end(uint32_t content_len, uint32_t end_off, uint32_t content_off);
uint32_t fb_dom_sel_range_overlaps(uint32_t start_off, uint32_t end_off, uint32_t content_off, uint32_t content_len);
uint32_t fb_dom_sel_range_starts_in(uint32_t start_off, uint32_t content_off, uint32_t content_len);
uint32_t fb_dom_sel_range_ends_in(uint32_t end_off, uint32_t content_off);
uint8_t fb_dom_sel_min_bidi_level(uint8_t level_before, uint8_t level_after);
uint32_t fb_dom_esm_common_parent_steps(uint32_t pos1, uint32_t pos2);
uint32_t fb_dom_esm_nonneg_page_dim(int32_t dim);
int32_t fb_dom_esm_clamp_wheel_page(int32_t scroll_amt, int32_t page_size);
int64_t fb_dom_quota_max_mtime(int64_t cur_max, int64_t candidate);
uint32_t fb_dom_quota_min_100ms(uint32_t val);
float fb_dom_ceh_font_scale_f32(float x_scale, float y_scale);
uint32_t fb_dom_textcomp_is_ctrl_char(uint32_t ch);
uint32_t fb_dom_textcomp_is_non_tab_ctrl(uint32_t ch);
uint32_t fb_dom_ua_has_user_input(int32_t depth);
uint32_t fb_dom_chrome_devtools_open(uint32_t count);
double fb_dom_chrome_ms_from_usec(int64_t now_usec);
uint32_t fb_dom_webgl_is_float_cache_eq(float cached, float actual);
uint32_t fb_dom_mblob_next_pow2_cap(uint32_t cur_len, uint32_t need_len);
uint32_t fb_dom_attr_ceil_log2_u32(uint32_t v);
uint32_t fb_dom_attr_pow2_shift_valid(uint32_t shift);
uint32_t fb_dom_attr_pow2_cap(uint32_t shift);
uint32_t fb_dom_io_ceil_delay_ms(double delay_ms);
uint32_t fb_dom_esm_ceil_typing_ms(double elapsed_ms);
uint32_t fb_dom_esm_typing_valid(uint32_t key_presses);
uint64_t fb_dom_doc_max_auto_grants(uint64_t unique_domains, int32_t pref_max);
uint32_t fb_dom_doc_grants_allowed(uint64_t existing, uint64_t max_grants);
uint32_t fb_dom_sel_within_1px(int32_t a, int32_t b, int32_t one_px);
int32_t fb_dom_sel_scroll_step(int32_t one_px);
int64_t fb_dom_editctx_abs_dist_i64(int64_t a, int64_t b);
int64_t fb_dom_editctx_clamped_dist(int64_t idx, int64_t clamped);
uint32_t fb_dom_editctx_selection_closer(int64_t dist_sel, int64_t dist_clamped);
uint32_t fb_dom_webgl_floor_log2_u32(uint32_t v);
uint32_t fb_dom_webgl_mip_exceeds_max(uint32_t mip_level, uint32_t max_level);
uint32_t fb_dom_webgl_ceil_log2_u32(uint32_t v);
uint32_t fb_dom_webgl_mip_shift_dim(uint32_t base_size, uint32_t level);
uint32_t fb_dom_webgl_upload_max_2d(uint32_t sz, uint32_t level);
uint32_t fb_dom_webgl_upload_max_3d(uint32_t sz, uint32_t level);
uint32_t fb_dom_webgl_upload_max_cube(uint32_t sz, uint32_t level);
uint32_t fb_dom_webgl_level_valid(uint32_t level, uint32_t max_level);
double fb_dom_svg_arc_abs_f64(double v);
double fb_dom_svg_arc_rx_abs(double rx);
double fb_dom_svg_arc_ry_abs(double ry);
double fb_dom_svg_arc_wrap_dtheta(double dtheta);
uint32_t fb_dom_svg_arc_is_tiny(double dtheta);
int32_t fb_dom_svg_arc_num_segs(double dtheta);
double fb_dom_svg_arc_delta(double dtheta, int32_t num_segs);
float fb_dom_svg_stroke_half_scaled(float stroke_w, float scale);
uint32_t fb_dom_quota_usage_magnitude(int64_t usage);
uint32_t fb_dom_origin_usage_magnitude(int64_t usage);
double fb_dom_quota_flush_ms(double interval_ms);
/* DOM Wave 30 (502 -> 538): */
uint32_t fb_dom_smil_fn_linear_index(double scaled);
uint32_t fb_dom_smil_fn_discrete_to_index(double scaled);
uint32_t fb_dom_smil_fn_discrete_index(double scaled);
double fb_dom_smil_fn_clamp_interval_dist(double dist);
uint32_t fb_dom_smil_fn_is_zero_index(uint32_t index);
double fb_dom_smil_int_distance(int64_t from_val, int64_t to_val);
double fb_dom_smil_float_distance(double from_val, double to_val);
uint32_t fb_dom_svg_path_is_finite_len(float len);
float fb_dom_svg_path_arc_rx_abs(float rx);
float fb_dom_svg_path_arc_ry_abs(float ry);
double fb_dom_svg_len_smil_distance(double from_px, double to_px);
uint32_t fb_dom_svg_len_smil_is_finite(double dist);
double fb_dom_svg_orient_distance(double from_deg, double to_deg);
double fb_dom_svg_motion_path_dist(double from_d, double to_d);
double fb_dom_paint_timing_coarsen_ms(double time_ms, double step_ms);
int32_t fb_dom_timeout_clamp_nonneg(int32_t interval);
int32_t fb_dom_timeout_clamp_max(int32_t interval, uint32_t max_ms);
uint32_t fb_dom_timeout_min_budget_ms(uint32_t pref_ms);
uint32_t fb_dom_webgl_clamp_msaa_samples(uint32_t samples, uint32_t max_samples);
int32_t fb_dom_webgl_clamp_viewport_w(int32_t w, uint32_t max_dim);
int32_t fb_dom_webgl_clamp_viewport_h(int32_t h, uint32_t max_dim);
uint32_t fb_dom_webgl_clamp_tex_units(uint32_t raw, uint32_t cap);
uint32_t fb_dom_webgl_min_viewport_dim(uint32_t d0, uint32_t d1);
uint32_t fb_dom_webgl_clamp_draw_buffers(uint32_t raw, uint32_t cap);
float fb_dom_vt_max_scale(float sx, float sy);
int32_t fb_dom_vt_max_viewport_dim(int32_t w, int32_t h);
int32_t fb_dom_vt_clamp_margin(int32_t margin, int32_t max_size, int32_t max_vp);
uint32_t fb_dom_wt_clamp_in_dgrams(uint32_t val);
uint32_t fb_dom_wt_clamp_out_dgrams(uint32_t val);
float fb_dom_webgpu_ext_inv_w(int32_t w);
float fb_dom_webgpu_ext_inv_h(int32_t h);
uint64_t fb_dom_worker_clamp_url_len(uint64_t len);
uint64_t fb_dom_worker_clamp_name_len(uint64_t len);
uint32_t fb_dom_tcp_clamp_offset(uint32_t len, uint32_t byte_offset);
uint32_t fb_dom_tcp_clamp_count(uint32_t len, uint32_t byte_offset, uint32_t req_len);
uint32_t fb_dom_tcp_has_remaining(uint32_t len, uint32_t byte_offset);
/* DOM Wave 31 (538 -> 571): */
uint32_t fb_dom_cssanim_offset_lt(double lhs, double rhs);
uint32_t fb_dom_cssanim_offset_is_nan(double v);
uint32_t fb_dom_cssanim_offset_valid(double v);
uint64_t fb_dom_idb_key_skip_num_bytes(uint64_t rem);
uint64_t fb_dom_idb_key_copy_num_bytes(uint64_t rem);
uint32_t fb_dom_idb_key_is_nan_num(double v);
uint32_t fb_dom_idb_key_is_nan_date(double ms);
float fb_dom_xr_max_scale(float native_scale);
float fb_dom_xr_clamp_scale(float req, float min_scale, float max_scale);
int32_t fb_dom_xr_scaled_dim(int32_t eye_dim, float scale);
uint64_t fb_dom_webgl_prog_min_instances(uint64_t cur, uint64_t avail);
uint64_t fb_dom_webgl_prog_min_verts(uint64_t cur, uint64_t avail);
uint32_t fb_dom_webgl_prog_clamp_tf_attribs(uint32_t max_attribs, uint32_t cap);
uint32_t fb_dom_svg_matrix_skewx_valid(double ta);
uint32_t fb_dom_svg_matrix_skewy_valid(double ta);
uint32_t fb_dom_svg_lenlist_is_finite(float dist);
uint64_t fb_dom_svg_lenlist_max_len(uint64_t start_len, uint64_t end_len);
uint32_t fb_dom_svg_lenlist_use_end_units(double unit_dist);
uint32_t fb_dom_svg_xform_skewx_valid(double ta);
uint32_t fb_dom_svg_xform_skewy_valid(double ta);
int64_t fb_dom_smil_ctrl_max_sample_time(int64_t cur_time, int64_t new_time);
int64_t fb_dom_smil_ctrl_max_milestone_time(int64_t milestone_t, int64_t sample_t);
uint64_t fb_dom_worker_scope_clamp_url_len(uint64_t len);
uint64_t fb_dom_webgpu_queue_min_write_size(uint64_t checked_sz, uint64_t approx_sz);
uint64_t fb_dom_webgpu_adapter_max_limit(uint64_t req, uint64_t def_val);
uint64_t fb_dom_webgpu_adapter_min_limit(uint64_t req, uint64_t def_val);
uint32_t fb_dom_persist_read_chunk(uint32_t buf_sz, uint32_t rem);
uint32_t fb_dom_persist_has_remaining(uint32_t rem);
int32_t fb_dom_xpath_nodeset_init_len(int32_t old_len, int32_t min_sz);
uint32_t fb_dom_xpath_nodeset_needs_grow(int32_t cur_len, int32_t ensure_sz);
int32_t fb_dom_xpath_walker_last_idx(int32_t total, int32_t other_total);
int32_t fb_dom_xpath_walker_idx_from_end(int32_t total, int32_t i);
int32_t fb_dom_xpath_walker_other_idx_from_end(int32_t other_total, int32_t i);
/* DOM Milestone Wave 32 (571 -> 603): */
uint32_t fb_dom_xpath_substr_start_invalid(double start, uint64_t src_len);
double fb_dom_xpath_substr_start_idx(double start);
uint32_t fb_dom_xpath_substr_end_invalid(double end);
double fb_dom_xpath_round_f64(double dbl);
double fb_dom_xpath_floor_f64(double dbl);
uint32_t fb_dom_xpath_num_to_bool(double val);
int32_t fb_dom_xslt_cmp_d1_nan(double d2, int32_t asc);
uint32_t fb_dom_xslt_cmp_is_nan(double v);
int32_t fb_dom_xslt_cmp_vals(double d1, double d2, int32_t asc);
uint32_t fb_dom_xslt_prio_is_nan(double p);
uint32_t fb_dom_exslt_val_is_nan(double v);
uint32_t fb_dom_exslt_node_val_is_nan(double v);
uint32_t fb_dom_xslt_num_invalid(double v);
int32_t fb_dom_xslt_num_round_i32(double v);
uint32_t fb_dom_xslt_attr_num_invalid(double num, uint32_t required, uint32_t is_fcp);
uint32_t fb_dom_xslt_fmt_is_nan(double v);
uint32_t fb_dom_persist_child_chunk(uint32_t max_write, uint32_t count);
uint32_t fb_dom_persist_child_has_more(uint32_t count);
uint32_t fb_dom_svg_ptlist_is_finite(double dist);
float fb_dom_svg_path_clamp_dist(float dist, float total_len);
uint32_t fb_dom_svg_numlist_is_finite(double dist);
uint32_t fb_dom_svg_strlist_clamp_idx(uint32_t idx, uint32_t len);
uint32_t fb_dom_stream_hwm_invalid(double hwm);
int32_t fb_dom_ptser_end_offset(int32_t end_off, int32_t frag_len);
int32_t fb_dom_ptser_span_len(int32_t start_off, int32_t end_off);
uint32_t fb_dom_ptser_has_len(int32_t len);
uint32_t fb_dom_wgp_max_origins(uint32_t cur_max, uint32_t count);
uint32_t fb_dom_cp_max_selectable(uint32_t arr_len, uint32_t max_cp);
uint32_t fb_dom_cp_has_selectable(uint32_t i, uint32_t max_sel);
uint64_t fb_dom_webgl_clamp_priv_var(uint64_t cap, uint64_t cur);
uint64_t fb_dom_webgl_clamp_total_priv_var(uint64_t cap, uint64_t cur);
uint32_t fb_dom_webgl_priv_var_override_ok(int32_t bytes);
/* DOM Wave 33 (603 -> 641): */
uint64_t fb_dom_rlis_slice_len(uint64_t max_len, uint64_t req_len);
uint32_t fb_dom_rlis_is_empty_slice(uint64_t len);
uint32_t fb_dom_freader_read_chunk(uint64_t rem, uint64_t buf_sz);
uint32_t fb_dom_freader_has_more(uint64_t rem);
uint64_t fb_dom_tenc_dst_chunk(uint64_t inter_sz, uint64_t rem_dst);
uint32_t fb_dom_tenc_has_src(uint64_t read_pos, uint64_t src_len);
uint64_t fb_dom_webgl_tf_min_vert_cap(uint64_t cur, uint64_t vert_cap);
uint64_t fb_dom_webgl_tf_vert_cap(uint64_t byte_cnt, uint64_t comps_per_vert);
int64_t fb_dom_webgl2_clamp_ubo_size(int64_t val, int64_t cap);
int32_t fb_dom_winmem_clamp_elapsed(int32_t elapsed_s, int32_t interval_s);
int32_t fb_dom_winmem_remaining_s(int32_t elapsed_s, int32_t interval_s);
int32_t fb_dom_winmem_delay_ms(int32_t elapsed_s, int32_t interval_s, int32_t msec_per_s);
int64_t fb_dom_syncload_default_chunk(int64_t len, uint32_t failed);
int64_t fb_dom_syncload_clamp_chunk(int64_t chunk, int64_t cap);
uint32_t fb_dom_syncload_chunk_valid(int64_t len);
uint32_t fb_dom_dragdrop_is_single_node(uint32_t anchor, uint32_t focus);
uint32_t fb_dom_dragdrop_child_offset(uint32_t anchor, uint32_t focus);
uint32_t fb_dom_ris_has_auto_width(int32_t auto_w);
int32_t fb_dom_ris_clamp_width(int32_t eff_w);
uint32_t fb_dom_dommatrix_is_finite(double d);
uint32_t fb_dom_timing_invalid_iters(double iters);
uint32_t fb_dom_timing_is_zero_iters(double iters);
uint32_t fb_dom_kfeffect_offset_is_nan(double offset);
uint32_t fb_dom_los_max_level(uint32_t cur, uint32_t target);
uint32_t fb_dom_los_needs_upgrade(uint32_t cur, uint32_t target);
uint32_t fb_dom_serial_parent_pipe_cap(uint32_t req, uint32_t min_sz);
uint32_t fb_dom_serial_parent_buf_sz(uint32_t cap, uint32_t min_sz);
uint32_t fb_dom_serial_port_pipe_cap(uint32_t buf_sz, uint32_t min_sz);
uint32_t fb_dom_xpath_div_by_zero(double right_dbl);
uint32_t fb_dom_xpath_div_zero_is_nan(double left_dbl);
uint32_t fb_dom_xpath_mod_by_zero(double right_dbl);
double fb_dom_xpath_div_result(double left_dbl, double right_dbl);
int64_t fb_dom_report_clamp_age_ms(int64_t age_ms, int64_t min_age_ms);
uint64_t fb_dom_l10n_max_req_id(uint64_t cur_id, uint64_t req_id);
double fb_dom_geo_clamp_herror(double herror);
uint32_t fb_dom_geo_verror_valid(double verror, double alt);
uint32_t fb_dom_geo_heading_valid(double heading, double speed);
uint64_t fb_dom_fs_clamp_cursor(uint64_t offset, uint64_t size);
/* DOM Wave 34 (641 -> 680): */
uint32_t fb_dom_dtw_exceeds_max_tex(int32_t w, int32_t h, uint64_t max_tex);
uint64_t fb_dom_dtw_path_vbuf_cap(uint64_t cap, uint64_t rect_bytes);
int32_t fb_dom_dtw_shared_page_size(uint64_t pref_sz, uint64_t max_tex);
uint32_t fb_dom_dtw_blur_is_tiny(int32_t w, int32_t h);
uint32_t fb_dom_dtw_blur_needs_round(int32_t w, int32_t h, int32_t thresh);
uint32_t fb_dom_dtw_stroke_style_invalid(float width, float miter_limit);
int64_t fb_dom_doc_clamp_not_before(int64_t min_val, int64_t not_before);
int64_t fb_dom_doc_clamp_not_after(int64_t max_val, int64_t not_after);
float fb_dom_doc_clamp_scale(float scale, float min_scale, float max_scale);
float fb_dom_doc_max_scale_float(float min_f, float max_f);
float fb_dom_doc_extend_zoom(float scale_f, float max_scale_f);
float fb_dom_doc_max_css_dim(float cur, float disp);
uint32_t fb_dom_editctx_clamp_end(uint32_t end_pos, uint32_t text_len);
uint32_t fb_dom_editctx_clamp_start(uint32_t start_pos, uint32_t text_len);
uint32_t fb_dom_editctx_clamp_evt_offset(uint32_t off, uint32_t text_len);
uint32_t fb_dom_editctx_clamp_evt_end(uint32_t off, uint32_t len, uint32_t text_len);
uint32_t fb_dom_editctx_clamp_ctx_end(uint32_t pos, uint32_t k_ctx, uint32_t text_len);
uint32_t fb_dom_c2d_arcto_finite(double radius);
uint32_t fb_dom_c2d_rect_finite(double x, double y, double w, double h);
uint32_t fb_dom_c2d_roundrect_args_finite(double x, double y, double w, double h);
uint32_t fb_dom_c2d_roundrect_pt_finite(double x, double y);
uint32_t fb_dom_c2d_roundrect_r_finite(double r);
uint32_t fb_dom_c2d_max_width_empty(double max_w);
uint32_t fb_dom_ceh_clamp_ec_start(uint32_t text_len, uint32_t start_pos);
uint32_t fb_dom_ceh_clamp_ec_end(uint32_t end_pos, uint32_t text_len);
uint32_t fb_dom_ceh_clamp_text_offset(uint32_t data_len, uint32_t offset);
uint32_t fb_dom_input_ms_is_nan(double ms);
uint32_t fb_dom_input_year_month_nan(double year, double month);
uint32_t fb_dom_input_val_is_inf(double val);
float fb_dom_svg_seg_hline_len(float to_x, float pos_x);
float fb_dom_svg_seg_vline_len(float to_y, float pos_y);
uint64_t fb_dom_cutils_shorter_depth(uint64_t d1, uint64_t d2);
int32_t fb_dom_cutils_avail_width(int32_t pref_max, int32_t screen_w, int32_t chrome_w);
int32_t fb_dom_cutils_avail_height(int32_t pref_max, int32_t screen_h, int32_t chrome_h, int32_t deco);
uint32_t fb_dom_cutils_ellipsis_len(uint32_t tmp_len, uint32_t buf_cap);
uint64_t fb_dom_cutils_trunc_url_len(uint64_t max_len, uint64_t spec_len);
uint32_t fb_dom_cutils_is_empty_buf(uint16_t ch);
float fb_dom_svg_rect_clamp_rx(float rx, float width);
float fb_dom_svg_rect_clamp_ry(float ry, float height);
/* DOM Milestone Wave 35 (680 -> 720): */
uint32_t fb_dom_dtinput_ymd_nan(double y, double m, double d);
double fb_dom_dtinput_floor_ms(double v);
uint32_t fb_dom_dtinput_val_finite(double v);
uint32_t fb_dom_dtinput_ymdd_nan(double y, double m, double d, double diy);
int32_t fb_dom_pip_round_width(double w);
int32_t fb_dom_pip_round_height(double h);
int32_t fb_dom_pip_clamp_pos_x(int32_t screen_x, int32_t screen_xmost, int32_t width);
int32_t fb_dom_pip_clamp_pos_y(int32_t screen_y, int32_t screen_ymost, int32_t height);
uint32_t fb_dom_dwu_pixels_differ(uint32_t p1, uint32_t p2);
uint32_t fb_dom_dwu_max_chan_diff(int32_t a, int32_t b, uint32_t dc);
uint32_t fb_dom_perf_ceil_paint_delay_ms(double delay_ms);
uint64_t fb_dom_perf_max_key_dur(uint64_t cur, uint64_t dur);
uint64_t fb_dom_perf_max_click_dur(uint64_t cur, uint64_t dur);
int32_t fb_dom_wheel_trusted_dx(double pixel_delta, double scale);
int32_t fb_dom_wheel_untrusted_dx(double delta);
int32_t fb_dom_wheel_trusted_dy(double pixel_delta, double scale);
int32_t fb_dom_wheel_untrusted_dy(double delta);
int32_t fb_dom_gwo_clamp_pip_w(int32_t w, int32_t max_w);
int32_t fb_dom_gwo_clamp_pip_h(int32_t h, int32_t max_h);
int32_t fb_dom_gwo_clamp_pip_w2(int32_t w, int32_t max_w);
int32_t fb_dom_gwo_clamp_pip_h2(int32_t h, int32_t max_h);
uint32_t fb_dom_svglen_val_finite(float v);
uint32_t fb_dom_svglen_new_val_finite(float v);
uint32_t fb_dom_svglen_spec_val_finite(float v);
double fb_dom_smil_fn_clamp_tmp_dist(double dist);
uint32_t fb_dom_smil_fn_fudge_floor_diff(double scaled, double fudge, double mult);
double fb_dom_smil_fn_add_fudge(double scaled, double fudge);
int64_t fb_dom_smil_te_min_active_dur(int64_t res_ms, int64_t active_dur);
int64_t fb_dom_smil_te_min_active_time(int64_t rep_ms, int64_t active_t);
uint32_t fb_dom_webgl_min_max_contexts(uint32_t pref);
uint32_t fb_dom_webgl_min_max_ctx_principal(uint32_t pref);
uint64_t fb_dom_webgl_clamp_buf_range(uint64_t buf_sz, uint64_t range_sz);
uint32_t fb_dom_dtw_clamp_vertex_bytes(uint64_t raw_bytes, uint64_t cap);
uint32_t fb_dom_dtw_is_thin_line(float sx, float sy, float line_w);
uint32_t fb_dom_inode_min_valid_idx(uint32_t cur, uint32_t idx);
uint32_t fb_dom_inode_min_valid_cnt(uint32_t cur, uint32_t cnt);
uint32_t fb_dom_inode_min_chain_len(uint32_t pos1, uint32_t pos2);
uint32_t fb_dom_kfutils_offset_is_nan(double offset);
uint64_t fb_dom_kfutils_offsets_to_fill(uint32_t is_empty, uint64_t off_len, uint64_t res_len);
uint32_t fb_dom_kfutils_has_offset_fill(uint64_t i, uint64_t to_fill);
/* DOM Wave 36 (720 -> 760): */
int64_t fb_dom_vtline_max_entry_end(int64_t cover_start, int64_t contain_start);
int64_t fb_dom_vtline_min_exit_start(int64_t cover_end, int64_t contain_end);
uint32_t fb_dom_animeff_progress_finite(double p);
double fb_dom_animeff_add_iter_start(double p, double iter_start);
uint32_t fb_dom_doc_max_flush_type(uint32_t layout_ft, uint32_t cur_ft);
float fb_dom_doc_max_isize(float cur, float next_v);
uint32_t fb_dom_c2d_text_pt_finite(double x, double y);
uint32_t fb_dom_c2d_path_rect_finite(double x, double y, double w, double h);
uint32_t fb_dom_svgvp_dims_invalid(float w, float h);
uint32_t fb_dom_svgvp_has_pos_dim(float d);
uint32_t fb_dom_svgmot_mult_finite(double m);
uint32_t fb_dom_svgmot_cur_dist_finite(double d);
uint32_t fb_dom_svgcu_dash_scale_invalid(float scale);
int32_t fb_dom_svgcu_clamp_i32_signed(int64_t v);
int64_t fb_dom_svgcu_mul_sign(int64_t sign, int64_t val);
uint32_t fb_dom_svganimlen_spec_finite(float v);
uint32_t fb_dom_svganimlen_base_finite(float v);
float fb_dom_svganimlen_px_to_units(float px, float ppu);
int32_t fb_dom_xmlser_end_offset(int32_t end_off, int32_t frag_len);
int32_t fb_dom_xmlser_span_len(int32_t start_off, int32_t end_off);
int32_t fb_dom_xmlser_data_len(int32_t end_off, int32_t data_len);
uint32_t fb_dom_xmlser_needs_slice(int32_t start_off, int32_t end_off, int32_t data_len);
uint32_t fb_dom_xmlser_has_frag(int32_t len);
uint64_t fb_dom_perf_max_inp_longest(uint64_t cur, uint64_t dur);
double fb_dom_dtinput_floor_time_val(double v);
uint32_t fb_dom_dtinput_time_finite(double v);
uint32_t fb_dom_dtinput_time_positive(double v);
uint32_t fb_dom_tcs_clamp_start(uint32_t start_pos, uint32_t text_len);
uint32_t fb_dom_tcs_clamp_end(uint32_t end_pos, uint32_t text_len);
uint32_t fb_dom_imgdoc_min_width(int32_t raw);
uint32_t fb_dom_imgdoc_min_height(int32_t raw);
double fb_dom_imgdoc_scaled_dim(double ratio, int32_t dim);
uint32_t fb_dom_editctx_clamp_bounds_start(uint32_t start_pos, uint32_t text_len);
uint32_t fb_dom_editctx_clamp_bounds_end(uint32_t end_pos, uint32_t text_len);
int32_t fb_dom_pip_max_min_w(int32_t cur, int32_t min_w);
int32_t fb_dom_pip_max_min_h(int32_t cur, int32_t min_h);
int32_t fb_dom_pip_clamp_min_size(int32_t cur, int32_t min_v);
uint32_t fb_dom_console_val_is_nan(double v);
int32_t fb_dom_console_clamp_mantissa(int32_t m);
uint32_t fb_dom_console_has_mantissa(int32_t m);
/* DOM Milestone Wave 37 (760 -> 801): */
uint32_t fb_dom_animeff_overall_finite(double p);
int64_t fb_dom_vtline_max_entry_cross(int64_t cover_start, int64_t earliest);
int64_t fb_dom_vtline_min_exit_cross(int64_t cover_end, int64_t latest);
uint32_t fb_dom_cssanim_kf_offset_nan(double offset);
uint32_t fb_dom_jsenv_min_cleanups(uint32_t cnt);
uint32_t fb_dom_jsenv_has_cleanups(uint32_t cnt);
uint32_t fb_dom_fm_min_doc_depth(uint32_t pos1, uint32_t pos2);
uint32_t fb_dom_fm_min_bc_depth(uint32_t pos1, uint32_t pos2);
uint32_t fb_dom_fm_has_parent_step(uint32_t len);
uint32_t fb_dom_dwu_clamp_rec_max(uint32_t buf_sz, uint32_t max_sz);
uint32_t fb_dom_dwu_clamp_rec_min(uint32_t buf_sz, uint32_t min_sz);
uint32_t fb_dom_dwu_clamp_rec_buf(uint32_t buf_sz, uint32_t min_sz, uint32_t max_sz);
double fb_dom_timeout_regen_denom(int32_t raw_rate);
double fb_dom_timeout_regen_rate(int32_t raw_rate);
double fb_dom_timeout_throttle_delay(int32_t max_delay, int32_t raw_rate);
uint64_t fb_dom_xulsink_copy_chars(uint64_t space_rem, uint64_t new_len);
uint32_t fb_dom_xulsink_has_copy(uint64_t n);
double fb_dom_xpath_ceil_f64(double dbl);
uint32_t fb_dom_xpath_ceil_is_neg_frac(double dbl);
uint64_t fb_dom_xmlsink_copy_chars(uint64_t space_rem, uint64_t new_len);
uint32_t fb_dom_xmlsink_has_copy(uint64_t n);
uint32_t fb_dom_wtp_age_finite(double age);
float fb_dom_svgxform_param_dist(float p0, float other0);
float fb_dom_svgxform_abs_f32(float v);
uint32_t fb_dom_svglen_conv_finite(float v);
uint32_t fb_dom_svglen_conv_invalid(float v);
uint32_t fb_dom_svggeom_path_est_valid(float est);
float fb_dom_svggeom_path_est_scaled(float path_len, float zoom);
uint32_t fb_dom_svgpathseg_val_finite(float v);
uint32_t fb_dom_svgpathseg_val_invalid(float v);
uint64_t fb_dom_rbsc_bytes_to_copy(uint64_t rem, uint64_t head_len);
uint32_t fb_dom_rbsc_has_copy_bytes(uint64_t n);
uint64_t fb_dom_rbsc_dest_start(uint64_t byte_off, uint64_t bytes_filled);
double fb_dom_smil_ks_abs_x(double cx);
uint32_t fb_dom_smil_ks_continue(double cx, double prec);
float fb_dom_gwo_round_width(float w);
float fb_dom_gwo_round_height(float h);
float fb_dom_gwo_trunc_width(float w);
float fb_dom_gwo_trunc_height(float h);
double fb_dom_xslt_fmt_abs_mul(double val, double mult);
uint32_t fb_dom_xslt_fmt_is_pos_inf(double val);
/* GARGO DOM Wave 38 (801 -> 841): */
uint32_t fb_dom_mmh3_rotl32(uint32_t x, int8_t r);
uint64_t fb_dom_mmh3_rotl64(uint64_t x, int8_t r);
uint32_t fb_dom_mmh3_fmix32(uint32_t h);
uint64_t fb_dom_mmh3_fmix64(uint64_t k);
uint32_t fb_dom_idb_compressed_byte_count(uint64_t n);
int64_t fb_dom_cache_round_up(int64_t x, int64_t y);
uint64_t fb_dom_ipc_alignment_offset(uint64_t offset, uint64_t align);
double fb_dom_rect_round_float(double val);
uint32_t fb_dom_text_dir_min_u32(uint32_t a, uint32_t b);
uint32_t fb_dom_geo_is_valid_coord(double val);
uint32_t fb_dom_txd_is_nan(double val);
uint32_t fb_dom_txd_is_inf(double val);
float fb_dom_vrd_ensure_depth_far(float near_p, float far_p, float eps);
float fb_dom_xrs_clamp_depth_nonneg(float val);
float fb_dom_xrs_ensure_depth_far(float near_p, float far_p, float eps);
uint64_t fb_dom_vrst_intensity_to_u16_16(float intensity);
uint32_t fb_dom_gp_axis_below_threshold(double val, double thresh);
uint32_t fb_dom_gp_axis_gesture_crossed(double old_val, double new_val, double thresh);
double fb_dom_gp_abs_axis(double val);
int32_t fb_dom_abort_clamp_timeout_i32(uint64_t ms);
uint32_t fb_dom_smil_time_in_i64_range(double val);
uint32_t fb_dom_esm_delta_x_preferred(double dx, double dy, double dz);
uint32_t fb_dom_esm_abs_multiplier_ge(double m, double thresh);
double fb_dom_esm_abs_f64(double val);
int32_t fb_dom_esm_max_i32(int32_t a, int32_t b);
uint32_t fb_dom_c2d_is_downscale(double dw, double sx, double sw, double dh, double sy, double sh);
uint32_t fb_dom_c2d_abs_i32_to_u32(int32_t v);
double fb_dom_c2d_abs_f64(double v);
uint32_t fb_dom_html_is_zero_or_nan(double d);
double fb_dom_meter_clamp_optimum(double optimum, double min_v, double max_v);
float fb_dom_wglfb_clamp_f32(float v, float lo, float hi);
int32_t fb_dom_wglfb_clamp_i32(int32_t v, int32_t lo, int32_t hi);
uint32_t fb_dom_wglfb_in_bounds_i32(int32_t v, int32_t lo, int32_t hi);
uint32_t fb_dom_wglfb_is_zero_sized_f32(float dx, float dy);
uint32_t fb_dom_qcer_is_not_found_avail(uint32_t msg, uint32_t e1, uint32_t e2);
uint32_t fb_dom_qcer_is_offset_avail(uint32_t msg, uint32_t e1, uint32_t e2, uint32_t e3, uint32_t e4, uint32_t e5);
uint32_t fb_dom_qcer_is_rect_avail(uint32_t msg, uint32_t e1, uint32_t e2, uint32_t e3, uint32_t e4);
uint32_t fb_dom_elm_is_default_passive_root(uint32_t msg, uint32_t e1, uint32_t e2, uint32_t e3, uint32_t e4, uint32_t e5);
uint32_t fb_dom_svggp_is_nonneg_prop(uint32_t prop, uint32_t r, uint32_t rx, uint32_t ry, uint32_t width, uint32_t height);
uint32_t fb_dom_txmo_max_u32(uint32_t a, uint32_t b);
/* GARGO DOM Wave 39 (841 -> 873): */
float fb_dom_gpr_normalize_touch(int64_t val, int64_t min_v, int64_t max_v);
int8_t fb_dom_smiltv_cmp_i64(int64_t a, int64_t b);
int64_t fb_dom_smiltv_copysign_one(double val);
uint32_t fb_dom_midi_is_realtime(uint8_t b, uint8_t mask);
uint32_t fb_dom_midi_is_command(uint8_t b, uint8_t mask);
uint32_t fb_dom_wts_is_normal_or_high(uint32_t p, uint32_t p1, uint32_t p2);
uint32_t fb_dom_qc_is_idb_prefix(uint8_t data, uint8_t expected);
uint32_t fb_dom_qc_is_cache_prefix(uint8_t data, uint8_t expected);
uint32_t fb_dom_qc_is_sdb_prefix(uint8_t data, uint8_t expected);
uint32_t fb_dom_qc_is_fs_prefix(uint8_t data, uint8_t expected);
uint32_t fb_dom_qc_is_ls_prefix(uint8_t data, uint8_t expected);
uint32_t fb_dom_qpt_is_persistent(int32_t v);
uint32_t fb_dom_qpt_is_temporary(int32_t v);
uint32_t fb_dom_qpt_is_default(int32_t v);
uint32_t fb_dom_qpt_is_private(int32_t v);
uint32_t fb_dom_qaf_is_enabled(uint32_t cats, uint32_t cat);
uint64_t fb_dom_qas_clamp_nonneg_i64_to_u64(int64_t v);
uint32_t fb_dom_qas_is_pow2_minus_1(uint32_t counter);
uint32_t fb_dom_l10n_is_overlay_ident_char(uint32_t ch);
uint32_t fb_dom_ser_is_uuid_dash_pos(uint32_t i);
uint32_t fb_dom_ser_is_lower_hex_char(uint32_t ch);
uint32_t fb_dom_txt_is_latin1_letter(uint32_t ch);
uint32_t fb_dom_blob_to_ascii_lower(uint32_t ch);
uint32_t fb_dom_svgtlp_is_ascii_alpha(uint32_t ch);
double fb_dom_svgvb_l2_dist4(double d0, double d1, double d2, double d3);
double fb_dom_smilcss_sqrt(double v);
uint32_t fb_dom_url_is_ascii_digit(uint32_t ch);
uint32_t fb_dom_keh_is_u_key(uint32_t ch);
uint32_t fb_dom_kbe_select_upper_if_lower(uint32_t ch, uint32_t lower_ch, uint32_t upper_ch);
uint32_t fb_dom_txep_is_brace(uint32_t ch);
uint32_t fb_dom_wl_is_screen(uint32_t t, uint32_t screen_t);
uint32_t fb_dom_svgu_at_clone_limit(uint32_t count, uint32_t limit);
/* GARGO DOM Milestone Wave 40 (873 -> 901): */
uint8_t fb_dom_wglb_index_byte_size(uint32_t t, uint32_t u8_t, uint32_t u16_t, uint32_t u32_t);
uint32_t fb_dom_wgl2_is_tex_param_valid(uint32_t p, uint32_t p1, uint32_t p2, uint32_t p3, uint32_t p4, uint32_t p5, uint32_t p6, uint32_t p7, uint32_t p8, uint32_t p9);
uint32_t fb_dom_wglt_is_base_tex_param(uint32_t p, uint32_t p1, uint32_t p2, uint32_t p3, uint32_t p4);
uint32_t fb_dom_nsm_has_element_creator(int32_t id, int32_t xhtml, int32_t xul, int32_t mathml, int32_t svg);
uint32_t fb_dom_tce_is_button_pseudo(uint32_t t, uint32_t c1, uint32_t c2, uint32_t c3);
uint8_t fb_dom_zlib_flush_mode(uint32_t flush, uint32_t flush_yes, uint8_t z_no, uint8_t z_fin);
int8_t fb_dom_zlib_window_bits(uint32_t fmt, uint32_t f_deflate, uint32_t f_raw, uint32_t f_gzip);
uint32_t fb_dom_brotli_op_from_flush(uint32_t flush, uint32_t flush_yes, uint32_t op_proc, uint32_t op_fin);
uint32_t fb_dom_txnt_is_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txnas_is_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txntt_is_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txre_is_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txvre_is_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txcfc_is_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txls_is_node_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txdfc_is_private_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txgid_is_private_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txgid_is_node_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txkfc_is_node_sensitive(uint32_t ctx, uint32_t mask);
uint32_t fb_dom_txpe_mask_non_node_ctx(uint32_t ctx, uint32_t node_mask, uint32_t nodeset_mask);
uint32_t fb_dom_txpl_mask_non_node_ctx(uint32_t ctx, uint32_t node_mask, uint32_t nodeset_mask);
uint32_t fb_dom_txbe_or_sensitive(uint32_t a, uint32_t b);
uint32_t fb_dom_txfe_or_sensitive(uint32_t a, uint32_t b);
uint32_t fb_dom_txrelex_or_sensitive(uint32_t a, uint32_t b);
uint32_t fb_dom_txpnt_or_sensitive(uint32_t a, uint32_t b);
uint32_t fb_dom_txpe_is_ctx_empty(uint32_t ctx, uint32_t empty_val);
uint32_t fb_dom_txpl_is_ctx_empty(uint32_t ctx, uint32_t empty_val);
uint32_t fb_dom_txls_any_sensitive(uint32_t ctx_hit, uint32_t node_hit, uint32_t pred_hit);
/* GARGO DOM Wave 41 (901 -> 941): */
uint32_t fb_dom_ck_type_bits(uint32_t attrs, uint32_t type_mask);
uint32_t fb_dom_ck_is_extractable(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_encrypt(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_decrypt(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_sign(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_verify(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_derive_key(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_derive_bits(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_wrap_key(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_unwrap_key(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_encap_key(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_encap_bits(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_decap_key(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_has_decap_bits(uint32_t attrs, uint32_t mask);
uint32_t fb_dom_ck_clear_type(uint32_t attrs, uint32_t clear_mask);
uint32_t fb_dom_ck_add_usage(uint32_t attrs, uint32_t usage);
uint32_t fb_dom_ck_has_any_usage(uint32_t attrs, uint32_t usages_mask);
uint32_t fb_dom_ck_has_usage(uint32_t attrs, uint32_t usage);
uint32_t fb_dom_ck_has_usage_other_than(uint32_t attrs, uint32_t usages_mask, uint32_t allowed);
uint32_t fb_dom_lb_use_auto_hyphen(uint32_t flags, uint32_t mask);
uint32_t fb_dom_lb_suppress_initial(uint32_t flags, uint32_t mask, uint32_t offset);
uint32_t fb_dom_lb_suppress_inside(uint32_t flags, uint32_t mask);
uint32_t fb_dom_lb_need_cap(uint32_t word_cont, uint32_t flags, uint32_t mask);
uint32_t fb_dom_san_allow_style(uint32_t flags, uint32_t mask);
uint32_t fb_dom_san_allow_comments(uint32_t flags, uint32_t mask);
uint32_t fb_dom_san_drop_non_css(uint32_t flags, uint32_t mask);
uint32_t fb_dom_san_drop_forms(uint32_t flags, uint32_t mask);
uint32_t fb_dom_san_cid_embeds_only(uint32_t flags, uint32_t mask);
uint32_t fb_dom_san_drop_media(uint32_t flags, uint32_t mask);
uint32_t fb_dom_san_log_removals(uint32_t flags, uint32_t mask);
uint32_t fb_dom_po_flags_covered(uint32_t lflags, uint32_t aflags);
uint32_t fb_dom_po_clear_flags(uint32_t lflags, uint32_t aflags);
uint32_t fb_dom_docenc_skip_invisible(uint32_t flags, uint32_t mask);
uint32_t fb_dom_docenc_needs_reinit(uint32_t flags, uint32_t mask);
uint32_t fb_dom_docenc_allow_cross_shadow(uint32_t flags, uint32_t mask);
uint32_t fb_dom_xul_focus_with_mouse(uint32_t flags, uint32_t mask);
uint32_t fb_dom_xul_disabled_blocked(uint32_t disabled, uint32_t flags, uint32_t ignore_mask);
uint32_t fb_dom_btn_focus_allowed(uint32_t flags, uint32_t ignore_mask, uint32_t disabled);
uint32_t fb_dom_pref_is_internal_redirect(uint32_t flags, uint32_t mask);
uint32_t fb_dom_cch_not_internal_redirect(uint32_t flags, uint32_t mask);
/* GARGO DOM Wave 42 (941 -> 979): */
uint32_t fb_dom_sr_flag_closed(uint32_t flags, uint32_t on, uint32_t mask);
uint32_t fb_dom_sr_flag_delegates_focus(uint32_t flags, uint32_t on, uint32_t mask);
uint32_t fb_dom_sr_flag_manual_slot(uint32_t flags, uint32_t on, uint32_t mask);
uint32_t fb_dom_sr_flag_declarative(uint32_t flags, uint32_t on, uint32_t mask);
uint32_t fb_dom_sr_flag_clonable(uint32_t flags, uint32_t on, uint32_t mask);
uint32_t fb_dom_sr_flag_serializable(uint32_t flags, uint32_t on, uint32_t mask);
uint32_t fb_dom_sr_flag_custom_slot(uint32_t flags, uint32_t on, uint32_t mask);
uint32_t fb_dom_ocdh_flag_opaque(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ocdh_flag_non_premult(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ocdh_flag_origin_bl(uint32_t flags, uint32_t mask);
uint32_t fb_dom_pi_must_ext_proc(uint32_t flags, uint32_t mask);
uint32_t fb_dom_pi_must_child(uint32_t flags, uint32_t mask);
uint32_t fb_dom_pi_can_priv_about(uint32_t flags, uint32_t mask);
uint32_t fb_dom_pi_is_error_page(uint32_t flags, uint32_t mask);
uint32_t fb_dom_tpu_force_allow(uint32_t flags, uint32_t mask);
uint32_t fb_dom_wnph_has_iter_hidden(uint32_t flags, uint32_t mask);
uint32_t fb_dom_uie_has_modifier(uint32_t mods, uint32_t mask);
uint32_t fb_dom_uie_set_ctrl(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_shift(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_alt(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_meta(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_altgraph(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_capslock(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_fn(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_fnlock(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_numlock(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_scrolllock(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_symbol(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_uie_set_symbollock(uint32_t bits, uint32_t on, uint32_t mask);
uint32_t fb_dom_idbf_indexeddb_enabled(uint32_t flags, uint32_t mask);
uint32_t fb_dom_bc_add_noscroll(uint32_t flags, uint32_t add, uint32_t mask);
uint32_t fb_dom_swuj_validate_always(uint32_t flags, uint32_t mask);
uint32_t fb_dom_xris_has_grip_pos(uint32_t flags, uint32_t mask);
uint32_t fb_dom_xrisp_is_pos_emulated(uint32_t flags, uint32_t mask);
uint32_t fb_dom_xrnol_has_pos_or_emulated(uint32_t flags, uint32_t pos_mask, uint32_t emul_mask);
uint32_t fb_dom_xrsp_is_pos_missing(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ec_flush_throttled(uint32_t flags, uint32_t mask);
uint32_t fb_dom_txmp_add_cc_flag(uint32_t flags, uint32_t mask);
/* GARGO DOM Milestone Wave 43 (979 -> 1,021): */
uint32_t fb_dom_ilc_cur_is_imageset(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ilc_pend_is_imageset(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ilc_set_cur_imageset(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ilc_set_pend_imageset(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ilc_cur_is_tracked(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ilc_pend_is_tracked(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ilc_set_cur_tracked(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ilc_set_pend_tracked(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ilc_clear_cur_tracked(uint32_t flags, uint32_t mask);
uint32_t fb_dom_ilc_clear_pend_tracked(uint32_t flags, uint32_t mask);
uint32_t fb_dom_xpe_add_ctrl(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_xpe_add_alt(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_xpe_add_shift(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_xpe_add_meta(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_lsc_unload_default(uint32_t flags, uint32_t mask);
uint32_t fb_dom_lsc_unload_session(uint32_t flags, uint32_t mask);
uint32_t fb_dom_lsc_test_reload(uint32_t flags, uint32_t mask);
uint32_t fb_dom_me_has_ctrl(uint32_t mods, uint32_t mask);
uint32_t fb_dom_me_has_alt(uint32_t mods, uint32_t mask);
uint32_t fb_dom_me_has_shift(uint32_t mods, uint32_t mask);
uint32_t fb_dom_me_has_meta(uint32_t mods, uint32_t mask);
uint32_t fb_dom_swsc_add_validate_always(uint32_t flags, uint32_t mask);
uint32_t fb_dom_swsc_add_bypass_cache(uint32_t flags, uint32_t mask);
uint32_t fb_dom_cowu_state_is_window(uint32_t flags, uint32_t mask);
uint32_t fb_dom_cowu_state_stop_or_xfer(uint32_t flags, uint32_t stop_mask, uint32_t xfer_mask);
uint32_t fb_dom_cnoc_state_is_doc(uint32_t flags, uint32_t mask);
uint32_t fb_dom_cnoc_state_stop_or_xfer(uint32_t flags, uint32_t stop_mask, uint32_t xfer_mask);
uint32_t fb_dom_wglfbo_has_color_bit(uint32_t mask, uint32_t color_bit);
uint32_t fb_dom_ff_mods_none(uint32_t mods, uint32_t none_val);
uint32_t fb_dom_ff_set_ctrl(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_shift(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_alt(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_meta(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_altgraph(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_capslock(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_fn(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_fnlock(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_numlock(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_scrolllock(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_symbol(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_set_symbollock(uint32_t mods, uint32_t on, uint32_t mask);
uint32_t fb_dom_ff_add_key_keep_zero(uint32_t flags, uint32_t mask);
/* GARGO DOM Wave 44 (1,021 -> 1,037): */
uint32_t fb_dom_gwi_focus_method_mask(uint32_t method, uint32_t mask);
uint32_t fb_dom_gwi_focus_by_key(uint32_t method, uint32_t flag);
uint32_t fb_dom_gwi_focus_no_ring(uint32_t method, uint32_t flag);
uint32_t fb_dom_dns_state_is_doc(uint32_t flags, uint32_t mask);
uint32_t fb_dom_dns_state_is_stop(uint32_t flags, uint32_t mask);
uint32_t fb_dom_dns_state_is_start(uint32_t flags, uint32_t mask);
uint32_t fb_dom_wsl_add_force_inherit(uint32_t flags, uint32_t mask);
uint32_t fb_dom_wsl_add_allow_chrome(uint32_t flags, uint32_t mask);
uint32_t fb_dom_sced_is_js_reason(int32_t reason, int32_t mask);
uint32_t fb_dom_so_is_access_session(uint32_t cap, uint32_t mask);
uint32_t fb_dom_ml_add_allow_chrome(uint32_t flags, uint32_t mask);
uint32_t fb_dom_opt_add_reconstruct(uint32_t hint, uint32_t mask);
uint32_t fb_dom_opt_add_reflow(uint32_t hint, uint32_t mask);
uint32_t fb_dom_hce_add_reflow(uint32_t hint, uint32_t mask);
uint32_t fb_dom_hce_add_visual(uint32_t hint, uint32_t mask);
uint32_t fb_dom_wgpuc_has_transient_usage(uint32_t usage, uint32_t mask);
/* GARGO DOM Wave 45 (1,037 -> 1,065): */
uint32_t fb_dom_irq_is_nav_content_policy(uint32_t t, uint32_t doc, uint32_t subdoc, uint32_t frame, uint32_t iframe);
uint32_t fb_dom_pim_is_pointer_down(uint32_t ev, uint32_t target);
uint32_t fb_dom_pim_is_key_down(uint32_t ev, uint32_t target);
uint32_t fb_dom_pim_is_key_press(uint32_t ev, uint32_t target);
uint32_t fb_dom_pim_is_key_up(uint32_t ev, uint32_t target);
uint32_t fb_dom_form_is_submit_or_reset(uint32_t msg, uint32_t sub, uint32_t rst);
uint32_t fb_dom_form_is_submit(uint32_t msg, uint32_t sub);
uint32_t fb_dom_aed_is_tracked_anim_msg(uint32_t msg, uint32_t cancel, uint32_t end, uint32_t iter);
uint32_t fb_dom_aed_is_iteration(uint32_t msg, uint32_t iter);
uint32_t fb_dom_xbe_is_mousedown(uint32_t msg, uint32_t target);
uint32_t fb_dom_xbe_is_mouseup(uint32_t msg, uint32_t target);
uint32_t fb_dom_xbe_is_keypress(uint32_t msg, uint32_t target);
uint32_t fb_dom_wgl2mrt_is_color(uint32_t buf, uint32_t color);
uint32_t fb_dom_wgl2mrt_is_none(uint32_t buf, uint32_t none_v);
uint32_t fb_dom_wgl2mrt_is_color_or_depth(uint32_t buf, uint32_t color, uint32_t depth);
uint32_t fb_dom_wgl2mrt_is_color_or_stencil(uint32_t buf, uint32_t color, uint32_t stencil);
uint32_t fb_dom_wgl2mrt_is_not_color(uint32_t buf, uint32_t color);
uint32_t fb_dom_wgl2mrt_is_depth(uint32_t buf, uint32_t depth);
uint32_t fb_dom_wgl2mrt_is_stencil(uint32_t buf, uint32_t stencil);
uint32_t fb_dom_txof_method_unset(uint32_t cur, uint32_t unset);
uint32_t fb_dom_txof_omit_xml_unset(uint32_t cur, uint32_t unset);
uint32_t fb_dom_txof_standalone_unset(uint32_t cur, uint32_t unset);
uint32_t fb_dom_txof_indent_unset(uint32_t cur, uint32_t unset);
uint32_t fb_dom_xpe_is_text_or_cdata(uint32_t nt, uint32_t txt, uint32_t cdata);
uint32_t fb_dom_xpe_is_valid_ctx_node(uint32_t nt, uint32_t doc, uint32_t elem, uint32_t attr, uint32_t comm, uint32_t pi);
uint32_t fb_dom_par_is_valid_data_type(uint32_t t, uint32_t gen, uint32_t card);
uint32_t fb_dom_par_is_accepted(uint32_t st, uint32_t acc);
uint32_t fb_dom_csn_is_tracked_action(uint32_t a, uint32_t del, uint32_t add, uint32_t chg);
/* GARGO DOM Milestone Wave 46 (1,065 -> 1,105): */
uint32_t fb_dom_peh_is_touch_class(uint32_t cls, uint32_t target);
uint32_t fb_dom_peh_is_ptr_move(uint32_t msg, uint32_t target);
uint32_t fb_dom_peh_is_mousemove_or_dragover(uint32_t msg, uint32_t mm, uint32_t drag);
uint32_t fb_dom_peh_should_synth_move(uint32_t msg, uint32_t cancel, uint32_t up, uint32_t hover);
uint32_t fb_dom_peh_is_mouse_class(uint32_t cls, uint32_t target);
uint32_t fb_dom_peh_is_ptr_class(uint32_t cls, uint32_t target);
uint32_t fb_dom_peh_not_up_or_cancel(uint32_t msg, uint32_t up, uint32_t cancel);
uint32_t fb_dom_peh_is_ptr_or_mouse_down(uint32_t msg, uint32_t pd, uint32_t md);
uint32_t fb_dom_peh_is_non_primary_or_down(uint32_t primary, uint32_t msg, uint32_t pd);
uint32_t fb_dom_peh_is_ptr_up(uint32_t msg, uint32_t target);
uint32_t fb_dom_peh_skip_non_primary_down(uint32_t primary, uint32_t msg, uint32_t pd);
uint32_t fb_dom_peh_is_mousemove(uint32_t msg, uint32_t target);
uint32_t fb_dom_wgls_is_blend(uint32_t cap, uint32_t target);
uint32_t fb_dom_wgls_is_max_color_att(uint32_t pname, uint32_t target);
uint32_t fb_dom_wgls_is_max_draw_bufs(uint32_t pname, uint32_t target);
uint32_t fb_dom_wgls_is_frag_deriv_hint(uint32_t pname, uint32_t target);
uint32_t fb_dom_wgls_is_clip_origin_or_depth(uint32_t pname, uint32_t orig, uint32_t depth);
uint32_t fb_dom_wgls_is_poly_offset_clamp(uint32_t pname, uint32_t target);
uint32_t fb_dom_wgls_is_max_aniso(uint32_t pname, uint32_t target);
uint32_t fb_dom_wgls_is_index_validation(uint32_t pname, uint32_t target);
uint32_t fb_dom_wgls_is_impl_color_read_fmt(uint32_t pname, uint32_t target);
uint32_t fb_dom_wgls_is_sample_buffers(uint32_t samples, uint32_t pname, uint32_t target);
uint32_t fb_dom_ime_is_observing(uint32_t st, uint32_t target);
uint32_t fb_dom_ime_is_first_init(uint32_t st, uint32_t stopped);
uint32_t fb_dom_ime_is_query_selected_text(uint32_t msg, uint32_t target);
uint32_t fb_dom_ime_is_not_observing(uint32_t st, uint32_t target);
uint32_t fb_dom_ime_is_init_or_observing(uint32_t st, uint32_t init_s, uint32_t obs_s);
uint32_t fb_dom_ime_is_not_send(uint32_t st, uint32_t send_s);
uint32_t fb_dom_cit_use_start_with_ptr(uint32_t st, uint32_t target, uint32_t has_ptr);
uint32_t fb_dom_cit_use_end_with_ptr(uint32_t st, uint32_t target, uint32_t has_ptr);
uint32_t fb_dom_cit_use_iter_with_ptr(uint32_t st, uint32_t target, uint32_t has_ptr);
uint32_t fb_dom_cit_is_use_start(uint32_t st, uint32_t target);
uint32_t fb_dom_cit_is_use_end(uint32_t st, uint32_t target);
uint32_t fb_dom_tub_is_rgb_565(uint32_t fmt, uint32_t target);
uint32_t fb_dom_tub_is_rgba_5551(uint32_t fmt, uint32_t target);
uint32_t fb_dom_tub_is_rgba_4444(uint32_t fmt, uint32_t target);
uint32_t fb_dom_tub_is_rgb_11f11f10f(uint32_t fmt, uint32_t target);
uint32_t fb_dom_mo_is_added(uint32_t st, uint32_t target);
uint32_t fb_dom_mo_is_removed(uint32_t st, uint32_t target);
uint32_t fb_dom_mo_is_remained_changed(uint32_t st, uint32_t target, uint32_t changed);
/* GARGO DOM Wave 47 (1,105 -> 1,133): */
uint32_t fb_dom_udp_is_closed(uint32_t st, uint32_t closed);
uint32_t fb_dom_udp_is_opening_or_open(uint32_t st, uint32_t opening, uint32_t open);
uint32_t fb_dom_idbt_is_version_change(uint32_t mode, uint32_t vc);
uint32_t fb_dom_idbt_has_actor_ptr(uint32_t mode, uint32_t vc, uint32_t vc_nonnull, uint32_t norm_nonnull);
uint32_t fb_dom_ddcp_is_dtd(uint32_t ct, uint32_t dtd);
uint32_t fb_dom_ddcp_is_image_or_set(uint32_t ct, uint32_t img, uint32_t imgset);
uint32_t fb_dom_ddcp_is_blocked_resource_type(uint32_t ct, uint32_t obj, uint32_t doc, uint32_t sub, uint32_t scr, uint32_t xslt, uint32_t fetch, uint32_t manifest);
uint32_t fb_dom_tw_is_accept(int32_t filtered, int32_t accept);
uint32_t fb_dom_tw_is_not_reject(int32_t filtered, int32_t reject);
uint32_t fb_dom_xmpe_is_by_key(uint32_t by_key, uint32_t yes);
uint32_t fb_dom_xmpe_is_item_start(uint32_t kind, uint32_t item);
uint32_t fb_dom_ires_skip_body_clone(uint32_t has_body, uint32_t clone_type, uint32_t dont_clone);
uint32_t fb_dom_mpp_is_not_open(uint32_t st, uint32_t open);
uint32_t fb_dom_mpp_is_closed(uint32_t st, uint32_t closed);
uint32_t fb_dom_mpp_is_not_closed(uint32_t st, uint32_t closed);
uint32_t fb_dom_swe_is_accept(int32_t decision, int32_t accept);
uint32_t fb_dom_swe_bad_opaque_mode(uint32_t rtype, uint32_t opaque, uint32_t rmode, uint32_t no_cors);
uint32_t fb_dom_swe_bad_opaque_redirect(uint32_t redir, uint32_t manual, uint32_t rtype, uint32_t op_redir);
uint32_t fb_dom_swe_is_not_follow(uint32_t redir, uint32_t follow);
uint32_t fb_dom_geo_is_granted(uint32_t res, uint32_t granted);
uint32_t fb_dom_geo_not_no_prompt(uint32_t beh, uint32_t no_prompt);
uint32_t fb_dom_geo_not_system_caller(uint32_t ct, uint32_t sys_ct);
uint32_t fb_dom_wts_is_closed_or_failed(uint32_t st, uint32_t closed, uint32_t failed);
uint32_t fb_dom_wts_is_unidirectional(uint32_t dir, uint32_t uni);
uint32_t fb_dom_wp_is_sw_or_shared(uint32_t kind, uint32_t sw, uint32_t shared);
uint32_t fb_dom_wp_perm_is_allow(uint32_t perm, uint32_t allow);
uint32_t fb_dom_svge_is_anim_val(uint32_t val_to_use, uint32_t anim);
uint32_t fb_dom_svge_is_percent_unit(uint32_t unit, uint32_t pct);

/* GARGO DOM Wave 48 (1,133 -> 1,175): */
uint32_t fb_dom_himg_is_lazy(uint32_t val, uint32_t lazy);
uint32_t fb_dom_himg_is_not_lazy(uint32_t val, uint32_t lazy);
uint32_t fb_dom_himg_same_observe_state(uint32_t should_obs, uint32_t cur_obs);
uint32_t fb_dom_himg_in_picture_changed(uint32_t was_in, uint32_t now_in);
uint32_t fb_dom_hif_is_enum_attr(uint32_t ty, uint32_t enum_ty);
uint32_t fb_dom_hif_is_lazy(uint32_t val, uint32_t lazy);
uint32_t fb_dom_hif_referrer_changed(uint32_t new_val, uint32_t old_val);
uint32_t fb_dom_hif_should_trigger_load(uint32_t trig, uint32_t yes);
uint32_t fb_dom_htbl_insert_oob(int32_t index, uint32_t row_count);
uint32_t fb_dom_htbl_is_append_row(int32_t index, uint32_t row_count);
uint32_t fb_dom_htbl_is_last_row_index(int32_t index);
uint32_t fb_dom_htbl_is_int_attr(uint32_t ty, uint32_t int_ty);
uint32_t fb_dom_htbl_not_int_attr(uint32_t ty, uint32_t int_ty);
uint32_t fb_dom_hdet_open_changed(uint32_t was_open, uint32_t is_open);
uint32_t fb_dom_hdet_is_toggle_cmd(uint32_t cmd, uint32_t toggle);
uint32_t fb_dom_hdet_is_close_cmd(uint32_t cmd, uint32_t close);
uint32_t fb_dom_hdet_is_open_cmd(uint32_t cmd, uint32_t open);
uint32_t fb_dom_ctrans_phase_unchanged(uint32_t cur, uint32_t prev);
uint32_t fb_dom_ctrans_is_cancel_msg(uint32_t msg, uint32_t cancel);
uint32_t fb_dom_ctrans_is_phase(uint32_t cur, uint32_t target);
uint32_t fb_dom_ctrans_indices_differ(uint32_t i1, uint32_t i2);
uint32_t fb_dom_dtil_is_file_kind(uint32_t kind, uint32_t file_kind);
uint32_t fb_dom_dtil_not_file_kind(uint32_t kind, uint32_t file_kind);
uint32_t fb_dom_dtil_is_file_or_first(uint32_t kind, uint32_t file_kind, uint32_t idx);
uint32_t fb_dom_dtil_chrome_blocked(uint32_t chrome_only, uint32_t caller, uint32_t sys_caller);
uint32_t fb_dom_wsdw_is_state(uint32_t st, uint32_t target);
uint32_t fb_dom_wsdw_is_closed(uint32_t st, uint32_t closed);
uint32_t fb_dom_wsdw_is_errored(uint32_t st, uint32_t errored);
uint32_t fb_dom_wsdw_is_pending(uint32_t st, uint32_t pending);
uint32_t fb_dom_pobs_is_undefined(uint32_t ty, uint32_t undef);
uint32_t fb_dom_pobs_single_with_multi_arg(uint32_t ty, uint32_t single, uint32_t has_multi);
uint32_t fb_dom_pobs_multi_with_single_arg(uint32_t ty, uint32_t multi, uint32_t has_single);
uint32_t fb_dom_pobs_is_multiple(uint32_t ty, uint32_t multi);
uint32_t fb_dom_satl_not_atom_attr(uint32_t ty, uint32_t atom_ty);
uint32_t fb_dom_satl_bad_pair_arity(uint32_t num_parsed);
uint32_t fb_dom_satl_bad_rotate_arity(uint32_t num_parsed);
uint32_t fb_dom_satl_is_single_param(uint32_t num_parsed);
uint32_t fb_dom_ssc_key_meta_diff(uint32_t k1, uint32_t k2, uint32_t c1, uint32_t c2, uint32_t r1, uint32_t r2);
uint32_t fb_dom_ssc_is_classic(uint32_t kind, uint32_t classic);
int32_t fb_dom_ssc_decode_kind_char(uint8_t ch);
int32_t fb_dom_ssc_decode_cors_char(uint8_t ch);
uint32_t fb_dom_ssc_enc_diff(uint32_t e1, uint32_t e2);

/* GARGO DOM Wave 49 (1,175 -> 1,217): */
uint32_t fb_dom_fse_len_changed(uint64_t cur_len, uint64_t old_len);
uint32_t fb_dom_fse_is_aster(uint16_t ch);
uint32_t fb_dom_fse_is_empty_rel(uint32_t unit, uint32_t rel_unit, uint64_t tok_len);
uint32_t fb_dom_fse_cols_changed(uint64_t cur_len, uint64_t old_len);
uint32_t fb_dom_txpp_is_end(uint32_t ty, uint32_t end_ty);
uint32_t fb_dom_txpp_not_union_op(uint32_t ty, uint32_t union_ty);
uint32_t fb_dom_txpp_not_end(uint32_t ty, uint32_t end_ty);
uint32_t fb_dom_txpp_bad_step_op(uint32_t is_abs, uint32_t ty, uint32_t parent_op, uint32_t anc_op);
uint32_t fb_dom_txpp_not_token(uint32_t ty, uint32_t expected);
uint32_t fb_dom_hbody_is_int_attr(uint32_t ty, uint32_t int_ty);
uint32_t fb_dom_hbody_is_unset_margin(int32_t val);
uint32_t fb_dom_hbody_any_unset_margin(int32_t w, int32_t h);
uint32_t fb_dom_hbody_should_use_frame_margin(int32_t body_m, int32_t frame_m);
uint32_t fb_dom_hbody_margin_changed(int32_t a, int32_t b);
uint32_t fb_dom_fsvc_is_worker_fetch(uint32_t ty, uint32_t worker);
uint32_t fb_dom_fsvc_is_main_fetch(uint32_t ty, uint32_t main_t);
uint32_t fb_dom_fsvc_is_not_nav_preload(uint32_t ty, uint32_t nav);
uint32_t fb_dom_fsvc_is_aborted(uint32_t reason, uint32_t aborted);
uint32_t fb_dom_fsvc_is_nav_preload(uint32_t ty, uint32_t nav);
uint32_t fb_dom_idbd_not_deletion(uint32_t why, uint32_t del);
uint32_t fb_dom_idbd_is_cleanup_mode(uint32_t mode, uint32_t cleanup);
uint32_t fb_dom_idbd_same_window_id(uint64_t a, uint64_t b);
uint32_t fb_dom_idbd_same_store_id(int64_t a, int64_t b);
uint32_t fb_dom_waa_is_prf_ext(uint32_t ty, uint32_t prf);
uint32_t fb_dom_waa_is_hmac_secret_ext(uint32_t ty, uint32_t hmac);
uint32_t fb_dom_waa_is_ext_type(uint32_t ty, uint32_t expected);
uint32_t fb_dom_plm_not_tooltip(uint32_t pt, uint32_t tooltip);
uint32_t fb_dom_plm_unadj_changed(uint32_t a, uint32_t b);
uint32_t fb_dom_plm_same_target(uint64_t a, uint64_t b);
uint32_t fb_dom_plm_diff_target(uint64_t a, uint64_t b);
uint32_t fb_dom_macc_is_disconnected(uint32_t st, uint32_t disc);
uint32_t fb_dom_macc_is_input(uint32_t ty, uint32_t inp);
uint32_t fb_dom_macc_is_input_present(uint32_t ty, uint32_t inp, uint32_t has);
uint32_t fb_dom_macc_is_input_missing(uint32_t ty, uint32_t inp, uint32_t has);
uint32_t fb_dom_prs_not_accepted(uint32_t st, uint32_t acc);
uint32_t fb_dom_prs_not_interactive(uint32_t st, uint32_t inter);
uint32_t fb_dom_prs_same_req_id(uint64_t a, uint64_t b);
uint32_t fb_dom_prs_is_state(uint32_t st, uint32_t expected);
uint32_t fb_dom_blis_is_error(uint32_t st, uint32_t err);
uint32_t fb_dom_blis_is_closed(uint32_t st, uint32_t closed);
uint32_t fb_dom_blis_is_ready(uint32_t st, uint32_t ready);
uint32_t fb_dom_blis_is_state(uint32_t st, uint32_t expected);

/* GARGO DOM Milestone Wave 50 (1,217 -> 1,260): */
uint32_t fb_dom_arange_cross_shadow_yes(uint32_t allow, uint32_t yes);
uint32_t fb_dom_arange_same_node(uint64_t a, uint64_t b);
uint32_t fb_dom_arange_diff_root(uint64_t a, uint64_t b);
uint32_t fb_dom_arange_is_not_unlinking(uint32_t flag, uint32_t no_val);
uint32_t fb_dom_cctx_is_resolving(uint32_t st, uint32_t resolving);
uint32_t fb_dom_cctx_is_canceled(uint32_t st, uint32_t canceled);
uint32_t fb_dom_cctx_is_ready(uint32_t st, uint32_t ready);
uint32_t fb_dom_cctx_is_preinit(uint32_t st, uint32_t preinit);
uint32_t fb_dom_cctx_is_init(uint32_t st, uint32_t init);
uint32_t fb_dom_hhr_is_enum_attr(uint32_t ty, uint32_t enum_ty);
uint32_t fb_dom_hhr_is_int_attr(uint32_t ty, uint32_t int_ty);
uint32_t fb_dom_sae_needs_base_update(uint32_t is_set, uint8_t cur, uint8_t next);
uint32_t fb_dom_sae_val_eq(uint8_t a, uint8_t b);
uint32_t fb_dom_sae_anim_unchanged(uint32_t is_anim, uint8_t cur, uint8_t next);
uint32_t fb_dom_sae_is_same_ptr(uint64_t a, uint64_t b);
uint32_t fb_dom_nave_scroll_changed(uint32_t a, uint32_t b);
uint32_t fb_dom_nave_not_committed(uint32_t st, uint32_t comm);
uint32_t fb_dom_nave_is_intercepted(uint32_t st, uint32_t icp);
uint32_t fb_dom_nave_is_none(uint32_t st, uint32_t none_v);
uint32_t fb_dom_nave_is_scrolled(uint32_t st, uint32_t scr);
uint32_t fb_dom_nave_is_manual_scroll(uint32_t sb, uint32_t manual);
uint32_t fb_dom_nave_is_traverse(uint32_t nt, uint32_t trav);
uint32_t fb_dom_wstr_is_implicit_caller(uint32_t c, uint32_t imp);
uint32_t fb_dom_wstr_is_writable(uint32_t st, uint32_t wr);
uint32_t fb_dom_wstr_is_erroring(uint32_t st, uint32_t er);
uint32_t fb_dom_wstr_backpressure_changed(uint32_t a, uint32_t b);
uint32_t fb_dom_frs_short_read(uint64_t num_read, uint64_t blob_size);
uint32_t fb_dom_frs_len_delta_mismatch(uint64_t new_len, uint64_t old_len, uint64_t num_read);
uint32_t fb_dom_frs_size_mismatch(uint64_t a, uint64_t b);
uint32_t fb_dom_frs_is_not_would_block(uint32_t rv, uint32_t wb);
uint32_t fb_dom_frs_stream_short_read(uint64_t nread, uint64_t expected);
uint32_t fb_dom_udpp_pr_failed(int32_t status, int32_t ok);
uint32_t fb_dom_udpp_is_inet(uint16_t family, uint16_t inet);
uint32_t fb_dom_udpp_is_ipc_stream(uint32_t ty, uint32_t ipc);
uint32_t fb_dom_udpp_not_net_addr(uint32_t ty, uint32_t na);
uint32_t fb_dom_udpp_not_byte_array(uint32_t ty, uint32_t arr);
uint32_t fb_dom_idbdb_is_blob(uint32_t tag, uint32_t blob_tag);
uint32_t fb_dom_idbdb_is_file_no_lmd(uint32_t tag, uint32_t ft);
uint32_t fb_dom_idbdb_is_urlsp(uint32_t tag, uint32_t ut);
uint32_t fb_dom_idbdb_not_file(uint32_t tag, uint32_t ft);
uint32_t fb_dom_htrow_not_append_index(int32_t idx);
uint32_t fb_dom_htrow_is_unset_index(int32_t val);
uint32_t fb_dom_htrow_same_ptr(uint64_t a, uint64_t b);

/* GARGO DOM Milestone Wave 51 (1,260 -> 1,304): */
uint32_t fb_dom_sch_is_blob(uint32_t tag, uint32_t blob_tag);
uint32_t fb_dom_sch_is_nonzero_tag(uint32_t tag);
uint32_t fb_dom_sch_is_dir(uint32_t tag, uint32_t expected);
uint32_t fb_dom_sch_is_filelist(uint32_t tag, uint32_t expected);
uint32_t fb_dom_sch_is_formdata(uint32_t tag, uint32_t expected);
uint32_t fb_dom_sch_is_holder(uint32_t tag, uint32_t expected);
uint32_t fb_dom_sch_is_inputstream(uint32_t tag, uint32_t expected);
uint32_t fb_dom_sch_is_tag(uint32_t tag, uint32_t expected);
uint32_t fb_dom_cph_same_tab_id(uint64_t a, uint64_t b);
uint32_t fb_dom_cph_not_pending(uint32_t res, uint32_t pending);
uint32_t fb_dom_slot_count_matches(uint64_t a, uint64_t b);
uint32_t fb_dom_slot_diff_ptr(uint64_t a, uint64_t b);
uint32_t fb_dom_slot_slotted_changed(uint32_t a, uint32_t b);
uint32_t fb_dom_slot_same_ptr(uint64_t a, uint64_t b);
uint32_t fb_dom_hel_not_custom_tuple(uint32_t ty, uint32_t tuple_ty);
uint32_t fb_dom_hel_is_custom_state(uint32_t st, uint32_t custom);
uint32_t fb_dom_hel_disabled_changed(uint32_t a, uint32_t b);
uint32_t fb_dom_hel_not_custom_state(uint32_t st, uint32_t custom);
uint32_t fb_dom_hel_form_changed(uint64_t a, uint64_t b);
uint32_t fb_dom_dti_is_file_kind(uint32_t kind, uint32_t file_k);
uint32_t fb_dom_dti_kind_changed(uint32_t a, uint32_t b);
uint32_t fb_dom_dti_not_file_kind(uint32_t kind, uint32_t file_k);
uint32_t fb_dom_dti_not_string_kind(uint32_t kind, uint32_t str_k);
uint32_t fb_dom_dti_dot_found(int32_t idx);
uint32_t fb_dom_loc_is_hash_char(uint8_t ch);
uint32_t fb_dom_loc_has_port(int32_t port);
uint32_t fb_dom_loc_is_colon(uint8_t ch);
uint32_t fb_dom_loc_not_aborted(uint32_t rv, uint32_t aborted);
uint32_t fb_dom_gkl_is_capturing(uint16_t phase, uint16_t cap);
uint32_t fb_dom_gkl_is_exec_cmd(uint32_t purpose, uint32_t exec_cmd);
uint32_t fb_dom_gkl_is_look_cmd(uint32_t purpose, uint32_t look_cmd);
uint32_t fb_dom_gkl_is_reserved_true(uint32_t v, uint32_t res_true);
uint32_t fb_dom_gkl_is_reserved_false(uint32_t v, uint32_t res_false);
uint32_t fb_dom_swri_same_id(uint64_t a, uint64_t b);
uint32_t fb_dom_swri_is_no_update(uint32_t st, uint32_t no_upd);
uint32_t fb_dom_texec_is_immediate(uint32_t mode, uint32_t imm);
uint32_t fb_dom_texec_is_shutdown(uint32_t mode, uint32_t sh);
uint32_t fb_dom_texec_is_active(uint32_t mode, uint32_t imm, uint32_t delayed);
uint32_t fb_dom_texec_is_delayed(uint32_t mode, uint32_t delayed);
uint32_t fb_dom_texec_is_mode(uint32_t mode, uint32_t expected);
uint32_t fb_dom_caut_is_put_all(uint32_t ty, uint32_t put_all);
uint32_t fb_dom_caut_is_match_all(uint32_t ty, uint32_t match_all);
uint32_t fb_dom_caut_should_forget(uint32_t action, uint32_t forget, uint32_t has_actor);
uint32_t fb_dom_caut_is_delete(uint32_t action, uint32_t del, uint32_t has_ctrl);

/* GARGO DOM Wave 52 (1,304 -> 1,343): */
uint32_t fb_dom_cer_is_xhtml(int32_t ns_id, int32_t xhtml);
uint32_t fb_dom_cer_diff_ptr(uint64_t a, uint64_t b);
uint32_t fb_dom_cer_not_undefined_state(uint32_t st, uint32_t undef);
uint32_t fb_dom_cer_same_ptr(uint64_t a, uint64_t b);
uint32_t fb_dom_cer_is_same_proto(uint64_t a, uint64_t b);
uint32_t fb_dom_csbr_ancestor_changed(uint64_t a, uint64_t b);
uint32_t fb_dom_csbr_matches_either(uint64_t a, uint64_t b, uint64_t target);
uint32_t fb_dom_csbr_same_ptr(uint64_t a, uint64_t b);
uint32_t fb_dom_csbr_is_boundary_child(uint64_t child, uint64_t bref);
uint32_t fb_dom_ghfe_is_self(uint64_t a, uint64_t b);
uint32_t fb_dom_ghfe_is_enum_attr(uint32_t ty, uint32_t enum_ty);
uint32_t fb_dom_fch_is_pending(uint32_t st, uint32_t pending);
uint32_t fb_dom_fch_not_error_resp(uint32_t ty, uint32_t err_ty);
uint32_t fb_dom_fch_is_opaque_resp(uint32_t ty, uint32_t op_ty);
uint32_t fb_dom_fch_is_aborted(uint32_t reason, uint32_t aborted);
uint32_t fb_dom_fch_is_requesting(uint32_t st, uint32_t req);
uint32_t fb_dom_was_diff_bc_id(uint64_t a, uint64_t b);
uint32_t fb_dom_was_same_tx_id(uint64_t a, uint64_t b);
uint32_t fb_dom_was_diff_tx_id(uint64_t a, uint64_t b);
uint32_t fb_dom_was_same_bc_id(uint64_t a, uint64_t b);
uint32_t fb_dom_csp_access_none(uint32_t acc, uint32_t none_v);
uint32_t fb_dom_csp_secure_blocked(uint32_t is_sec, uint32_t acc, uint32_t all_v);
uint32_t fb_dom_csp_not_all_access(uint32_t acc, uint32_t all_v);
uint32_t fb_dom_whh_same_content(uint64_t a, uint64_t b);
uint32_t fb_dom_whh_not_line_delta(uint32_t mode, uint32_t line_m);
uint32_t fb_dom_whh_is_op_start(uint32_t msg, uint32_t start_m);
uint32_t fb_dom_whh_delta_eq_any(double ox, double mx, double oy, double my);
uint32_t fb_dom_whh_delta_ne_any(double ox, double mx, double oy, double my);
uint32_t fb_dom_rh_is_better_priority(int32_t min_p, int32_t ep_p);
uint32_t fb_dom_rspt_is_writable(uint32_t st, uint32_t wr);
uint32_t fb_dom_rspt_is_readable(uint32_t st, uint32_t rd);
uint32_t fb_dom_rspt_is_reader_errored(uint32_t st, uint32_t er);
uint32_t fb_dom_rspt_is_writer_errored(uint32_t st, uint32_t er);
uint32_t fb_dom_rspt_is_reader_closed(uint32_t st, uint32_t cl);
uint32_t fb_dom_ssm_not_session_storage(uint32_t ty, uint32_t sess);
uint32_t fb_dom_ssm_diff_cache(uint64_t a, uint64_t b);
uint32_t fb_dom_dam_diff_owner(uint64_t a, uint64_t b);
uint32_t fb_dom_dam_same_attr(uint64_t a, uint64_t b);
uint32_t fb_dom_dam_unknown_ns(int32_t ns_id, int32_t unk);

/* GARGO Wave 21 (xpcom/base, xpcom/io, intl/locale): */
uint8_t fb_xpcom_log_level_byte(int32_t level);
uint8_t fb_xpcom_log_need_timestamp(uint8_t add_ts, int32_t rotate);
int32_t fb_xpcom_log_effective_maxsize(int32_t rotate, uint8_t should_append, int32_t max_size);
uint8_t fb_xpcom_log_effective_prepend(int32_t rotate, uint8_t prepend);
uint32_t fb_xpcom_log_file_copy_len(uint32_t len, uint64_t cap);
uint8_t fb_xpcom_log_should_limit(uint64_t file_size, uint32_t limit);
uint64_t fb_xpcom_log_min_bytes_drop(uint64_t file_size, uint32_t limit);
uint8_t fb_xpcom_stream_is_buffered_rv(uint8_t result, uint32_t rv, uint32_t not_impl_rv);
int64_t fb_xpcom_stream_keep_offset(uint64_t len, uint32_t keep);
uint64_t fb_xpcom_stream_read_cap(uint64_t cap, uint32_t keep);
uint32_t fb_xpcom_stream_new_len(uint32_t keep, uint32_t new_bytes);
uint8_t fb_xpcom_stream_consume_done(uint64_t avail, uint32_t n);
uint8_t fb_xpcom_storage_write_seg_end(uint32_t seg_num, int32_t last_seg, int32_t seg_off);
uint64_t fb_xpcom_storage_avail(uint32_t logical_len, uint32_t cursor);
uint32_t fb_xpcom_storage_chunk_len(uint32_t seg_size, uint32_t off, uint32_t logical_len, uint32_t cursor);
uint8_t fb_xpcom_storage_read_would_block(uint32_t num_read, uint8_t write_in_prog);
uint8_t fb_xpcom_storage_seek_valid(uint32_t pos, uint32_t len);
uint8_t fb_xpcom_storage_seek_noop(int64_t pos, uint32_t cursor);
uint8_t fb_xpcom_strstream_is_pipe_size(uint64_t len, uint32_t max_size);
uint8_t fb_xpcom_strstream_valid_assign(int32_t assign);
uint8_t fb_xpcom_xdg_is_ws(uint8_t ch);
uint64_t fb_xpcom_xdg_trim_nl_len(const uint8_t* buf, uint64_t len);
uint8_t fb_xpcom_xdg_has_prefix(const uint8_t* buf, uint64_t len);
uint8_t fb_xpcom_xdg_is_home_rel(const uint8_t* buf, uint64_t len);
uint8_t fb_xpcom_ver_is_wild_star(const uint8_t* s, uint64_t len);
uint8_t fb_xpcom_ver_is_digit_or_sign(uint8_t ch);
uint8_t fb_xpcom_ospref_valid_style(int32_t style);
uint8_t fb_xpcom_locale_list_nonempty(uint64_t len);

/* Wave 24: pure numeric/value/bitwise formautofill, ml, sessionstore, docshell, extensions */
int32_t fb_media_fa_input_not_numbery(
    int32_t control_type,
    int32_t t_text,
    int32_t t_tel,
    int32_t t_number);
int32_t fb_media_fa_max_length_eq(int32_t max_len, int32_t target);
int32_t fb_media_ml_max_gen_tokens(int32_t trained);
uint32_t fb_media_ml_effective_max_tokens(uint32_t requested);
int32_t fb_media_ml_is_lost(int32_t terminated, int32_t can_send);
int32_t fb_media_ss_form_is_empty(int32_t has_data, int32_t children_empty);
int32_t fb_media_ss_restore_is_empty(
    int32_t has_uri,
    int32_t scroll_empty,
    int32_t html_empty,
    int32_t entries_empty,
    int32_t children_empty);
int32_t fb_media_cbc_is_private_active(uint64_t count);
int32_t fb_media_cbc_has_history_entry(int32_t non_null, int32_t matches_active);
int32_t fb_media_cbc_manually_manages_activeness(
    int32_t has_el,
    int32_t is_xul,
    int32_t has_attr);
int32_t fb_media_ds_editor_is_editable(int32_t make_editable, int32_t has_editor);
int32_t fb_media_ds_is_owned_by_process(
    int32_t in_process,
    int32_t has_docshell,
    int32_t will_change);
int32_t fb_media_ext_is_committed_top_parent(
    int32_t is_top,
    int32_t is_uncommitted);
int32_t fb_media_ext_is_committed_top_child(
    int32_t is_top,
    int32_t has_doc,
    int32_t is_uncommitted);

/* GARGO Wave 22 (xpcom/io, xpcom/ds, xpcom/base): */
int64_t fb_xpcom_b64_encoded_len(uint64_t bin_len, uint32_t prefix_len);
uint32_t fb_xpcom_b64_encode_triplet_len(uint32_t rem);
uint8_t fb_xpcom_b64_fits_buf(uint32_t b64_len, uint64_t buf_len);
uint8_t fb_xpcom_b64_decode_val(uint8_t ch);
uint8_t fb_xpcom_b64url_decode_val(uint8_t ch);
uint8_t fb_xpcom_b64_is_valid_stack(uint8_t chars_on_stack, uint32_t count_rem);
int64_t fb_xpcom_mux_min_i64(int64_t a, int64_t b);
int64_t fb_xpcom_mux_seek_set_clamp(int64_t remaining, int64_t stream_pos, uint64_t avail);
uint8_t fb_xpcom_mux_seek_end_fits(uint64_t stream_len, int64_t remaining);
uint8_t fb_xpcom_mux_should_rewind(uint32_t i, uint32_t old_cur, int64_t cur_pos);
uint64_t fb_xpcom_mux_stream_len(uint64_t avail, int64_t cur_pos);
uint8_t fb_xpcom_mux_seek_end_invalid(int64_t offset);
uint8_t fb_xpcom_mux_is_seek_cur_pos(int32_t whence, int64_t offset);
uint8_t fb_xpcom_mux_is_seek_cur_neg(int32_t whence, int64_t offset);
uint8_t fb_xpcom_var_int32_in_range(int32_t val, int32_t min_v, int32_t max_v);
uint8_t fb_xpcom_var_uint32_in_range(uint32_t val, uint32_t max_v);
uint8_t fb_xpcom_var_bool_from_f64(double val);
uint8_t fb_xpcom_var_is_nan_f64(double val);
uint8_t fb_xpcom_var_is_int_f64(double val);
uint8_t fb_xpcom_var_is_str_type(uint16_t vtype);
uint8_t fb_xpcom_var_is_iface_type(uint16_t vtype);
uint8_t fb_xpcom_var_is_void_or_empty(uint16_t vtype);
uint8_t fb_xpcom_atom_is_valid_sig(uint64_t sig);
uint64_t fb_xpcom_atom_cache_size(uint32_t log_size);
uint8_t fb_xpcom_atom_way_full(uint64_t way, uint64_t k_ways);
uint8_t fb_xpcom_atom_is_ascii_lower_byte(uint8_t ch);
uint8_t fb_xpcom_stream_is_closed_rv(uint32_t rv, uint32_t closed_rv);
uint8_t fb_xpcom_stream_can_replace(uint8_t has_replacement_out);
uint8_t fb_xpcom_log_is_nonempty_str(const uint8_t* s);
uint8_t fb_xpcom_log_rotate_valid(int32_t rotate);

/* Wave 25: pure numeric/value/bitwise bhm, bgtask, cc, ext, uc, docshell, bcg, cw */
int32_t fb_media_bhm_is_shared_thread(int32_t thread_type, int32_t shared_type);
int32_t fb_media_bgtask_is_ephemeral_profile(
    int32_t has_singleton,
    int32_t is_ephemeral,
    int32_t has_profd);
int32_t fb_media_bgtask_is_mode(int32_t is_parent, int32_t has_task);
int32_t fb_media_cc_is_enabled(int32_t has_instance, int32_t enabled);
int32_t fb_media_ext_can_access_private(int32_t pb_allowed, int32_t use_pb);
int32_t fb_media_ext_quarantined_from_uri(
    int32_t ignore_quarantine,
    int32_t is_quarantined_uri);
int32_t fb_media_ext_is_restricted_doc(
    int32_t has_principal,
    int32_t is_system,
    int32_t is_restricted_uri);
int32_t fb_media_uc_classifier_should_abort(
    int32_t is_closed,
    int32_t shutdown_started,
    int32_t interrupted,
    int32_t on_update_thread);
int32_t fb_media_ds_just_started_net_load(int32_t has_req, int32_t diff_chan);
int32_t fb_media_bcg_is_cross_origin_isolated(uint64_t flags, uint64_t coi_flag);
int32_t fb_media_ext_cw_bypass_sw_flag(uint32_t load_flags, uint32_t bypass_flag);
int32_t fb_media_ext_cw_is_worker_policy(
    uint32_t policy_type,
    uint32_t import_scripts,
    uint32_t static_module);

/* GARGO Wave 23 (xpcom/io, xpcom/ds, xpcom/base): */
uint8_t fb_xpcom_bin_is_short_read_ok(uint32_t rv, uint32_t would_block_rv, uint32_t total_read);
uint8_t fb_xpcom_bin_read_continue(uint32_t count, uint32_t bytes_read);
uint32_t fb_xpcom_bin_read_rem(uint32_t count, uint32_t bytes_read);
uint32_t fb_xpcom_bin_add_read(uint32_t total, uint32_t bytes_read);
uint8_t fb_xpcom_bin_bool_from_u8(uint8_t b);
uint8_t fb_xpcom_bin_read_seg_continue(uint32_t count, uint32_t bytes_read, uint8_t succeeded);
uint8_t fb_xpcom_obs_is_suspect(uint64_t topic_total, uint64_t threshold);
uint64_t fb_xpcom_obs_topic_total(uint64_t strong, uint64_t weak_alive, uint64_t weak_dead);
uint8_t fb_xpcom_obs_need_async_notify(uint8_t in_gc, uint8_t freeing_sw);
uint8_t fb_xpcom_obs_is_weak_dead(uint8_t has_ref);
uint8_t fb_xpcom_tok_at_eof(uint8_t next_eq_cur, uint8_t past_eof);
uint8_t fb_xpcom_tok_should_need_more(uint8_t input_finished);
uint8_t fb_xpcom_tok_should_loop_back(uint8_t need_more, uint8_t rollback);
uint8_t fb_xpcom_cc_is_std_stream(uint8_t is_stdout, uint8_t is_stderr);
uint8_t fb_xpcom_cc_idle_overflowed(uint64_t deadline_ns, uint64_t end_ns);
uint8_t fb_xpcom_cc_should_update_min(uint8_t has_min, uint64_t cur_min_ns, uint64_t dur_ns);
uint8_t fb_xpcom_cc_should_update_max(uint8_t has_max, uint64_t cur_max_ns, uint64_t dur_ns);
uint8_t fb_xpcom_gz_should_close(uint8_t init, uint8_t finished);
uint8_t fb_xpcom_gz_is_stream_err(int32_t err, int32_t stream_err);
uint8_t fb_xpcom_gz_out_full(uint32_t avail_out);
uint8_t fb_xpcom_gz_write_exact(uint64_t written, uint64_t expected);
uint8_t fb_xpcom_tee_stop_write(uint8_t failed, uint32_t write_count);
uint8_t fb_xpcom_tee_stop_read(uint8_t failed, uint32_t bytes_read);
uint8_t fb_xpcom_tee_is_would_block(uint32_t rv, uint32_t would_block_rv);
uint32_t fb_xpcom_tee_add_written(uint32_t total, uint32_t written);
uint8_t fb_xpcom_sliced_is_incomplete(uint8_t exact_len, uint32_t rv, uint32_t ok_rv, uint32_t closed_rv, uint64_t cur_pos, uint64_t end_pos);
uint64_t fb_xpcom_sliced_end_pos(uint64_t start, uint64_t len);
uint8_t fb_xpcom_sliced_need_seek(uint64_t cur_pos, uint64_t start);
uint8_t fb_xpcom_comarr_can_remove_at(uint32_t idx, uint32_t len);
uint8_t fb_xpcom_comarr_should_shrink(int32_t cur_count, int32_t new_count);

/* Wave 26: pure numeric/value/bitwise dll, xre, ext, satchel, places, addon, proxy, uc */
int32_t fb_media_dll_is_status_allowed(int32_t status, int32_t allowed);
int32_t fb_media_xre_win32k_enrolled(
    uint32_t status,
    uint32_t control,
    uint32_t treatment);
int32_t fb_media_xre_win32k_unsatisfied(
    int32_t status,
    int32_t os_unsup,
    int32_t missing_wr,
    int32_t decoders_not_remote);
int32_t fb_media_ext_matches_all_with_scheme(
    int32_t has_scheme,
    int32_t domain_wildcard,
    int32_t path_wildcard);
int32_t fb_media_satchel_is_text_control(int32_t has_ctrl, int32_t is_text);
int32_t fb_media_places_is_restricted_origin(
    int32_t has_entry,
    uint64_t allowed_count);
int32_t fb_media_places_row_is_null(int32_t has_index, int32_t is_null);
int32_t fb_media_addon_is_normal_file(int32_t succeeded, int32_t is_file);
int32_t fb_media_proxy_is_host_entry(int32_t match_mask, int32_t match_wildcard);
int32_t fb_media_uc_be_u32_eq(uint32_t a, uint32_t b);

/* GARGO Wave 24 (xpcom/io, xpcom/base, intl/lwbrk): */
uint32_t fb_xpcom_pipe_max_adv_segs(uint32_t seg_count, uint32_t seg_size);
uint32_t fb_xpcom_pipe_abs_seg_idx(int32_t read_seg, uint32_t idx);
uint8_t fb_xpcom_pipe_seg_in_bounds(uint32_t abs_idx, uint32_t num_segs);
uint32_t fb_xpcom_pipe_auto_read_len(uint32_t len, uint32_t max_len);
uint32_t fb_xpcom_pipe_rem_len(uint32_t len, uint32_t off);
uint32_t fb_xpcom_pipe_adv_off(uint32_t off, uint32_t count);
uint8_t fb_xpcom_segbuf_already_init(uint32_t count);
uint32_t fb_xpcom_segbuf_init_bytes(uint32_t count, uint32_t ptr_size);
uint8_t fb_xpcom_segbuf_is_wrapped(int32_t first, int32_t last);
uint8_t fb_xpcom_segbuf_free_sync(uint32_t count, uint32_t threshold);
uint8_t fb_xpcom_segbuf_is_single_elem(int32_t first, int32_t last_minus_1);
uint8_t fb_xpcom_esc_unhex_nibble(uint8_t ch);
uint8_t fb_xpcom_esc_is_hex(uint8_t ch);
uint8_t fb_xpcom_esc_dst_size_ok(uint64_t dst_size, uint64_t orig_len);
uint8_t fb_xpcom_esc_is_space_u8(uint8_t ch);
uint8_t fb_xpcom_esc_is_pct_u8(uint8_t ch);
uint8_t fb_xpcom_lb_has_second_char(uint8_t ch1);
uint8_t fb_xpcom_lb_is_same_char_u16(uint16_t a, uint16_t b);
uint8_t fb_xpcom_lb_valid_break_ptr(uint8_t has_ptr, uint8_t ch0, int32_t in_len);
uint8_t fb_xpcom_lb_is_pair_match_u16(uint16_t ch0, uint16_t ch1, uint8_t b0, uint8_t b1);
uint8_t fb_xpcom_console_id_matches(uint8_t failed, uint64_t got_id, uint64_t target_id);
uint8_t fb_xpcom_console_is_valid_win_id(uint64_t win_id);
uint32_t fb_xpcom_console_max_size_default(void);
uint8_t fb_xpcom_console_is_dec_valid(uint32_t cur_size, uint32_t max_size);
uint8_t fb_xpcom_wordbrk_is_neg_pos(int32_t next_pos);
uint8_t fb_xpcom_wordbrk_is_past_pos(int32_t next_pos, uint32_t a_pos);
uint8_t fb_xpcom_wordbrk_punct_action(uint32_t i, uint32_t a_pos);
uint32_t fb_xpcom_dbg_addref_val(void);
uint32_t fb_xpcom_dbg_release_val(void);
uint8_t fb_xpcom_dbg_is_debug_build(uint8_t is_dbg);

/* Wave 27: pure numeric clamping/min/max helpers */
int32_t fb_media_ds_clamp_entry_idx(
    int32_t idx,
    int32_t num_entries,
    int32_t min_val);
int32_t fb_media_sh_window_start(int32_t index, int32_t window);
int32_t fb_media_sh_window_end(int32_t index, int32_t window, int32_t length);
int32_t fb_media_sh_min_purge(int32_t num_entries, int32_t length);
int32_t fb_media_sh_clamp_index_neg1(int32_t index);
uint32_t fb_media_sniff_clamp_u32(uint32_t len, uint32_t max_len);
int32_t fb_media_ml_min_seq_len(int32_t req, int32_t trained_max);
uint32_t fb_media_ml_min_cores(uint32_t cores);
uint64_t fb_media_bhm_read_chunk_u64(uint64_t buf_len, uint64_t remaining);
uint32_t fb_media_rep_clamp_verdict(uint32_t verdict);
int32_t fb_media_places_sample_count(
    int32_t num_visits,
    int32_t max_samples,
    int32_t bookmarked);
int64_t fb_media_places_clamp_frecency(int32_t frecency);
int32_t fb_media_places_notify_chunk(int32_t chunk_size, int32_t remaining);
int32_t fb_media_places_max_dim(int32_t width, int32_t height);
uint32_t fb_media_at_min_originlog_len(uint32_t len);

/* GARGO Wave 25 (xpcom/io, xpcom/ds, xpcom/base, intl/uconv): */
uint8_t fb_xpcom_islen_is_valid_len(int64_t len);
uint8_t fb_xpcom_islen_is_clone_ready(uint8_t has_stream, uint8_t has_weak);
uint8_t fb_xpcom_islen_cb_conflict(uint8_t has_cur, uint8_t has_new, uint8_t same_ptr);
uint8_t fb_xpcom_islen_type_matches(uint32_t actual, uint32_t expected);
uint8_t fb_xpcom_nbais_is_eof_avail(uint64_t avail);
uint8_t fb_xpcom_nbais_should_wait_closure(uint32_t flags, uint32_t wait_closure_flag, uint8_t is_closed);
uint8_t fb_xpcom_nbais_is_closed_rv(uint32_t rv, uint32_t closed_rv);
uint8_t fb_xpcom_nbais_cb_matches(uint8_t has_match);
uint8_t fb_xpcom_nbais_need_close_on_wait(uint8_t is_closed, uint8_t ok, uint64_t avail);
uint8_t fb_xpcom_arrenum_has_more(uint32_t index, uint32_t count);
uint8_t fb_xpcom_arrenum_is_past_end(uint32_t index, uint32_t count);
uint64_t fb_xpcom_arrenum_alloc_bytes(uint64_t base_size, uint64_t elem_size, int32_t count);
uint32_t fb_xpcom_arrenum_next_idx(uint32_t index);
uint8_t fb_xpcom_arr_is_not_found(int32_t idx);
uint8_t fb_xpcom_arr_has_elem_iid(uint8_t argc);
uint32_t fb_xpcom_arr_bool_to_rv(uint8_t ok, uint32_t err_rv);
uint8_t fb_xpcom_arr_use_cc(uint8_t is_main_thread);
uint8_t fb_xpcom_strenum_has_more(uint32_t index, uint32_t count);
uint8_t fb_xpcom_strenum_is_past_end(uint32_t index, uint32_t count);
uint32_t fb_xpcom_strenum_count(uint8_t is_unicode, uint32_t u16_len, uint32_t u8_len);
uint8_t fb_xpcom_dump_is_valid_fd(int32_t fd);
uint8_t fb_xpcom_dump_sig_matches(uint8_t sig, uint8_t expected);
uint8_t fb_xpcom_dump_read_ok(int64_t num_received, int64_t expected);
uint8_t fb_xpcom_dump_can_watch_fifo(uint8_t is_parent, uint8_t pref_enabled);
uint8_t fb_xpcom_dirsvc_is_aggregate(uint32_t rv, uint32_t agg_rv);
uint8_t fb_xpcom_dirsvc_should_stop(uint8_t ok, uint8_t has_data);
uint32_t fb_xpcom_dirsvc_undef_rv(uint8_t removed, uint32_t fail_rv);
uint8_t fb_xpcom_uconv_needed_ok(uint8_t is_valid, uint64_t needed);
uint8_t fb_xpcom_uconv_should_replace(uint32_t result, uint32_t input_empty, uint32_t output_full);
uint8_t fb_xpcom_uconv_is_done(uint32_t result, uint32_t input_empty);

/* Wave 28: pure numeric clamping/min/max helpers (sh, bhm, ca, ml, places) */
int32_t fb_media_sh_dyn_start_idx(int32_t length, int32_t offset);
uint64_t fb_media_bhm_clamp_buf_len(uint64_t len, uint64_t buf_size);
int32_t fb_media_ca_min_timeout_ms(int32_t timeout_ms);
int32_t fb_media_ca_min_timeout_s(int32_t timeout_s);
uint32_t fb_media_ca_min_timeout_mult(uint32_t mult);
uint32_t fb_media_ml_min_buf_len(uint32_t buf_len);
int32_t fb_media_places_max_pos(int32_t a, int32_t b);
uint64_t fb_media_places_clamp_svg_prefix(uint64_t len);
int64_t fb_media_places_time_max(int64_t a, int64_t b);
int64_t fb_media_places_time_min(int64_t a, int64_t b);
int32_t fb_media_places_max_idx(int32_t a, int32_t b);
uint16_t fb_media_places_sort_mode(
    int32_t has_parent,
    uint16_t parent_mode,
    int32_t has_result,
    uint16_t result_mode,
    uint16_t none_mode);

/* GARGO Wave 26 (xpcom/io, xpcom/ds, xpcom/base): */
int32_t fb_xpcom_fdfile_strip_flags(int32_t flags, int32_t readahead, int32_t delete_on_close);
uint8_t fb_xpcom_fdfile_is_rdonly(int32_t flags, int32_t rdonly);
uint8_t fb_xpcom_fdfile_is_valid(uint8_t is_valid);
uint32_t fb_xpcom_enum_empty_addref(void);
uint32_t fb_xpcom_enum_empty_release(void);
uint8_t fb_xpcom_enum_single_init_consumed(uint8_t has_val);
uint8_t fb_xpcom_enum_has_more_not_consumed(uint8_t consumed);
uint8_t fb_xpcom_enum_is_consumed(uint8_t consumed);
uint8_t fb_xpcom_enum_union_at_second(uint8_t at_second);
uint8_t fb_xpcom_enum_union_pick(uint8_t has_first, uint8_t has_second);
uint8_t fb_xpcom_pbag_is_valid_val(uint8_t has_val);
uint32_t fb_xpcom_pbag_found_rv(uint8_t found, uint32_t fail_rv);
uint32_t fb_xpcom_pbag_delete_rv(uint8_t removed, uint32_t fail_rv);
uint8_t fb_xpcom_pbag_need_main_dtor(uint8_t is_main_thread);
uint8_t fb_xpcom_pbag_copy_ready(uint8_t has_to, uint8_t has_from);
uint16_t fb_xpcom_prim_type_cstring(void);
uint16_t fb_xpcom_prim_type_string(void);
uint16_t fb_xpcom_prim_type_bool(void);
uint16_t fb_xpcom_prim_type_u8(void);
uint16_t fb_xpcom_prim_type_u16(void);
uint16_t fb_xpcom_prim_type_u32(void);
uint16_t fb_xpcom_prim_type_u64(void);
uint16_t fb_xpcom_prim_type_prtime(void);
uint16_t fb_xpcom_prim_type_char(void);
uint16_t fb_xpcom_prim_type_i16(void);
uint16_t fb_xpcom_prim_type_i32(void);
uint16_t fb_xpcom_prim_type_i64(void);
uint8_t fb_xpcom_supp_has_target(uint8_t has_target);
uint8_t fb_xpcom_supp_should_run_inline(uint8_t on_current);
uint8_t fb_xpcom_supp_is_main_inline(uint8_t is_main);

/* --- GARGO Media/Toolkit/Docshell Wave 29 (18 O(1) pure helpers) --- */
uint32_t fb_media_uc_buf_size_u32(uint32_t file_size, uint32_t max_buf);
int64_t fb_media_uc_neg_cache_expiry(int64_t now_sec, int64_t dur_sec, int64_t max_dur_sec);
int64_t fb_media_uc_max_expiry(int64_t cur, int64_t next);
int32_t fb_media_uc_first_prefix_count(int32_t num_prefixes);
int32_t fb_media_uc_last_prefix_start(int32_t num_prefixes);
uint64_t fb_media_ca_thread_limit(uint64_t max_conn, uint64_t k_max);
uint32_t fb_media_ca_max_action(uint32_t cur, uint32_t next);
double fb_media_ml_nonneg_ms(double ms);
int32_t fb_media_rfp_clamp_font_vis(int32_t level, int32_t lo, int32_t hi);
int32_t fb_media_rfp_max_ver(int32_t user_val, int32_t default_val);
uint8_t fb_media_rfp_clamp_noise_count(uint8_t rnd3);
int32_t fb_media_term_crash_ticks(int32_t crash_after_ms, int32_t interval_ms);
int32_t fb_media_cr_dec_point_floor(int32_t point);
uint32_t fb_media_uri_copy_chunk(uint32_t count, uint32_t chunk_size);
int32_t fb_media_uri_leaf_remaining(int32_t rem);
uint64_t fb_media_uri_max_ext_bytes(uint64_t ext_bytes, uint64_t k_files_len);
int32_t fb_media_places_is_query_ws(uint16_t ch);
int32_t fb_media_tel_is_expired_event(uint32_t id, uint32_t expired_id);

/* GARGO Wave 27 (xpcom/io, xpcom/ds, xpcom/base, intl/uconv): */
uint32_t fb_xpcom_fixedbuf_status_rv(uint8_t is_closed, uint32_t closed_rv);
uint8_t fb_xpcom_fixedbuf_is_writing(uint8_t is_writing);
uint8_t fb_xpcom_fixedbuf_is_closed(uint8_t is_closed);
uint64_t fb_xpcom_fixedbuf_add_offset(uint64_t offset, uint32_t written);
uint8_t fb_xpcom_fixedbuf_need_zero_ret(uint32_t a_count, uint64_t length, uint64_t offset);
uint8_t fb_xpcom_ini_has_null_pair(uint8_t a, uint8_t b);
uint8_t fb_xpcom_ini_has_null_triple(uint8_t a, uint8_t b, uint8_t c);
uint8_t fb_xpcom_ini_should_free(uint8_t failed);
uint8_t fb_xpcom_ini_has_file(uint8_t has_file);
uint8_t fb_xpcom_t2su_can_fast_ascii(uint8_t is_stateful, uint8_t is_ascii);
uint8_t fb_xpcom_t2su_can_fast_utf8(uint8_t is_stateful, uint8_t is_utf8);
uint8_t fb_xpcom_t2su_has_encoding(uint8_t has_enc);
uint32_t fb_xpcom_t2su_more_input_rv(uint32_t rv, uint32_t more_rv, uint32_t err_rv);
uint8_t fb_xpcom_t2su_should_escape(uint8_t dont_escape);
uint8_t fb_xpcom_memwatch_unload_action(uint32_t rv, uint32_t ok_rv, uint32_t unavail_rv, uint32_t abort_rv);
uint8_t fb_xpcom_memwatch_already_init(uint8_t has_obs);
uint8_t fb_xpcom_memwatch_need_ts(uint8_t is_null);
uint8_t fb_xpcom_memwatch_has_singleton(uint8_t has_s);
uint8_t fb_xpcom_memwatch_is_topic_ok(uint8_t topic_id);
uint8_t fb_xpcom_psi_quad_nonneg(float a, float b, float c, float d);
uint8_t fb_xpcom_psi_scan_ok(int32_t count);
uint32_t fb_xpcom_psi_high_interval_ms(void);
uint32_t fb_xpcom_psi_low_interval_ms(void);
uint8_t fb_xpcom_appdir_has_prop(uint8_t has_prop);
uint8_t fb_xpcom_appdir_has_result(uint8_t has_file, uint8_t ok);
uint8_t fb_xpcom_appdir_has_bin_dir(uint8_t has_dir);
uint8_t fb_xpcom_appdir_is_valid_id(uint8_t prop_id);
uint8_t fb_xpcom_lfile_has_arg(uint8_t has_file);
uint8_t fb_xpcom_lfile_is_empty(uint8_t is_empty);
uint8_t fb_xpcom_lfile_is_dot_char(uint8_t ch);

/* --- GARGO Media/Toolkit/Docshell Wave 30 (24 O(1) pure helpers) --- */
int32_t fb_media_bcwp_is_start_doc(uint32_t flags, uint32_t start_mask);
int32_t fb_media_bcwp_is_stop_win(uint32_t flags, uint32_t stop_mask);
int32_t fb_media_bcwp_is_redirect(uint32_t flags, uint32_t redir_mask);
int32_t fb_media_prefetch_doc_action(uint32_t flags, uint32_t doc_mask, uint32_t stop_mask, uint32_t start_mask);
int32_t fb_media_prefetch_need_len(int64_t bytes_read, uint32_t status, uint32_t ok_status);
int32_t fb_media_statf_is_start_doc(uint32_t flags, uint32_t start_mask, uint32_t doc_mask);
int32_t fb_media_statf_should_reset(int32_t is_loading_doc, int32_t is_top_level);
int32_t fb_media_statf_should_notify(int32_t disable_filters, uint32_t flags, uint32_t net_mask, uint32_t redir_mask);
int32_t fb_media_statf_state_kind(uint32_t flags, uint32_t start_mask, uint32_t stop_mask);
int32_t fb_media_statf_progress_invalid(int64_t cur, int64_t max_val);
int32_t fb_media_statf_progress_pct(int64_t cur, int64_t max_val);
int32_t fb_media_statf_pct_advanced(int32_t pct, int32_t cur_pct);
int32_t fb_media_btp_is_win_stop(uint32_t flags, uint32_t stop_mask, uint32_t win_mask);
int32_t fb_media_btp_is_restoring(uint32_t flags, uint32_t restore_mask);
int32_t fb_media_fav_is_cached(uint32_t status, uint32_t cached_mask);
uint32_t fb_media_fav_mark_saved(uint32_t status, uint32_t cached_mask, uint32_t saved_mask);
uint32_t fb_media_fav_mark_assoc(uint32_t status, uint32_t assoc_mask);
int32_t fb_media_sf_can_suspend(uint32_t state, uint32_t xfer_state);
int32_t fb_media_sf_can_resume(uint32_t state, uint32_t susp_state);
int32_t fb_media_sf_disc_action(uint32_t state, uint32_t susp_state, uint32_t xfer_state);
int32_t fb_media_sf_is_not_closed(uint32_t state, uint32_t closed_state);
int32_t fb_media_sf_need_emit_stop(int32_t received_stop, int32_t sent_stop);
int32_t fb_media_sf_need_rm_req(int32_t has_lg, int32_t disconnected);
int32_t fb_media_uc_is_cap_err(int32_t rc, int32_t err_full, int32_t err_nomem);

/* GARGO Wave 28 (xpcom/base, intl/lwbrk, intl/locale, xpcom/ds): */
uint8_t fb_xpcom_shutdown_is_normal_mode(uint32_t mode, uint32_t normal_mode);
uint8_t fb_xpcom_shutdown_is_restart_mode(uint32_t mode, uint32_t restart_mode);
uint8_t fb_xpcom_shutdown_is_impending(uint8_t flag);
uint8_t fb_xpcom_shutdown_has_env(uint8_t has_env);
uint8_t fb_xpcom_logpw_is_cfg_file(uint32_t cfg_id);
uint8_t fb_xpcom_logpw_is_cfg_ts(uint32_t cfg_id);
uint8_t fb_xpcom_logpw_is_cfg_sync(uint32_t cfg_id);
uint8_t fb_xpcom_logpw_is_cfg_stacks(uint32_t cfg_id);
uint8_t fb_xpcom_logpw_need_clear_file(uint8_t failed, uint8_t is_empty);
uint8_t fb_xpcom_logpw_can_obs_startup(uint8_t has_obs, uint8_t is_parent);
uint8_t fb_xpcom_seg_is_neg_pos(int32_t next_pos);
uint8_t fb_xpcom_seg_is_zero_pos(int32_t next_pos);
uint8_t fb_xpcom_seg_already_at_or_past(uint32_t m_pos, uint32_t a_pos);
uint8_t fb_xpcom_seg_is_before_pos(uint32_t a_pos, uint32_t m_pos);
uint8_t fb_xpcom_seg_at_start(uint32_t m_pos);
uint8_t fb_xpcom_seg_can_check_surrogate(uint32_t m_pos);
uint8_t fb_xpcom_dtfmt_has_locale(uint8_t has_loc);
uint8_t fb_xpcom_dtfmt_both_nothing(uint8_t date_none, uint8_t time_none);
uint8_t fb_xpcom_dtfmt_cache_full(uint8_t has_cache, uint32_t count, uint32_t max_count);
int32_t fb_xpcom_dtfmt_init_len(void);
int32_t fb_xpcom_dtfmt_map_pref_style(uint8_t style_code, int32_t none_style, int32_t long_style, int32_t short_style);
uint8_t fb_xpcom_dtfmt_has_time_params(uint8_t has_tp);
uint8_t fb_xpcom_tok_has_input(uint8_t has_in);
uint8_t fb_xpcom_tok_type_matches(uint32_t expected, uint32_t actual);
uint8_t fb_xpcom_tok_is_eof_type(uint32_t actual, uint32_t eof_type);
uint8_t fb_xpcom_tok_skip_eol(uint8_t include_nl, uint8_t dont_include);
uint8_t fb_xpcom_tok_has_classifier(uint8_t has_fn);
uint8_t fb_xpcom_tok_can_read_char(uint8_t has_in, uint8_t at_end);
uint8_t fb_xpcom_tok_phrase_step_eq(uint8_t type_eq, uint8_t frag_eq);
uint8_t fb_xpcom_tok_is_at_end(uint8_t at_end);

/* --- GARGO Media/Toolkit/Docshell Wave 31 (15 O(1) pure helpers) --- */
uint32_t fb_media_preload_add_bg(uint32_t load_flags, uint32_t bg_mask);
int32_t fb_media_preload_has_bg(uint32_t load_flags, uint32_t bg_mask);
uint32_t fb_media_preload_clear_bg(uint32_t load_flags, uint32_t bg_mask);
uint32_t fb_media_picon_add_replace(uint32_t load_flags, uint32_t replace_mask);
uint32_t fb_media_cfav_add_replace(uint32_t load_flags, uint32_t replace_mask);
int32_t fb_media_cmdline_is_abort(uint32_t rv, uint32_t abort_rv);
int32_t fb_media_qs_skip_domain_err(uint32_t rv, uint32_t ip_rv, uint32_t insuff_rv);
int32_t fb_media_wasm_is_bad_sig(uint32_t rv, uint32_t bad_sig_rv);
int32_t fb_media_cconn_is_closed(uint32_t state, uint32_t closed_state);
int32_t fb_media_wctx_idx_in_bounds(uint32_t idx, uint32_t len);
int32_t fb_media_wctx_has_user_act(uint32_t state, uint32_t none_state);
int32_t fb_media_wctx_has_hist_act(uint64_t hist_act, uint64_t last_act);
int32_t fb_media_cbn_has_class_flag(uint32_t flags, uint32_t mask);
int32_t fb_media_ds_rv_eq(uint32_t a, uint32_t b);
int32_t fb_media_rep_rv_eq(uint32_t a, uint32_t b);

/* GARGO Wave 29 (parser/htmlparser, xpcom/io): */
uint8_t fb_xpcom_elem_is_non_container(uint8_t is_html, uint8_t is_container);
uint8_t fb_xpcom_elem_tag_eq(uint32_t a, uint32_t b);
uint32_t fb_xpcom_htmltags_max_len(void);
uint8_t fb_xpcom_htmltags_len_too_long(uint32_t len, uint32_t max_len);
uint8_t fb_xpcom_htmltags_is_first_addref(int32_t prev_count);
uint8_t fb_xpcom_htmltags_is_last_release(int32_t new_count);
uint8_t fb_xpcom_scan_lower_prio(int32_t src, int32_t cur);
uint8_t fb_xpcom_scan_charset_same(uint8_t not_empty, uint8_t equals);
uint8_t fb_xpcom_scan_has_buf(uint8_t has_buf);
uint8_t fb_xpcom_scan_is_valid_int(uint8_t is_valid);
uint8_t fb_xpcom_scan_need_xml_illegal(uint32_t res, uint32_t input_empty);
uint8_t fb_xpcom_scan_has_decoder(uint8_t has_dec);
uint16_t fb_xpcom_scan_xml_illegal_u16(void);
uint8_t fb_xpcom_sstr_has_buf(uint8_t has_buf);
uint8_t fb_xpcom_sstr_same_buf(uint8_t same);
uint8_t fb_xpcom_sstr_is_head(uint8_t is_head);
uint8_t fb_xpcom_sstr_can_discard(uint8_t is_empty, uint8_t in_use);
uint8_t fb_xpcom_sstr_at_end(uint8_t same_end);
uint8_t fb_xpcom_sstr_at_start(uint8_t same_start);
uint64_t fb_xpcom_sstr_add_len(uint64_t cur_len, uint64_t delta);
uint8_t fb_xpcom_ppipe_valid_buf_size(uint32_t buf_size);
uint32_t fb_xpcom_ppipe_close_status(uint8_t ok, uint32_t status, uint32_t closed_rv);
uint8_t fb_xpcom_ppipe_has_pending(uint8_t has_p);
uint8_t fb_xpcom_ppipe_is_failed(uint8_t failed);
uint8_t fb_xpcom_ppipe_has_callback(uint8_t has_cb);
uint8_t fb_xpcom_ppipe_has_target(uint8_t has_t);
uint8_t fb_xpcom_ppipe_skip_advance(uint8_t closing, uint8_t has_handle, uint8_t failed);
uint8_t fb_xpcom_ppipe_busy_or_avail(uint8_t has_pending, uint32_t avail);
uint8_t fb_xpcom_ppipe_can_close(uint8_t internal, uint8_t processing);
uint8_t fb_xpcom_ppipe_is_not_io_thread(uint8_t on_io);

/* GARGO Wave 30 (intl/strres, xpcom/base, parser/htmlparser): */
uint8_t fb_xpcom_sbund_is_unshared(uint32_t refcnt);
uint8_t fb_xpcom_sbund_is_init(uint8_t has_map, uint8_t has_handle);
uint8_t fb_xpcom_sbund_has_handle(uint8_t has_handle);
uint8_t fb_xpcom_sbund_has_map(uint8_t has_map);
uint64_t fb_xpcom_sbund_size_or_zero(uint8_t is_unshared, uint64_t size);
uint32_t fb_xpcom_sbund_content_max_len(void);
uint32_t fb_xpcom_memtel_interval_s(void);
uint32_t fb_xpcom_memtel_cooldown_s(void);
uint32_t fb_xpcom_memtel_window_events(void);
uint32_t fb_xpcom_memtel_window_s(void);
uint8_t fb_xpcom_memtel_can_run(uint8_t can_run);
uint8_t fb_xpcom_memtel_content_blocked(uint8_t is_content, uint8_t can_record);
uint8_t fb_xpcom_memtel_has_instance(uint8_t has_inst);
uint8_t fb_xpcom_memtel_has_timer(uint8_t has_t);
uint32_t fb_xpcom_parser_flag_pending(void);
uint32_t fb_xpcom_parser_flag_can_tok(void);
uint8_t fb_xpcom_parser_is_pending(uint32_t flags);
uint32_t fb_xpcom_parser_set_pending(uint32_t flags);
uint8_t fb_xpcom_parser_has_ctx(uint8_t has_ctx);
uint8_t fb_xpcom_parser_has_sink(uint8_t has_sink);
uint8_t fb_xpcom_parser_cmd_id(uint8_t is_view_src, uint8_t is_view_frag);
uint8_t fb_xpcom_parser_dispatch_failed(uint8_t failed);
uint16_t fb_xpcom_expat_max_tree_depth(void);
uint16_t fb_xpcom_expat_sep_char(void);
uint8_t fb_xpcom_expat_standalone_valid(int32_t s);
uint8_t fb_xpcom_expat_enum_in_range(uint32_t val, uint32_t lo, uint32_t hi);
uint8_t fb_xpcom_expat_has_internal_subset(int32_t v);
uint32_t fb_xpcom_expat_chunk_len_release(void);
uint32_t fb_xpcom_expat_chunk_len_debug(void);
uint8_t fb_xpcom_expat_is_depth_ok(uint16_t depth, uint16_t max_depth);

/* --- GARGO Media/Toolkit/Docshell Wave 32 (11 O(1) pure helpers) --- */
int32_t fb_media_sfc_suspend_action(uint32_t state, uint32_t next, uint32_t xfer, uint32_t suspending, uint32_t resuming, uint32_t susp);
int32_t fb_media_sfc_resume_action(uint32_t state, uint32_t next, uint32_t susp, uint32_t suspending, uint32_t resuming, uint32_t xfer);
int32_t fb_media_sfc_disc_action(uint32_t state, uint32_t next, uint32_t susp, uint32_t xfer, uint32_t fin, uint32_t suspending, uint32_t resuming, uint32_t disc, uint32_t disconn);
int32_t fb_media_sfc_close_action(uint32_t state, uint32_t susp, uint32_t xfer, uint32_t fin, uint32_t suspending, uint32_t resuming, uint32_t closing, uint32_t closed);
int32_t fb_media_sfc_should_stop(int32_t recv_stop, int32_t buf_empty);
int32_t fb_media_urldec_fatal_err(uint32_t rv, uint32_t ip_rv, uint32_t insuff_rv);
int32_t fb_media_urldec_has_query(int32_t query_begins);
int32_t fb_media_proflock_has_siginfo(uint32_t sa_flags, uint32_t siginfo_flag);
int32_t fb_media_ehap_no_disp(int32_t hdr_empty, uint32_t disp, uint32_t max_u32);
int32_t fb_media_proc_has_fields(int32_t nread, int32_t max_field);
uint64_t fb_media_proc_rss_bytes(uint64_t resident, uint64_t shared, uint64_t page_size);

/* GARGO Wave 31 (xpcom/base): */
int32_t fb_xpcom_memrep_max_statm_field(void);
uint8_t fb_xpcom_memrep_statm_ok(int32_t nread, int32_t max_field);
uint64_t fb_xpcom_memrep_bytes_from_pages(uint64_t pages, uint64_t page_size);
int64_t fb_xpcom_memrep_add_i64(int64_t a, int64_t b);
uint64_t fb_xpcom_memrep_kb_to_bytes(uint64_t clean_kb, uint64_t dirty_kb);
uint8_t fb_xpcom_memrep_smaps_valid(uint8_t read_failed, uint8_t have_clean, uint8_t have_dirty);
uint8_t fb_xpcom_memrep_is_self_pid(int32_t pid);
uint8_t fb_xpcom_memrep_has_file(uint8_t has_f);
uint64_t fb_xpcom_memrep_mallinfo_total(uint64_t hblkhd, uint64_t uordblks);
uint8_t fb_xpcom_memrep_scan1_ok(int32_t nread);
uint8_t fb_xpcom_sysinfo_file_open(uint8_t is_open);
uint8_t fb_xpcom_sysinfo_has_more(uint8_t has_more);
uint8_t fb_xpcom_sysinfo_umask_nonzero(uint32_t umask);
uint8_t fb_xpcom_sysinfo_is_cache_l2(uint32_t level);
uint8_t fb_xpcom_sysinfo_is_cache_l3(uint32_t level);
uint32_t fb_xpcom_sysinfo_kb_from_bytes(uint64_t bytes);
uint32_t fb_xpcom_sysinfo_prefix_len(void);
uint8_t fb_xpcom_sysinfo_is_backslash_u16(uint16_t ch);
uint8_t fb_xpcom_sysinfo_is_colon_u8(uint8_t ch);
uint8_t fb_xpcom_sysinfo_is_valid_handle(uint8_t is_valid);
int64_t fb_xpcom_ccjsr_slice_millis(void);
uint8_t fb_xpcom_ccjsr_skip_gray(uint8_t is_gray, uint8_t want_all);
uint8_t fb_xpcom_ccjsr_is_cc_trace(uint8_t is_cc);
uint8_t fb_xpcom_ccjsr_skip_weak_entry(uint8_t key_skip, uint8_t val_skip);
uint8_t fb_xpcom_ccjsr_need_delegate_note(uint8_t traced_any, uint8_t key_gray, uint8_t has_del);
uint8_t fb_xpcom_ccjsr_is_val_skip(uint8_t has_val, uint8_t val_gray, uint8_t is_str);
uint8_t fb_xpcom_ccjsr_is_key_skip(uint8_t has_key, uint8_t key_gray, uint8_t want_all);
uint8_t fb_xpcom_ccjsr_can_trace_val(uint8_t has_val, uint8_t is_str);
uint8_t fb_xpcom_ccjsr_has_key(uint8_t has_key);
uint32_t fb_xpcom_ccjsr_def_fin_cap(void);
uint8_t fb_xpcom_trc_have_leaks(uint64_t creates, uint64_t destroys);
int64_t fb_xpcom_trc_num_leaked(uint64_t creates, uint64_t destroys);
uint32_t fb_xpcom_trc_bad_tls_idx(void);
uint8_t fb_xpcom_trc_has_cc_ctx(uint8_t has_ctx);
uint8_t fb_xpcom_trc_is_cu_init(uint8_t is_init);
uint8_t fb_xpcom_trc_has_cx(uint8_t has_cx);
uint32_t fb_xpcom_trc_log_none(void);
uint32_t fb_xpcom_trc_log_bloat(void);
uint32_t fb_xpcom_trc_log_full(void);
int64_t fb_xpcom_trc_next_serial(int64_t cur);

/* --- GARGO Media/Toolkit/Docshell Wave 33 (13 O(1) pure helpers) --- */
int32_t fb_media_sa_is_priv_reason(uint32_t reason, uint32_t priv_reason);
int32_t fb_media_sa_is_api_reason(uint32_t reason, uint32_t api_reason);
int32_t fb_media_sa_is_cookie_deny(uint32_t perm, uint32_t deny_perm);
int32_t fb_media_btpg_is_bounce_tracker(uint32_t entry_type, uint32_t bt_type);
int32_t fb_media_hwi_same_progress(int32_t prog, int32_t last_prog);
int32_t fb_media_exel_has_api_obj(uint32_t obj_type, uint32_t none_type);
int32_t fb_media_exel_is_send_resp(uint32_t cb_type, uint32_t send_resp_type);
int32_t fb_media_exreq_is_async_call(uint32_t req_type, uint32_t async_type);
int32_t fb_media_exreq_is_cloned_err(uint32_t tag, uint32_t err_tag);
int32_t fb_media_exbr_dec_is_zero(uint64_t val);
int32_t fb_media_wbf_no_ranges(uint32_t range_count);
int32_t fb_media_taf_has_offset(uint32_t start_offset);
int32_t fb_media_rem_should_stop(uint32_t rv, uint32_t not_avail_rv);

/* GARGO Wave 32 (xpcom/base, xpcom/io, xpcom/ds): */
uint32_t fb_xpcom_cc_nursery_cap(void);
uint8_t fb_xpcom_cc_nursery_full(uint32_t count, uint32_t cap);
uint32_t fb_xpcom_cc_nursery_next_count(uint32_t count);
uint8_t fb_xpcom_cc_nursery_enabled(uint8_t flag);
uint8_t fb_xpcom_cc_color_black(void);
uint8_t fb_xpcom_cc_color_white(void);
uint8_t fb_xpcom_cc_color_grey(void);
uint8_t fb_xpcom_cc_color_purple(void);
uint8_t fb_xpcom_cc_has_participant(uint8_t has_p);
uint8_t fb_xpcom_cc_is_zero_refcnt(uint32_t refcnt);
uint8_t fb_xpcom_ccjsc_has_cx(uint8_t has_cx);
uint8_t fb_xpcom_ccjsc_has_sched_state(uint8_t has_s);
uint8_t fb_xpcom_ccjsc_is_zero_sched(uint64_t count);
uint8_t fb_xpcom_ccjsc_has_owning_thread(uint8_t has_t);
uint8_t fb_xpcom_ccjsc_is_not_obj(uint8_t is_obj);
uint8_t fb_xpcom_ccjsc_is_not_null_undef(uint8_t is_nu);
uint32_t fb_xpcom_ccjsc_base_depth_main(void);
uint32_t fb_xpcom_ccjsc_base_depth_worker(void);
uint8_t fb_xpcom_ccjsc_has_microtasks(uint8_t has_mt);
uint64_t fb_xpcom_ccjsc_size_excl_this(void);
uint8_t fb_xpcom_mux2_is_closed(uint32_t rv, uint32_t closed_rv);
uint8_t fb_xpcom_mux2_has_seekable(uint8_t has_s);
uint8_t fb_xpcom_mux2_has_stream_data(uint8_t has_d);
uint8_t fb_xpcom_mux2_is_cur_stream(uint32_t cur, uint32_t idx);
uint8_t fb_xpcom_mux2_is_async(uint8_t has_a);
uint64_t fb_xpcom_mux2_add_avail(uint64_t avail, uint64_t stream_avail);
uint8_t fb_xpcom_mux2_is_zero_avail(uint64_t avail);
uint8_t fb_xpcom_mux2_is_status_failed(uint8_t failed);
uint32_t fb_xpcom_mux2_status_after_append(uint32_t cur_status, uint32_t closed_rv);
uint32_t fb_xpcom_mux2_update_close_rv(uint32_t cur_rv, uint32_t next_rv, uint8_t next_failed);
uint8_t fb_xpcom_var2_str2d_failed(uint8_t same_ptr);
uint8_t fb_xpcom_var2_has_chars(uint8_t has_p);
uint8_t fb_xpcom_var2_is_bad_num_class(int32_t num_class);
uint8_t fb_xpcom_var2_has_array_val(uint8_t has_v);
uint8_t fb_xpcom_var2_has_array_count(uint32_t count);
uint8_t fb_xpcom_var2_type_is_array(uint16_t actual, uint16_t expected);
uint8_t fb_xpcom_var2_has_elem(uint8_t has_p);
uint8_t fb_xpcom_var2_is_failed(uint8_t failed);
uint32_t fb_xpcom_var2_dec_count(uint32_t count);
uint8_t fb_xpcom_var2_is_int_class(int32_t num_class);

/* --- GARGO Media/Toolkit/Docshell Wave 34 (15 O(1) pure helpers) --- */
int32_t fb_media_spref_invalid_bool(uint32_t pref, uint32_t num_bool_prefs);
int32_t fb_media_dap_sec_failed(int32_t status, int32_t sec_ok);
int32_t fb_media_upddrv_read_empty(int32_t n);
int32_t fb_media_upddrv_is_running(int64_t exited);
int32_t fb_media_upddrv_is_wait_err(int64_t exited);
int32_t fb_media_updsync_is_default_proc(uint32_t proc_type, uint32_t default_type);
int32_t fb_media_updsync_has_lock(uint64_t lock_val, uint64_t err_val);
double fb_media_cubeb_max_coef(double cur, double sum);
double fb_media_cubeb_max_val(uint32_t fmt, uint32_t s16_fmt, double int_max);
int32_t fb_media_cubeb_need_norm(double max_coef, double max_val);
int32_t fb_media_cubeb_is_float32(uint32_t fmt, uint32_t f32_fmt);
uint32_t fb_media_cubeb_min_buf_frames(uint32_t sample_rate);
int32_t fb_media_cubeb_is_draining(int64_t got, int64_t needed);
int32_t fb_media_cubeb_is_neg_frames(int64_t got);
int32_t fb_media_cubeb_no_resampled(uint32_t count);

/* GARGO Wave 33 (xpcom/io, xpcom/ds): */
uint8_t fb_xpcom_binstream_has_out(uint8_t has_out);
uint8_t fb_xpcom_binstream_cid_serializable(uint8_t has_mod, uint8_t is_ser);
uint8_t fb_xpcom_binstream_write_failed(uint8_t failed);
uint8_t fb_xpcom_binstream_bool_to_u8(uint8_t b);
uint32_t fb_xpcom_binstream_size_u8(void);
uint32_t fb_xpcom_binstream_size_u16(void);
uint32_t fb_xpcom_binstream_size_u32(void);
uint32_t fb_xpcom_binstream_size_u64(void);
uint8_t fb_xpcom_binstream_is_exact_u64(uint32_t written);
uint8_t fb_xpcom_binstream_has_arg(uint8_t has_arg);
uint8_t fb_xpcom_stst_has_segbuf(uint8_t has_buf);
uint8_t fb_xpcom_stst_has_out_ptr(uint8_t has_p);
uint8_t fb_xpcom_stst_write_in_progress(uint8_t in_prog);
uint8_t fb_xpcom_stst_has_borrows(uint32_t borrows);
uint8_t fb_xpcom_stst_can_shrink_last(int32_t seg_off, uint32_t borrows);
uint8_t fb_xpcom_stst_is_full(uint32_t logical_len, uint32_t max_len);
uint32_t fb_xpcom_stst_status_rv(uint8_t has_buf, uint32_t uninit_rv);
uint8_t fb_xpcom_stst_is_first_seg(int32_t seg_count);
uint8_t fb_xpcom_stst_has_seg_space(uint32_t avail);
uint32_t fb_xpcom_stst_bytes_written(uint32_t a_count, uint32_t remaining);
uint32_t fb_xpcom_props_state_await_key(void);
uint32_t fb_xpcom_props_state_key(void);
uint32_t fb_xpcom_props_state_await_val(void);
uint32_t fb_xpcom_props_state_val(void);
uint32_t fb_xpcom_props_state_comment(void);
uint32_t fb_xpcom_props_spec_none(void);
uint8_t fb_xpcom_props_is_backslash_u16(uint16_t ch);
uint8_t fb_xpcom_props_is_lf_u16(uint16_t ch);
uint8_t fb_xpcom_props_is_cr_u16(uint16_t ch);
uint8_t fb_xpcom_props_is_space_or_tab_u16(uint16_t ch);
uint8_t fb_xpcom_obs2_has_list(uint8_t has_l);
uint8_t fb_xpcom_obs2_is_weak(uint8_t is_w);
uint8_t fb_xpcom_obs2_is_shutting_down(uint8_t sd);
uint32_t fb_xpcom_obs2_valid_call_rv(uint8_t sd, uint32_t err_rv);
uint64_t fb_xpcom_obs2_inc_count(uint64_t n);
uint64_t fb_xpcom_obs2_add_count(uint64_t total, uint64_t delta);
uint8_t fb_xpcom_obs2_is_necko_child(uint8_t is_child);
uint8_t fb_xpcom_obs2_should_filter(uint8_t is_child, uint8_t allowed);
uint8_t fb_xpcom_obs2_has_suspects(uint64_t count);
uint8_t fb_xpcom_obs2_is_empty_topic(uint32_t len);

/* --- GARGO Media/Toolkit/Docshell Wave 35 (40 O(1) pure helpers — 501 total!) --- */
uint32_t fb_media_cubeb_layout_check(uint32_t layout, uint32_t channels, uint32_t undef, uint32_t mono, uint32_t stereo);
int32_t fb_media_cubeb_even_pair(uint32_t layout, uint32_t pair_mask);
int32_t fb_media_cubeb_ch_too_many(uint32_t nb_ch, uint32_t max_ch);
int32_t fb_media_cubeb_has_shared_ch(uint32_t in_l, uint32_t out_l, uint32_t bit);
uint32_t fb_media_cubeb_unaccounted(uint32_t in_l, uint32_t out_l);
int32_t fb_media_cubeb_has_ch_bit(uint32_t layout, uint32_t mask);
int32_t fb_media_cubeb_layout_has_all(uint32_t layout, uint32_t mask);
int32_t fb_media_cubeb_matrix_oob(uint32_t i, uint32_t j, uint32_t max_i, uint32_t max_j);
int32_t fb_media_cubeb_is_s16(uint32_t fmt, uint32_t s16_fmt);
int32_t fb_media_cubeb_s16_abs(int32_t v);
int32_t fb_media_cubeb_s16_maxsum(int32_t cur, int32_t sum);
int32_t fb_media_cubeb_will_clip(int32_t maxsum);
int32_t fb_media_cubeb_can_pad_ch(uint32_t in_ch, uint32_t out_ch);
int32_t fb_media_cubeb_is_mono_upmix(uint32_t in_ch, uint32_t out_ch);
int32_t fb_media_cubeb_mix_empty(uint64_t frames, uint32_t out_ch);
int32_t fb_media_cubeb_in_buf_short(uint64_t cur_len, uint64_t need_len);
int32_t fb_media_cubeb_trim_in_frames(int64_t count, int64_t out_frames);
int32_t fb_media_cubeb_need_silence(uint32_t avail, uint32_t need);
uint32_t fb_media_cubeb_silence_frames(uint32_t avail, uint32_t need);
int32_t fb_media_cubeb_should_drop(uint32_t avail, uint32_t to_keep);
uint32_t fb_media_cubeb_drop_frames(uint32_t avail, uint32_t to_keep);
uint64_t fb_media_cr_concat_len(uint64_t append_len, uint64_t cap);
int32_t fb_media_cr_fd_invalid(int32_t fd);
int32_t fb_media_cr_read_eof(int32_t r);
int32_t fb_media_cr_read_err(int32_t r);
int32_t fb_media_cr_write_pos(int32_t w);
int32_t fb_media_cr_not_eintr(int32_t err, int32_t eintr);
int32_t fb_media_cr_buf_full(uint64_t pos, uint64_t cap);
int32_t fb_media_cr_buf_has_data(uint64_t pos);
int32_t fb_media_cr_write_err_i64(int64_t w);
int32_t fb_media_cr_is_eagain(int32_t err, int32_t eagain);
int32_t fb_media_cr_is_retry_err(int32_t err, int32_t eagain, int32_t eintr);
int32_t fb_media_cr_fd_is_m1(int32_t fd);
int32_t fb_media_cr_meminfo_full(uint64_t len, uint64_t cap);
int32_t fb_media_cr_bytes_nonzero(int64_t n);
int32_t fb_media_cr_idx_nonzero(uint64_t i);
int32_t fb_media_cr_is_dot_u16(uint16_t ch);
int32_t fb_media_cr_end_or_full(uint8_t ch, uint64_t pos, uint64_t max_pos);
int32_t fb_media_cr_byte_neq(uint8_t a, uint8_t b);
int32_t fb_media_cr_has_remaining(uint64_t len);

/* GARGO Wave 34 (xpcom/io, xpcom/ds): */
uint8_t fb_xpcom_sutil_has_cb(uint8_t has_cb);
uint8_t fb_xpcom_sutil_has_stream(uint8_t has_s);
uint8_t fb_xpcom_sutil_need_proxy_rel(uint8_t failed, uint8_t on_current);
uint8_t fb_xpcom_sutil_has_event(uint8_t has_ev);
uint8_t fb_xpcom_sutil_dispatch_failed(uint8_t failed);
uint8_t fb_xpcom_sutil_has_target(uint8_t has_t);
uint8_t fb_xpcom_sutil_is_prio_eq(uint32_t a, uint32_t b);
uint8_t fb_xpcom_sutil_can_invoke_cb(uint8_t has_cb, uint8_t has_stream);
uint8_t fb_xpcom_sutil_is_event_failed(uint8_t failed);
uint8_t fb_xpcom_sutil_has_out_cb(uint8_t has_cb);
uint16_t fb_xpcom_sins_type_cstring(void);
uint8_t fb_xpcom_sins_has_source(uint8_t has_s);
uint8_t fb_xpcom_sins_is_closed(uint8_t has_s);
uint64_t fb_xpcom_sins_len_or_zero(uint8_t has_s, uint64_t len);
uint8_t fb_xpcom_sins_has_data(uint8_t has_d);
uint8_t fb_xpcom_sins_assign_ok(uint8_t ok);
uint8_t fb_xpcom_sins_append_ok(uint8_t ok);
uint64_t fb_xpcom_sins_init_offset(void);
uint32_t fb_xpcom_sins_closed_rv(uint8_t is_closed, uint32_t closed_rv);
uint32_t fb_xpcom_sins_valid_arg_rv(uint8_t has_d, uint32_t invalid_rv);
uint32_t fb_xpcom_ucis_buf_size(void);
uint8_t fb_xpcom_ucis_is_eof(uint32_t pos, uint32_t len);
uint8_t fb_xpcom_ucis_zero_early_ret(uint32_t amount, uint32_t pos, uint32_t len);
uint32_t fb_xpcom_ucis_add_pos(uint32_t pos, uint32_t amount);
uint32_t fb_xpcom_ucis_add_written(uint32_t total, uint32_t written);
uint32_t fb_xpcom_ucis_sub_count(uint32_t count, uint32_t written);
uint8_t fb_xpcom_ucis_has_count(uint32_t count);
uint8_t fb_xpcom_ucis_writer_failed(uint8_t failed);
uint32_t fb_xpcom_ucis_close_pos(uint32_t len);
uint8_t fb_xpcom_ucis_init_failed(uint8_t failed);
uint8_t fb_xpcom_atom2_is_ascii_code(uint16_t ch);
uint8_t fb_xpcom_atom2_has_buffer(uint8_t has_b);
uint8_t fb_xpcom_atom2_is_static(uint8_t is_s);
uint8_t fb_xpcom_atom2_is_dynamic(uint8_t is_d);
uint64_t fb_xpcom_atom2_add_dyn_size(uint64_t total, uint64_t delta);
uint8_t fb_xpcom_atom2_has_utf8(uint8_t has_u8);
uint8_t fb_xpcom_atom2_cmp_ok_no_err(int32_t cmp, uint8_t had_err);
uint8_t fb_xpcom_atom2_hash_eq(uint32_t h1, uint32_t h2);
uint8_t fb_xpcom_atom2_cache_match(uint8_t hash_eq, uint8_t key_eq);
uint32_t fb_xpcom_atom2_init_refcnt(void);

/* --- GARGO Media/Toolkit/Docshell Wave 36 (24 O(1) pure helpers — 525 total!) --- */
float fb_media_jack_clamp_f32(float v);
int16_t fb_media_jack_f32_to_s16(float v);
uint32_t fb_media_jack_max_latency(uint32_t cur, uint32_t port_lat);
uint32_t fb_media_jack_min_latency(uint32_t max_lat);
int32_t fb_media_jack_has_out(uint32_t devs, uint32_t out_mask);
int32_t fb_media_jack_has_in(uint32_t devs, uint32_t in_mask);
int32_t fb_media_jack_lock_ok(int32_t rc);
int32_t fb_media_jack_is_duplex(uint32_t devs, uint32_t duplex);
int32_t fb_media_jack_is_in_only(uint32_t devs, uint32_t in_only);
int32_t fb_media_jack_is_s16(uint32_t fmt, uint32_t s16_fmt);
int32_t fb_media_jack_is_f32(uint32_t fmt, uint32_t f32_fmt);
int32_t fb_media_jack_is_active(int32_t in_use, int32_t ports_ready);
int32_t fb_media_cr_mul_no_ovf(uint64_t num, uint64_t mult);
int32_t fb_media_cr_is_colon_u8(uint8_t ch);
int32_t fb_media_cr_is_space_u8(uint8_t ch);
int32_t fb_media_cr_is_digit_u8(uint8_t ch);
int32_t fb_media_cr_is_lf_u8(uint8_t ch);
int32_t fb_media_cr_has_annot(uint32_t annot, uint32_t count_annot);
int32_t fb_media_cr_spawn_failed(int32_t rv);
int32_t fb_media_cr_pid_is_err(int64_t pid);
int32_t fb_media_cr_pid_is_child(int64_t pid);
int32_t fb_media_cr_addr_nonzero(uint64_t addr);
int32_t fb_media_cr_addr_zero(uint64_t addr);
uint64_t fb_media_cr_time_since(uint64_t crash_t, uint64_t last_t);

/* GARGO Wave 35 (xpcom/io, xpcom/base, intl/locale): */
uint8_t fb_xpcom_dirsvc2_has_arg(uint8_t has);
uint8_t fb_xpcom_dirsvc2_has_service(uint8_t has);
uint8_t fb_xpcom_dirsvc2_need_cur_proc(uint8_t has);
uint8_t fb_xpcom_dirsvc2_create_has_out(uint8_t has);
uint8_t fb_xpcom_dirsvc2_create_has_svc(uint8_t has);
uint8_t fb_xpcom_dirsvc2_undef_has_prop(uint8_t has);
uint8_t fb_xpcom_dirsvc2_get_has_prop(uint8_t has);
uint8_t fb_xpcom_dirsvc2_set_has_prop(uint8_t has);
uint8_t fb_xpcom_dirsvc2_set_has_val(uint8_t has);
uint8_t fb_xpcom_dirsvc2_has_prop_arg(uint8_t has);
int32_t fb_xpcom_lfile2_headroom(int32_t limit, int32_t len);
int32_t fb_xpcom_lfile2_leaf_headroom(int32_t limit, int32_t len);
uint8_t fb_xpcom_lfile2_has_headroom(int32_t path_hr, int32_t leaf_hr);
uint8_t fb_xpcom_lfile2_is_not_found(int32_t pos, int32_t k_nf);
uint8_t fb_xpcom_lfile2_needs_trunc(int32_t path_hr, int32_t leaf_hr);
uint8_t fb_xpcom_lfile2_root_too_short(int32_t max_len);
uint8_t fb_xpcom_lfile2_empty_leaf(int32_t max_len, uint8_t suffix_empty);
uint8_t fb_xpcom_lfile2_is_root_nul(uint16_t ch);
uint8_t fb_xpcom_lfile2_is_sep(uint16_t ch, uint16_t sep);
uint8_t fb_xpcom_lfile2_rel_has_from(uint8_t has);
uint8_t fb_xpcom_dump2_pipe_fd_valid(int32_t fd);
uint8_t fb_xpcom_dump2_fd_is_uninit(int32_t fd);
uint8_t fb_xpcom_dump2_has_sig(uint8_t sig);
uint8_t fb_xpcom_dump2_has_singleton(uint8_t has);
uint8_t fb_xpcom_dump2_has_dir_path(uint32_t len);
uint8_t fb_xpcom_dump2_is_open_err(int32_t fd);
uint8_t fb_xpcom_dump2_is_read_err(int32_t nread);
uint8_t fb_xpcom_dump2_is_read_eof(int32_t nread);
uint8_t fb_xpcom_dump2_is_create_unique(uint32_t mode, uint32_t unique_mode);
uint8_t fb_xpcom_dump2_has_file_arg(uint8_t has);
uint8_t fb_xpcom_ospref2_has_instance(uint8_t has);
uint8_t fb_xpcom_ospref2_is_empty_locale(uint8_t empty);
uint8_t fb_xpcom_ospref2_is_valid_date_style(int32_t style);
uint8_t fb_xpcom_ospref2_is_both_none(int32_t date_s, int32_t time_s);
uint8_t fb_xpcom_ospref2_is_style_invalid(int32_t style, int32_t inv);
uint8_t fb_xpcom_ospref2_cache_full(uint32_t count, uint32_t max_cap);
uint8_t fb_xpcom_ospref2_has_override_both(uint8_t has_time, uint8_t has_date);
uint8_t fb_xpcom_ospref2_has_connector_tokens(int32_t pos0, int32_t pos1, int32_t k_nf);
uint8_t fb_xpcom_ospref2_is_hc_24_char(uint8_t ch);
uint8_t fb_xpcom_ospref2_is_hc_12_char(uint8_t ch);


/* === GARGO Media/Toolkit/Docshell Wave 37 (fb_media_*, 22 exports) === */
int32_t fb_media_jack_is_draining(int64_t done, int64_t needed);
int32_t fb_media_jack_is_stopped(int64_t done);
int32_t fb_media_jack_should_drain_stop(int64_t done, int64_t needed);
int32_t fb_media_jack_should_advance(int64_t done, int64_t needed);
int32_t fb_media_jack_is_stream_err(int64_t done, int64_t needed);
int32_t fb_media_jack_init_failed(int32_t r);
uint32_t fb_media_jack_latency_ms(uint32_t sample_rate);
int32_t fb_media_jack_out_only_params(int32_t has_out, int32_t has_in);
int32_t fb_media_jack_duplex_params(int32_t has_in, int32_t has_out);
int32_t fb_media_jack_in_only_params(int32_t has_in, int32_t has_out);
uint32_t fb_media_jack_bytes_per_frame(int32_t is_f32, uint32_t f32_sz, uint32_t s16_sz);
int32_t fb_media_jack_is_none_dev(uint32_t devs, uint32_t none_val);
int32_t fb_media_jack_is_out_only(uint32_t devs, uint32_t out_only_val);
int32_t fb_media_jack_skip_autoconnect(uint32_t prefs, uint32_t flag);
int32_t fb_media_jack_has_out_type(uint32_t mask, uint32_t out_bit);
int32_t fb_media_jack_has_in_type(uint32_t mask, uint32_t in_bit);
int32_t fb_media_cr_pr_write_err(int32_t n);
int32_t fb_media_cr_file_empty(int32_t filesize);
int32_t fb_media_cr_pr_read_err(int32_t n);
int32_t fb_media_cr_install_nonzero(uint64_t install_time);
int32_t fb_media_cr_path_fits(uint64_t len, uint64_t max_len);
int32_t fb_media_cr_rv_not_ok(uint32_t rv, uint32_t ok_rv);

/* GARGO Wave 36 (xpcom/io, xpcom/base, intl/locale): */
uint8_t fb_xpcom_fpref2_has_file(uint8_t has);
uint8_t fb_xpcom_fpref2_is_empty_forb(uint8_t empty);
uint8_t fb_xpcom_fpref2_is_zero_len(uint32_t len);
uint8_t fb_xpcom_fpref2_stack_empty(uint32_t len);
uint8_t fb_xpcom_fpref2_is_lone_slash(uint32_t len);
uint8_t fb_xpcom_fpref2_is_unc_blocked(uint8_t blocked);
uint8_t fb_xpcom_fpref2_quick_empty(uint8_t empty);
uint8_t fb_xpcom_fpref2_forb_empty(uint8_t empty);
uint8_t fb_xpcom_fpref2_has_forb_ptr(uint8_t has);
uint8_t fb_xpcom_fpref2_len_gt_prefix(uint32_t len, uint32_t plen);
uint8_t fb_xpcom_ssd_has_home(uint8_t has);
uint8_t fb_xpcom_ssd_empty_cfg_home(uint8_t has, uint8_t first_ch);
uint8_t fb_xpcom_ssd_has_cfg_file(uint8_t has);
uint8_t fb_xpcom_ssd_has_file(uint8_t has);
uint8_t fb_xpcom_ssd_is_eq_char(uint8_t ch);
uint8_t fb_xpcom_ssd_is_quote_char(uint8_t ch);
uint8_t fb_xpcom_ssd_is_slash_char(uint8_t ch);
uint8_t fb_xpcom_ssd_is_escape_pair(uint8_t ch, uint8_t next_ch);
uint8_t fb_xpcom_ssd_is_desktop(uint32_t dir, uint32_t desk);
uint8_t fb_xpcom_ssd_cwd_failed(uint8_t has);
uint8_t fb_xpcom_loc2_is_empty_str(uint32_t len);
uint8_t fb_xpcom_loc2_is_avail_empty(uint8_t empty);
uint8_t fb_xpcom_loc2_has_obs(uint8_t has);
uint8_t fb_xpcom_loc2_is_app_empty(uint8_t empty);
uint8_t fb_xpcom_loc2_has_zip(uint8_t has);
uint8_t fb_xpcom_loc2_has_zip_item(uint8_t has);
uint8_t fb_xpcom_loc2_read_exact(uint64_t cc, int64_t len);
uint8_t fb_xpcom_loc2_is_def_empty(uint8_t empty);
uint8_t fb_xpcom_loc2_is_req_empty(uint8_t empty);
uint8_t fb_xpcom_loc2_has_req(uint32_t len);
uint8_t fb_xpcom_dbg2_has_msg_len(uint32_t len);
uint8_t fb_xpcom_dbg2_has_expr_len(uint32_t len);
uint8_t fb_xpcom_dbg2_has_file_len(uint32_t len);
uint8_t fb_xpcom_dbg2_has_line_nz(int32_t line);
uint8_t fb_xpcom_dbg2_line_is_valid(int32_t line);
uint8_t fb_xpcom_dbg2_has_str_arg(uint8_t has);
uint8_t fb_xpcom_dbg2_has_expr_arg(uint8_t has);
uint8_t fb_xpcom_dbg2_has_mp_desc(uint8_t has);
uint8_t fb_xpcom_dbg2_is_not_warn(uint32_t sev, uint32_t warn_sev);
uint8_t fb_xpcom_dbg2_is_beh_init(uint32_t beh, uint32_t uninit);


/* === GARGO Media/Toolkit/Docshell Wave 38 (fb_media_*, 36 exports) === */
int32_t fb_media_mix_has_front(uint32_t layout, uint32_t front_mask);
int32_t fb_media_mix_no_front(uint32_t layout, uint32_t front_mask);
int32_t fb_media_mix_in_has_stereo(uint32_t in_layout, uint32_t stereo_mask);
int32_t fb_media_mix_unacc_stereo(uint32_t unacc, uint32_t stereo_mask);
int32_t fb_media_mix_out_has_fc(uint32_t out_layout, uint32_t fc_bit);
int32_t fb_media_mix_in_has_fc(uint32_t in_layout, uint32_t fc_bit);
int32_t fb_media_mix_unacc_bc(uint32_t unacc, uint32_t bc_bit);
int32_t fb_media_mix_out_has_bl(uint32_t out_layout, uint32_t bl_bit);
int32_t fb_media_mix_out_has_sl(uint32_t out_layout, uint32_t sl_bit);
int32_t fb_media_mix_out_has_fl(uint32_t out_layout, uint32_t fl_bit);
int32_t fb_media_mix_unacc_bl(uint32_t unacc, uint32_t bl_bit);
int32_t fb_media_mix_out_has_bc(uint32_t out_layout, uint32_t bc_bit);
int32_t fb_media_mix_in_has_sl(uint32_t in_layout, uint32_t sl_bit);
int32_t fb_media_mix_out_fl_bl(uint32_t out_layout, uint32_t fl_bit);
int32_t fb_media_mix_unacc_sl(uint32_t unacc, uint32_t sl_bit);
int32_t fb_media_mix_in_has_bl(uint32_t in_layout, uint32_t bl_bit);
int32_t fb_media_mix_out_bc_sl(uint32_t out_layout, uint32_t bc_bit);
int32_t fb_media_mix_out_fl_sl(uint32_t out_layout, uint32_t fl_bit);
int32_t fb_media_mix_out_fc_sl(uint32_t out_layout, uint32_t fc_bit);
int32_t fb_media_mix_unacc_flc(uint32_t unacc, uint32_t flc_bit);
int32_t fb_media_mix_out_fl_flc(uint32_t out_layout, uint32_t fl_bit);
int32_t fb_media_mix_out_fc_flc(uint32_t out_layout, uint32_t fc_bit);
int32_t fb_media_mix_unacc_lfe(uint32_t unacc, uint32_t lfe_bit);
int32_t fb_media_mix_out_fc_lfe(uint32_t out_layout, uint32_t fc_bit);
int32_t fb_media_mix_out_fl_lfe(uint32_t out_layout, uint32_t fl_bit);
int32_t fb_media_mix_out_bit_zero(uint32_t out_layout, uint32_t idx);
int32_t fb_media_mix_in_bit_zero(uint32_t in_layout, uint32_t idx);
int32_t fb_media_mix_init_failed(int32_t r);
int32_t fb_media_upd_status_read_ok(int32_t n);
int32_t fb_media_upd_write_complete(uint64_t n, uint64_t expected);
int32_t fb_media_upd_prefix_match(int32_t cmp);
int32_t fb_media_upd_has_lf(int32_t ch, int32_t lf);
int32_t fb_media_upd_str_eq_zero(int32_t cmp);
int32_t fb_media_upd_is_nul(int32_t ch);
int32_t fb_media_resamp_got_neg(int64_t got);
int32_t fb_media_resamp_got_draining(int64_t got, int64_t needed);

/* GARGO Wave 37 (xpcom/io, intl/lwbrk, xpcom/ds): */
uint8_t fb_xpcom_suis_has_base(uint8_t has);
uint8_t fb_xpcom_suis_has_avail(uint64_t len);
uint8_t fb_xpcom_suis_avail_loop_done(uint64_t len, uint32_t bytes_read);
uint8_t fb_xpcom_suis_has_uncomp_bytes(uint64_t bytes);
uint8_t fb_xpcom_suis_is_eof_write(uint32_t num_written);
uint8_t fb_xpcom_suis_chunk_drained(uint64_t next_byte, uint64_t uncomp);
uint8_t fb_xpcom_suis_is_eof_read(uint32_t bytes_read, uint64_t uncomp);
uint8_t fb_xpcom_suis_has_count(uint32_t count);
uint8_t fb_xpcom_suis_read_too_big(uint32_t read_len, uint32_t max_len);
uint8_t fb_xpcom_suis_short_read_err(uint32_t bytes_read, uint32_t min_valid);
uint8_t fb_xpcom_scos_has_base(uint8_t has);
uint8_t fb_xpcom_scos_has_buf(uint8_t has);
uint8_t fb_xpcom_scos_is_full(uint32_t rem);
uint8_t fb_xpcom_scos_is_eof_read(uint32_t num_read);
uint64_t fb_xpcom_scos_add_next(uint64_t next, uint32_t n);
uint32_t fb_xpcom_scos_add_written(uint32_t written, uint32_t n);
uint32_t fb_xpcom_scos_sub_count(uint32_t count, uint32_t n);
uint8_t fb_xpcom_scos_has_comp_buf(uint8_t has);
uint8_t fb_xpcom_scos_id_written(uint8_t written);
uint8_t fb_xpcom_scos_has_count(uint32_t count);
uint8_t fb_xpcom_lbrk_is_single_char(uint64_t len);
uint8_t fb_xpcom_lbrk_is_valid_pos(int32_t pos, int32_t max_len);
uint8_t fb_xpcom_lbrk_is_latin1_ok(int32_t rv, int32_t ok_val);
uint8_t fb_xpcom_lbrk_has_seg(uint8_t has);
uint8_t fb_xpcom_lbrk_has_zh(uint8_t has);
uint8_t fb_xpcom_lbrk_need_zh_init(uint8_t has_zh, uint8_t is_cjk);
uint8_t fb_xpcom_lbrk_should_destroy(uint8_t use_default);
uint8_t fb_xpcom_lbrk_is_pos_oob(int32_t pos, int32_t max_len);
uint8_t fb_xpcom_lbrk_has_cache_entry(uint8_t has);
uint32_t fb_xpcom_lbrk_stride_val(void);
uint8_t fb_xpcom_stren_is_unicode(uint8_t is_u);
uint8_t fb_xpcom_stren_owns_array(uint8_t owns);
uint8_t fb_xpcom_stren_has_next_idx(uint32_t idx, uint32_t len);
uint8_t fb_xpcom_stren_is_past_idx(uint32_t idx, uint32_t len);
uint32_t fb_xpcom_stren_next_idx(uint32_t idx);
uint8_t fb_xpcom_stren_tail_has_res(uint8_t has);
uint8_t fb_xpcom_stren_ctor_valid(uint8_t has_res, uint8_t has_arr);
uint8_t fb_xpcom_stren_next_done_val(uint8_t failed);
uint8_t fb_xpcom_stren_has_enum(uint8_t has);
uint32_t fb_xpcom_stren_init_idx(void);

/* GARGO Wave 38 (xpcom/io): */
uint8_t fb_xpcom_aflp_has_out(uint8_t has);
uint8_t fb_xpcom_aflp_has_dir_svc_ok(uint8_t ok);
uint8_t fb_xpcom_aflp_prod_has_out(uint8_t has);
uint8_t fb_xpcom_aflp_is_dot_char(uint8_t ch);
uint8_t fb_xpcom_aflp_need_create_dir(uint8_t ok, uint8_t exists);
uint8_t fb_xpcom_aflp_root_has_out(uint8_t has);
uint8_t fb_xpcom_aflp_has_next_elem(uint8_t has_next);
uint8_t fb_xpcom_aflp_enum_loop_cont(uint8_t has_next, uint8_t has_key);
uint8_t fb_xpcom_aflp_getnext_has_out(uint8_t has);
uint8_t fb_xpcom_aflp_getnext_has_more(uint8_t has);
uint8_t fb_xpcom_nba2_is_closed(uint8_t closed);
uint8_t fb_xpcom_nba2_has_wait_closure(uint8_t some);
uint8_t fb_xpcom_nba2_has_runnable(uint8_t has);
uint8_t fb_xpcom_nba2_has_target(uint8_t has);
uint8_t fb_xpcom_nba2_has_cb(uint8_t has);
uint8_t fb_xpcom_nba2_is_not_closed(uint8_t closed);
uint8_t fb_xpcom_nba2_dispatch_has_target(uint8_t has);
uint8_t fb_xpcom_nba2_same_id(uint8_t has, uint8_t same);
uint8_t fb_xpcom_nba2_is_non_blocking(void);
uint8_t fb_xpcom_nba2_init_closed(void);
uint8_t fb_xpcom_islw_has_len_qi(uint8_t has);
uint8_t fb_xpcom_islw_has_async_len_qi(uint8_t has);
uint8_t fb_xpcom_islw_has_async_qi(uint8_t has);
uint8_t fb_xpcom_islw_has_cb(uint8_t has);
uint8_t fb_xpcom_islw_clone_failed(uint8_t failed);
uint8_t fb_xpcom_islw_deser_has_stream(uint8_t has);
int64_t fb_xpcom_islw_init_len(void);
uint8_t fb_xpcom_islw_same_id(uint8_t has, uint8_t same);
uint8_t fb_xpcom_islw_cb_is_null(uint8_t has);
uint8_t fb_xpcom_islw_is_deser_ok(void);
int64_t fb_xpcom_islh_init_size(void);
uint8_t fb_xpcom_islh_is_ok(uint8_t ok);
uint8_t fb_xpcom_islh_has_len_qi(uint8_t has);
uint8_t fb_xpcom_islh_has_async_len_qi(uint8_t has);
uint8_t fb_xpcom_islh_has_async_qi(uint8_t has);
uint8_t fb_xpcom_islh_is_blocking(uint8_t non_blocking);
uint8_t fb_xpcom_islh_need_bg_avail(uint8_t has_sync, uint8_t has_async);
uint8_t fb_xpcom_islh_is_blocking_ok(uint8_t ok, uint8_t non_blocking);
uint8_t fb_xpcom_islh_failed_rv(uint8_t failed);
int64_t fb_xpcom_islh_err_size(void);


/* === GARGO Media/Toolkit/Docshell Wave 39 (fb_media_*, 22 exports -> 605+) === */
int32_t fb_media_mix_even_layout(uint32_t layout);
uint32_t fb_media_mix_clean_layout(uint32_t layout, uint32_t fl, uint32_t fc);
int32_t fb_media_mix_ch_mismatch(uint32_t in_ch, uint32_t in_nb, uint32_t out_ch, uint32_t out_nb);
int32_t fb_media_mix_init_ok(int32_t r);
int32_t fb_media_mix_q15_round(int32_t x);
int32_t fb_media_mix_q15_saturate(int32_t y);
int32_t fb_media_mix_in_buf_too_small(uint64_t in_sz, uint64_t needed);
int32_t fb_media_mix_out_buf_too_small(uint64_t out_sz, uint64_t in_ch, uint64_t needed, uint64_t out_ch);
int32_t fb_media_mix_is_f32_fmt(uint32_t fmt, uint32_t f32_val);
uint32_t fb_media_mix_ch_gap(uint32_t out_ch, uint32_t in_ch);
uint32_t fb_media_mix_mono_pad_cnt(uint32_t out_ch);
uint64_t fb_media_mix_in_buf_needed(uint64_t frames, uint64_t in_ch, uint64_t sample_sz);
int32_t fb_media_mix_matrix_nz(double v);
int32_t fb_media_upd_apply_in_place(int32_t restart, int32_t is_staged);
int32_t fb_media_upd_check_staged_exists(int32_t restart, int32_t is_staged);
int32_t fb_media_upd_need_restart_args(int32_t restart, int32_t argc);
int32_t fb_media_upd_extra_argc(int32_t restart, int32_t app_argc, int32_t os_restarted);
int32_t fb_media_upd_set_safe_mode_env(int32_t restart, int32_t safe_mode);
int32_t fb_media_upd_fork_failed(int64_t pid);
int32_t fb_media_upd_fork_is_child(int64_t pid);
int32_t fb_media_upd_exit_nonzero(int32_t exited_ok, int32_t exit_code);
int32_t fb_media_upd_no_updater_pid(int64_t pid);

/* GARGO Wave 39 (xpcom/base, xpcom/ds): */
uint8_t fb_xpcom_mmap2_is_self_pid(int32_t pid);
uint8_t fb_xpcom_mmap2_stream_failed(uint8_t failed);
uint8_t fb_xpcom_mmap2_sscanf_ok(int32_t n);
uint8_t fb_xpcom_mmap2_has_current(uint8_t has);
uint8_t fb_xpcom_mmap2_has_field_name(uint8_t has);
uint8_t fb_xpcom_mmap2_is_field_found(int32_t idx);
uint8_t fb_xpcom_mmap2_is_vmflags(uint64_t offset, uint64_t k_vm);
uint8_t fb_xpcom_mmap2_is_two_char(uint8_t c0, uint8_t c1, uint8_t c2);
uint64_t fb_xpcom_mmap2_kb_to_bytes(uint64_t kb);
uint8_t fb_xpcom_mmap2_dump_in_struct(uint64_t offset, uint64_t sz);
uint8_t fb_xpcom_nsid2_is_main_ready(uint8_t is_main, uint8_t nss_init);
uint8_t fb_xpcom_nsid2_has_slot(uint8_t has);
uint8_t fb_xpcom_nsid2_gen_failed(uint8_t nss_ok, uint8_t os_ok);
uint8_t fb_xpcom_nsid2_is_sec_ok(int32_t rv, int32_t ok_val);
uint8_t fb_xpcom_nsid2_is_parse_ok(uint8_t rv);
uint8_t fb_xpcom_nsid2_fmt_failed(int32_t rv);
uint32_t fb_xpcom_nsid2_zero_u32(void);
uint16_t fb_xpcom_nsid2_zero_u16(void);
uint32_t fb_xpcom_nsid2_uuid_size(void);
uint8_t fb_xpcom_nsid2_is_valid_buf(uint8_t has);
uint8_t fb_xpcom_pbag2_get_missed(uint8_t found);
uint8_t fb_xpcom_pbag2_has_array(uint8_t has);
uint8_t fb_xpcom_pbag2_has_var(uint8_t has);
uint8_t fb_xpcom_pbag2_failed_rv(uint8_t failed);
uint8_t fb_xpcom_pbag2_has_val(uint8_t has);
uint8_t fb_xpcom_pbag2_enum_ok(uint8_t ok);
uint8_t fb_xpcom_pbag2_has_prop_bag(uint8_t has);
uint8_t fb_xpcom_pbag2_has_err_ptr(uint8_t has);
uint8_t fb_xpcom_pbag2_is_astring_miss(uint8_t has);
uint8_t fb_xpcom_pbag2_is_utf8_miss(uint8_t has);
uint8_t fb_xpcom_carr2_has_supports(uint8_t has);
uint8_t fb_xpcom_carr2_item_matches(uint8_t eq);
uint8_t fb_xpcom_carr2_enum_stop(uint8_t ok);
uint8_t fb_xpcom_carr2_insert_ok(uint32_t idx, uint32_t len);
uint8_t fb_xpcom_carr2_remove_ok(uint8_t result);
uint8_t fb_xpcom_carr2_new_count_neg(int32_t count);
int32_t fb_xpcom_carr2_sub_len(int32_t len, int32_t new_cnt);
int32_t fb_xpcom_carr2_not_found(void);
uint32_t fb_xpcom_carr2_next_idx(uint32_t idx);
uint8_t fb_xpcom_carr2_has_count(uint32_t count);


/* === GARGO Media/Toolkit/Docshell Wave 40 (fb_media_*, 24 exports -> 629) === */
int32_t fb_media_pf_is_cors_none(uint32_t mode, uint32_t none_val);
int32_t fb_media_pf_is_cors_cred(uint32_t mode, uint32_t cred_val);
uint32_t fb_media_pf_cors_sec_flags(uint32_t mode, uint32_t none_val, uint32_t cred_val, uint32_t allow_flag, uint32_t req_flag, uint32_t cookies_flag);
int32_t fb_media_pf_is_opaque(uint32_t taint, uint32_t opaque_val);
int32_t fb_media_pf_must_validate(uint32_t exp_time);
int32_t fb_media_pf_clamp_parallelism(int32_t p);
int32_t fb_media_pf_can_process_next(int32_t stop_cnt, int32_t aggressive);
int32_t fb_media_pf_at_parallel_limit(uint64_t cur_len, uint32_t max_par);
int32_t fb_media_pf_should_fire_load(int32_t fire_flag, int32_t status_ok);
int32_t fb_media_pf_is_bytes_zero(int64_t bytes);
int32_t fb_media_sf_should_mark_dirty(int32_t dirty, int32_t equals);
int32_t fb_media_sf_delay_active(int32_t has_status, int32_t has_progress);
int32_t fb_media_sf_trunc_i32(int64_t v);
int32_t fb_media_sf_needs_progress_update(int32_t delayed_status);
int32_t fb_media_sf_needs_status_update(int32_t delayed_progress);
int32_t fb_media_sf_no_listener(int32_t has_listener);
int32_t fb_media_uc_len_exceeds_max(uint32_t len, uint32_t max_len);
int32_t fb_media_uc_written_mismatch(uint32_t written, uint32_t expected);
int32_t fb_media_uc_read_failed(int32_t rv_failed, uint32_t read, uint32_t expected);
int32_t fb_media_uc_is_fixed_len(int32_t is_fixed);
int32_t fb_media_uc_host_comp_ok(int32_t cnt, int32_t max_cnt);
int32_t fb_media_uc_host_skip_tld(int32_t cnt);
int32_t fb_media_uc_is_same_dir(int32_t same);
int32_t fb_media_uc_can_append_host(int32_t cnt, int32_t max_cnt);


/* === GARGO Media/Toolkit/Docshell Wave 41 (fb_media_*, 22 exports -> 651) === */
int32_t fb_media_pf_stop_cnt_dec(int32_t cnt);
int32_t fb_media_pf_is_stop_cnt_zero(int32_t cnt);
int32_t fb_media_pf_can_start_prefetch(int32_t q_empty, uint64_t cur_len, uint32_t max_par);
int32_t fb_media_pf_should_stop_all(int32_t stop_cnt);
int32_t fb_media_pf_match_preload(int32_t node_preload, int32_t target_preload);
int32_t fb_media_pf_clear_queue(int32_t preload);
int32_t fb_media_pf_need_query_check(int32_t is_explicit);
int32_t fb_media_pf_query_invalid(int32_t rv_failed, int32_t is_empty);
int32_t fb_media_pf_is_no_index(uint64_t idx, uint64_t no_idx);
int32_t fb_media_pf_has_more(uint64_t cur_len, int32_t q_empty);
int32_t fb_media_uc_path_comp_ok(int32_t cnt, int32_t max_cnt);
int32_t fb_media_uc_need_full_path(int32_t equals);
int32_t fb_media_uc_skip_empty_path(int32_t contains);
int32_t fb_media_uc_file_size_invalid(int64_t sz, int64_t max_u32);
int32_t fb_media_uc_need_crc_check(int32_t delay_pref);
int32_t fb_media_uc_should_verify_crc(int32_t need_crc);
int32_t fb_media_te_is_dynamic(int32_t dyn_flag);
uint32_t fb_media_te_pick_dataset(int32_t on_release, uint32_t all_ch, uint32_t pre_ch);
int32_t fb_media_te_cannot_record_base(int32_t can_base);
int32_t fb_media_te_hit_ping_limit(uint64_t len, uint64_t limit);
int32_t fb_media_te_has_value(int32_t is_some);
int32_t fb_media_te_is_expired_check(uint32_t id, uint32_t expired_id);

/* GARGO Wave 40 (xpcom/base, xpcom/io, xpcom/ds): */
uint8_t fb_xpcom_ini2_has_err_ptr(uint8_t has);
uint8_t fb_xpcom_ini2_is_bom_utf8(uint8_t bom);
uint8_t fb_xpcom_ini2_is_bom_utf16(uint8_t bom);
uint8_t fb_xpcom_ini2_is_comment(uint8_t kind);
uint8_t fb_xpcom_ini2_is_empty(uint8_t kind);
uint8_t fb_xpcom_ini2_is_section(uint8_t kind);
uint8_t fb_xpcom_ini2_has_curr_sec(uint8_t has);
uint8_t fb_xpcom_ini2_is_lossy_len(uint64_t vlen, uint32_t rlen);
uint8_t fb_xpcom_ini2_sec_key_valid(uint8_t sec_ok, uint8_t key_ok);
uint8_t fb_xpcom_ini2_rename_valid(uint8_t sec_ok, uint8_t new_ok);
uint8_t fb_xpcom_tee2_has_buf(uint8_t has);
uint8_t fb_xpcom_tee2_has_sink(uint8_t has);
uint8_t fb_xpcom_tee2_is_async(uint8_t has_lock);
uint8_t fb_xpcom_tee2_has_source(uint8_t has);
uint8_t fb_xpcom_tee2_avail_has_src(uint8_t has);
uint8_t fb_xpcom_tee2_status_has_src(uint8_t has);
uint8_t fb_xpcom_tee2_read_has_src(uint8_t has);
uint8_t fb_xpcom_tee2_rseg_has_src(uint8_t has);
uint8_t fb_xpcom_tee2_nonblk_has_src(uint8_t has);
uint8_t fb_xpcom_tee2_has_target(uint8_t has);
uint8_t fb_xpcom_deq2_has_size(uint64_t sz);
uint8_t fb_xpcom_deq2_is_full(uint64_t sz, uint64_t cap);
uint8_t fb_xpcom_deq2_in_bounds(uint64_t idx, uint64_t sz);
uint8_t fb_xpcom_deq2_should_reset_org(uint64_t cap, uint64_t org, uint64_t sz);
uint8_t fb_xpcom_deq2_is_heap(uint8_t is_diff);
uint8_t fb_xpcom_deq2_has_buf(uint8_t has_data, uint8_t is_diff);
uint8_t fb_xpcom_deq2_grow_zero(uint64_t bytes);
uint8_t fb_xpcom_deq2_empty_needed(uint64_t sz, uint8_t has_data);
uint64_t fb_xpcom_deq2_inc_size(uint64_t sz);
uint64_t fb_xpcom_deq2_dec_size(uint64_t sz);
uint8_t fb_xpcom_ver2_errno_nz(int32_t err);
uint8_t fb_xpcom_ver2_has_part(uint8_t has);
uint8_t fb_xpcom_ver2_has_dot(uint8_t has);
uint8_t fb_xpcom_ver2_is_plus(uint8_t ch);
uint8_t fb_xpcom_ver2_is_empty_str(uint8_t ch);
uint8_t fb_xpcom_ver2_has_numstart(uint8_t has);
uint8_t fb_xpcom_ver2_is_nz(int32_t v);
int32_t fb_xpcom_ver2_zero_i32(void);
uint32_t fb_xpcom_ver2_zero_u32(void);
uint32_t fb_xpcom_ver2_pre_len(void);


/* === GARGO Media/Toolkit/Docshell Wave 42 (fb_media_*, 24 exports -> 675) === */
uint64_t fb_media_uc_crc_read_limit(uint64_t buf_sz, uint64_t rem);
int32_t fb_media_uc_crc_mismatch(uint32_t got, uint32_t expected);
int32_t fb_media_uc_v2_len_zero(uint32_t len);
int32_t fb_media_uc_v2_is_complete(uint32_t len, uint32_t complete_sz);
int32_t fb_media_uc_v2_not_primed(int32_t primed);
int64_t fb_media_uc_v2_expiry_sec(int64_t default_sec, int64_t override_sec);
int32_t fb_media_uc_v2_magic_bad(uint32_t magic, uint32_t expected);
int32_t fb_media_uc_v2_ver_bad(uint32_t ver, uint32_t expected);
int32_t fb_media_uc_v2_chunks_empty(uint64_t add_len, uint64_t sub_len);
int32_t fb_media_uc_v2_already_ready(int32_t is_empty, int32_t is_primed);
int32_t fb_media_te_sizes_match(uint64_t a, uint64_t b);
uint32_t fb_media_te_event_id_or_expired(int32_t expired, uint32_t expired_id, uint32_t next_id);
int32_t fb_media_te_need_null_value(int32_t has_value, int32_t extra_empty);
int32_t fb_media_te_has_extra(int32_t extra_empty);
int32_t fb_media_te_val_too_long(uint64_t len, uint64_t max_len);
int32_t fb_media_te_extra_val_too_long(uint64_t len, uint64_t max_len);
int32_t fb_media_te_not_parent_proc(int32_t is_parent);
int32_t fb_media_nh_days_cached(int32_t days);
int32_t fb_media_nh_calc_days_history(int32_t has_no_visits, int32_t ceil_days);
int64_t fb_media_nh_end_of_day(int64_t tomorrow_start);
int32_t fb_media_nh_has_history(int32_t days);
int32_t fb_media_nh_recent_overflow(uint32_t count, uint32_t max_len);
int32_t fb_media_nh_can_add_uri(int32_t disabled, int32_t can_store);
int64_t fb_media_nh_norm_time_offset(int64_t ref_time, int64_t offset);

/* GARGO Wave 41 (xpcom/base, xpcom/ds, parser, intl/uconv): */
uint8_t fb_xpcom_con2_has_msg(uint8_t has);
uint8_t fb_xpcom_con2_is_reentrant(uint8_t is_main, uint8_t deliv);
uint8_t fb_xpcom_con2_has_listeners(int32_t count);
uint8_t fb_xpcom_con2_has_retired(uint8_t has);
uint8_t fb_xpcom_con2_has_runnable(uint8_t has);
uint8_t fb_xpcom_con2_is_empty_msgs(uint8_t empty);
uint8_t fb_xpcom_con2_has_entry(uint8_t has);
uint8_t fb_xpcom_con2_has_script_err(uint8_t has);
uint8_t fb_xpcom_con2_has_wgp(uint8_t has);
uint8_t fb_xpcom_con2_has_bp(uint8_t has);
uint8_t fb_xpcom_enu2_empty_has_more(void);
uint8_t fb_xpcom_enu2_has_out(uint8_t has);
uint8_t fb_xpcom_enu2_getnext_has_out(uint8_t has);
uint8_t fb_xpcom_enu2_union_consumed(uint8_t consumed);
uint8_t fb_xpcom_enu2_union_has_out(uint8_t has);
uint8_t fb_xpcom_enu2_union_getnext_has_out(uint8_t has);
uint8_t fb_xpcom_enu2_union_next_consumed(uint8_t consumed);
uint8_t fb_xpcom_enu2_union_pick_is_second(uint8_t pick);
uint8_t fb_xpcom_enu2_union_pick_is_first(uint8_t pick);
uint8_t fb_xpcom_enu2_init_flag(void);
uint8_t fb_xpcom_scn2_has_alloc_ok(uint8_t valid);
uint8_t fb_xpcom_scn2_is_eof(uint8_t has_buf, uint8_t at_end);
uint8_t fb_xpcom_scn2_unget_has_buf(uint8_t has);
uint8_t fb_xpcom_scn2_mark_has_buf(uint8_t has);
uint8_t fb_xpcom_scn2_setpos_has_buf(uint8_t has);
uint8_t fb_xpcom_scn2_should_discard(uint8_t term, uint8_t at_end);
uint8_t fb_xpcom_scn2_append_has_buf(uint8_t has);
uint8_t fb_xpcom_scn2_copy_has_buf(uint8_t has);
uint8_t fb_xpcom_scn2_append_ok(uint8_t ok);
int32_t fb_xpcom_scn2_zero_dist(void);
uint8_t fb_xpcom_ucv2_has_charset(uint8_t has);
uint8_t fb_xpcom_ucv2_has_enc(uint8_t has);
uint8_t fb_xpcom_ucv2_buf_nonpos(int32_t sz);
uint8_t fb_xpcom_ucv2_has_input(uint8_t has);
uint8_t fb_xpcom_ucv2_last_failed(uint8_t failed);
uint8_t fb_xpcom_ucv2_fill_cont(uint32_t len, uint8_t has_conv);
uint8_t fb_xpcom_ucv2_is_last_read(uint32_t nb);
uint8_t fb_xpcom_ucv2_is_decode_err(uint32_t rv, uint32_t empty, uint32_t full);
uint8_t fb_xpcom_ucv2_has_line_buf(uint8_t has);
uint64_t fb_xpcom_ucv2_sub_leftover(uint64_t blen, uint64_t read);


/* === GARGO Media/Toolkit/Docshell Wave 43 (fb_media_*, 30 exports -> 705+) === */
int32_t fb_media_nh_is_folder_type(int32_t t, int32_t folder_t);
int32_t fb_media_nh_opt_qtype_bad(uint16_t qt, uint16_t hist_qt);
int32_t fb_media_nh_opt_rtype_bad(uint16_t rt, uint16_t uri_rt);
int32_t fb_media_nh_opt_sort_bad(uint16_t sm, uint16_t target);
int32_t fb_media_nh_opt_maxres_bad(int32_t max_res);
int32_t fb_media_nh_visits_range_set(int32_t min_v, int32_t max_v);
int32_t fb_media_nh_time_pair_set(int64_t t, uint32_t tref);
int32_t fb_media_nh_has_elems(uint64_t len);
int32_t fb_media_nh_is_bookmark_qtype(uint16_t qt, uint16_t bm_qt);
int32_t fb_media_nh_force_tag_sort(uint16_t sm, uint16_t none_sm, uint64_t tags_len);
uint16_t fb_media_nh_day_sort_mode(uint16_t sm, uint16_t none_sm, uint16_t rt, uint16_t date_rt, uint16_t default_sm);
uint16_t fb_media_nh_day_result_type(uint16_t rt, uint16_t date_rt, uint16_t uri_rt, uint16_t site_rt);
int32_t fb_media_v4_is_aligned(uint64_t len, uint32_t sz);
int32_t fb_media_v4_has_rem(uint32_t rem);
int32_t fb_media_v4_has_full_prefix(uint32_t rem, uint32_t sz);
uint32_t fb_media_v4_advance_pos(uint32_t pos, uint32_t sz);
int32_t fb_media_v4_len_zero(uint32_t len);
int32_t fb_media_v4_len_in_range(uint32_t len, uint32_t min_sz, uint32_t max_sz);
int32_t fb_media_v4_not_primed(int32_t primed);
int32_t fb_media_v4_file_exists(int32_t exists);
int32_t fb_media_v4_missing_legacy(int32_t exists);
int32_t fb_media_v4_filesize_invalid(int64_t sz, int64_t max_u32);
int32_t fb_media_te_init_not_done(int32_t init_done);
int32_t fb_media_te_is_ok_res(int32_t res, int32_t ok_res);
int32_t fb_media_te_not_obj(int32_t is_obj);
int32_t fb_media_te_not_array(int32_t is_arr);
int32_t fb_media_te_not_string(int32_t is_str);
int32_t fb_media_te_too_many_extra_keys(uint64_t len, uint32_t max_cnt);
int32_t fb_media_te_is_main_thread(int32_t is_main);
int32_t fb_media_te_need_prop_check(int32_t has_prop);

/* GARGO Wave 42 (xpcom/io, xpcom/base, intl/lwbrk): */
uint8_t fb_xpcom_lb2_has_src(uint8_t has);
uint8_t fb_xpcom_lb2_is_ignore_len(int32_t src_len, int32_t ignore_len);
uint8_t fb_xpcom_lb2_is_any_break(int32_t brk, int32_t any_brk);
uint8_t fb_xpcom_lb2_has_out_len(uint8_t has);
uint8_t fb_xpcom_lb2_is_cr(uint16_t ch, uint16_t cr);
uint8_t fb_xpcom_lb2_is_lf(uint16_t ch, uint16_t lf);
uint8_t fb_xpcom_lb2_is_crlf_pair(uint8_t has_next, uint16_t next_ch, uint16_t lf);
uint8_t fb_xpcom_lb2_is_null_io(uint8_t has_io, uint8_t has_deref);
uint8_t fb_xpcom_lb2_can_insitu(uint8_t is_not_any, uint64_t src_len, uint64_t dst_len);
uint8_t fb_xpcom_lb2_buf_changed(uint8_t is_same);
uint8_t fb_xpcom_amw_has_file(uint8_t has);
uint8_t fb_xpcom_amw_is_newline_only(uint8_t b0, uint8_t b1);
uint8_t fb_xpcom_amw_has_watcher(uint8_t has);
uint8_t fb_xpcom_amw_has_provider(uint8_t has);
uint8_t fb_xpcom_amw_has_thread(uint8_t has);
uint8_t fb_xpcom_amw_has_timer(uint8_t has);
uint8_t fb_xpcom_amw_should_stop_polling(uint8_t polling, uint8_t has_timer);
uint8_t fb_xpcom_amw_is_under_pressure(uint8_t pressure);
uint8_t fb_xpcom_amw_is_read_failed(uint8_t failed);
uint32_t fb_xpcom_amw_poll_interval_ms(uint8_t is_test, uint8_t is_gtest, uint8_t pressure, uint32_t low_ms, uint32_t high_ms);
uint8_t fb_xpcom_ash_has_saved_xul(uint8_t has);
uint8_t fb_xpcom_ash_is_fast_or_late(uint32_t phase, uint32_t fast_phase, uint32_t late_phase);
uint8_t fb_xpcom_ash_is_fast_phase(uint32_t phase, uint32_t fast_phase);
uint8_t fb_xpcom_ash_is_late_phase(uint32_t phase, uint32_t late_phase);
uint8_t fb_xpcom_ash_is_restarting(uint32_t mode, uint32_t restart_mode);
uint8_t fb_xpcom_ash_is_not_in_shutdown(uint32_t phase, uint32_t not_in);
uint8_t fb_xpcom_ash_may_process_pending(uint32_t phase, uint32_t confirmed);
uint8_t fb_xpcom_ash_phase_already_at(uint32_t cur_phase, uint32_t target_phase);
uint8_t fb_xpcom_ash_has_terminator(uint8_t has);
uint8_t fb_xpcom_ash_has_obs_topic(uint8_t has);
uint8_t fb_xpcom_seg2_wb_is_neg(int32_t pos);
uint8_t fb_xpcom_seg2_wb_is_zero(int32_t pos);
uint8_t fb_xpcom_seg2_wb_at_or_past(uint32_t cur_pos, uint32_t target_pos);
uint8_t fb_xpcom_seg2_wb_before_pos(uint32_t target_pos, uint32_t cur_pos);
uint8_t fb_xpcom_seg2_gc_is_neg(int32_t pos);
uint8_t fb_xpcom_seg2_gc_is_zero(int32_t pos);
uint8_t fb_xpcom_seg2_gc_at_or_past(uint32_t cur_pos, uint32_t target_pos);
uint8_t fb_xpcom_seg2_sb_is_neg(int32_t pos);
uint8_t fb_xpcom_seg2_sb_is_zero(int32_t pos);
uint8_t fb_xpcom_seg2_sb_at_or_past(uint32_t cur_pos, uint32_t target_pos);

/* GARGO Wave 43 (parser/html, xpcom/io, intl/l10n, xpcom/base): */
int32_t fb_xpcom_sn5_get_group(int32_t flags, int32_t mask);
uint8_t fb_xpcom_sn5_has_flag(int32_t flags, int32_t bit);
uint8_t fb_xpcom_sn5_is_scoping(int32_t flags, int32_t bit);
uint8_t fb_xpcom_sn5_is_special(int32_t flags, int32_t bit);
uint8_t fb_xpcom_sn5_is_foster(int32_t flags, int32_t bit);
uint8_t fb_xpcom_sn5_is_html_integ(int32_t flags, int32_t bit);
int32_t fb_xpcom_sn5_prepare_svg_flags(int32_t flags, int32_t clear_mask, int32_t scope_svg, int32_t set_mask);
int32_t fb_xpcom_sn5_prepare_math_flags(int32_t flags, int32_t clear_mask, int32_t scope_math, int32_t set_mask, uint8_t mark_integ, int32_t integ_bit);
uint8_t fb_xpcom_sn5_is_ref_zero(int32_t rc);
uint8_t fb_xpcom_sn5_has_builder_idx(int32_t idx);
uint8_t fb_xpcom_sn5_is_unused(int32_t rc);
int32_t fb_xpcom_sn5_dec_ref(int32_t rc);
uint8_t fb_xpcom_atf_has_temp_dir_out(uint8_t has);
uint8_t fb_xpcom_atf_has_file_out(uint8_t has);
uint8_t fb_xpcom_atf_rv_failed(uint32_t rv);
uint8_t fb_xpcom_atf_open_rv_failed(uint32_t rv);
uint8_t fb_xpcom_atf_append_rv_failed(uint32_t rv);
uint8_t fb_xpcom_atf_create_rv_failed(uint32_t rv);
uint8_t fb_xpcom_atf_desc_rv_failed(uint32_t rv);
int32_t fb_xpcom_atf_open_flags(int32_t rdwr, int32_t delete_on_close);
uint8_t fb_xpcom_l10n_has_raw(uint8_t has);
uint8_t fb_xpcom_l10n_has_bundle(uint8_t has);
uint8_t fb_xpcom_l10n_has_error(uint8_t failed);
uint8_t fb_xpcom_l10n_sync_abort(uint8_t pop_err, uint8_t has_iter);
uint8_t fb_xpcom_l10n_async_abort(uint8_t pop_err, uint8_t has_iter);
uint8_t fb_xpcom_l10n_is_utf8_str(uint8_t is_utf8);
uint8_t fb_xpcom_l10n_has_obs(uint8_t has);
uint8_t fb_xpcom_l10n_err_is_fatal(uint32_t err, uint32_t inv_arg, uint32_t not_init);
uint8_t fb_xpcom_l10n_load_args_bad(uint8_t has_path, uint8_t has_obs);
uint8_t fb_xpcom_l10n_load_sync_args_bad(uint8_t has_path, uint8_t has_data, uint8_t has_size);
uint8_t fb_xpcom_l10n_open_failed(uint32_t rv);
uint32_t fb_xpcom_l10n_pick_resource_type(uint8_t is_opt, uint32_t opt_val, uint32_t req_val);
uint8_t fb_xpcom_mid_is_empty_ident(uint8_t empty);
int64_t fb_xpcom_mid_epoch_seconds(int64_t pr_now);
uint8_t fb_xpcom_mid_dump_children(uint8_t dump_children);
uint8_t fb_xpcom_mid_dump_all_traces(uint8_t all_traces);
uint8_t fb_xpcom_mid_sink_all_traces(uint8_t all_traces);
uint8_t fb_xpcom_mid_is_empty_proc(uint8_t empty);
uint8_t fb_xpcom_mid_is_parent_proc(uint8_t is_parent);
uint8_t fb_xpcom_mid_has_finish_cb(uint8_t has);
uint8_t fb_xpcom_mid_file_not_exists(uint8_t exists);
uint8_t fb_xpcom_mid_sig_minimize(uint8_t recv_sig, uint8_t target_sig);
uint8_t fb_xpcom_mid_has_fifo_created(uint8_t created);
uint8_t fb_xpcom_mid_has_cc(uint8_t has);


/* === GARGO Media/Toolkit/Docshell Wave 44 (fb_media_*, 45 exports -> 750) === */
int32_t fb_media_dpb_has_strings(int32_t has_ptr);
int32_t fb_media_dpb_oom_ptr(int32_t has_ptr);
int32_t fb_media_dpb_rv_ok(uint32_t rv, uint32_t ok_rv);
int32_t fb_media_dpb_no_strings(int32_t num);
int32_t fb_media_owi_has_part_principal(int32_t has_ptr);
int32_t fb_media_owi_has_cb(int32_t has_ptr);
int32_t fb_media_owi_no_promise(int32_t has_ptr);
int32_t fb_media_owi_has_bc(int32_t has_ptr);
int32_t fb_media_owi_ensure_ok(int32_t ok);
int32_t fb_media_shes_id_nonzero(uint64_t id);
int32_t fb_media_shes_has_map(int32_t has_ptr);
int32_t fb_media_shes_map_empty(int32_t is_empty);
int32_t fb_media_shes_should_untrack(int32_t tracked, int32_t has_loader);
int32_t fb_media_shes_has_loader(int32_t has_ptr);
int32_t fb_media_st_has_record(int32_t has_rec);
int32_t fb_media_st_not_parent(int32_t is_parent);
int32_t fb_media_st_is_paint_ev(int32_t ev, int32_t fp1, int32_t fp2);
int32_t fb_media_st_is_first_paint(int32_t ev, int32_t fp1);
int32_t fb_media_lc_no_base(int32_t has_base);
int32_t fb_media_lc_has_arg(int32_t has_ptr);
int32_t fb_media_lc_is_ctx_iid(int32_t eq);
uint32_t fb_media_lc_private_id(int32_t is_priv);
int32_t fb_media_lc_js_ok(int32_t ok);
int32_t fb_media_csum_match_len(uint32_t written, uint32_t len);
int32_t fb_media_csum_match_crc_sz(uint32_t written, uint32_t sz);
uint32_t fb_media_csum_init_crc(void);
int32_t fb_media_csum_has_count(uint32_t count);
int32_t fb_media_csum_buf_ok(int32_t ok);
int32_t fb_media_pi_visits_avail(int32_t avail);
int32_t fb_media_pi_has_obj(int32_t has_ptr);
int32_t fb_media_pi_has_idx(uint64_t idx, uint64_t len);
int32_t fb_media_pi_define_ok(int32_t rc);
int32_t fb_media_pi_id_valid(int64_t id);
int32_t fb_media_psd_need_suffix(uint16_t cnt);
int32_t fb_media_psd_has_barrier(int32_t rv_ok, int32_t has_ptr);
int32_t fb_media_psd_no_barrier(int32_t has_ptr);
int32_t fb_media_psd_has_parent(int32_t has_ptr);
int32_t fb_media_psd_db_ok(int32_t is_null, int32_t same_db);
uint16_t fb_media_psd_next_counter(uint16_t cnt);
int32_t fb_media_tago_no_observers(int32_t has_ptr);
int32_t fb_media_tago_is_shutdown(int32_t in_phase);
int32_t fb_media_tago_rv_ok(int32_t rv_ok);
uint32_t fb_media_tago_day_ms(void);
int32_t fb_media_tago_is_timer_topic(int32_t cmp);
int32_t fb_media_tago_is_parent(int32_t is_parent);

/* GARGO Wave 44 (intl/l10n, xpcom/base, parser/html): */
uint8_t fb_xpcom_fs2_has_index_passed(uint8_t passed);
uint8_t fb_xpcom_fs2_ctor_failed(uint8_t pop_err);
uint8_t fb_xpcom_fs2_mock_failed(uint8_t pop_err);
uint8_t fb_xpcom_fs2_missing_index(uint8_t has_index);
uint8_t fb_xpcom_fs2_has_file_ok(uint8_t pop_err, uint8_t has_val);
uint8_t fb_xpcom_fs2_is_file_present(uint8_t is_present);
uint8_t fb_xpcom_fs2_fetch_sync_ok(uint8_t pop_err, uint8_t has_raw);
uint8_t fb_xpcom_fs2_fetch_has_err(uint8_t failed);
uint8_t fb_xpcom_fs2_fetch_has_res(uint8_t has_res);
uint8_t fb_xpcom_fs2_fetch_post_err(uint8_t pop_err);
uint8_t fb_xpcom_wref_has_obj_dtor(uint8_t has);
uint8_t fb_xpcom_wref_has_weak_ptr(uint8_t has);
uint8_t fb_xpcom_wref_rv_failed(uint32_t rv);
uint8_t fb_xpcom_wref_has_err_ptr(uint8_t has);
uint8_t fb_xpcom_wref_has_inst(uint8_t has);
uint8_t fb_xpcom_wref_has_factory(uint8_t has);
uint8_t fb_xpcom_wref_has_out_ptr(uint8_t has);
uint8_t fb_xpcom_wref_has_proxy(uint8_t has);
uint8_t fb_xpcom_wref_has_referent(uint8_t has);
uint8_t fb_xpcom_wref_clear_has_proxy(uint8_t has);
uint8_t fb_xpcom_pu_has_doc(uint8_t has);
uint8_t fb_xpcom_pu_has_loader(uint8_t has);
uint8_t fb_xpcom_pu_scripts_enabled(uint8_t enabled);
uint8_t fb_xpcom_pu_is_xml(uint8_t is_xml);
uint8_t fb_xpcom_pu_restore_scripts(uint8_t enabled);
uint32_t fb_xpcom_pu_encoder_flags(uint32_t f0, uint32_t f1, uint32_t f2, uint32_t f3, uint32_t f4);
uint8_t fb_xpcom_pu_has_context_elem(uint8_t has);
uint8_t fb_xpcom_pu_parse_rv_failed(uint32_t rv);
int32_t fb_xpcom_ss5_get_mode(int32_t mode);
int32_t fb_xpcom_ss5_get_orig_mode(int32_t orig_mode);
uint8_t fb_xpcom_ss5_is_frameset_ok(uint8_t ok);
uint8_t fb_xpcom_ss5_need_drop_lf(uint8_t drop);
uint8_t fb_xpcom_ss5_is_quirks(uint8_t quirks);
uint8_t fb_xpcom_ss5_has_active_elem(uint8_t has);
int32_t fb_xpcom_ss5_len_clamp(int32_t len);
uint8_t fb_xpcom_rlbx_is_shutting_down(uint8_t in_or_beyond);
uint32_t fb_xpcom_rlbx_delay_ms(uint32_t delay_sec);
uint8_t fb_xpcom_rlbx_has_timer(uint8_t has);
uint8_t fb_xpcom_rlbx_need_start_timer(uint8_t has_timer);
uint8_t fb_xpcom_rlbx_pool_not_empty(uint8_t empty);
uint8_t fb_xpcom_rlbx_size_fits(uint64_t pool_size, uint64_t min_size);
uint8_t fb_xpcom_rlbx_need_create(uint8_t has_data);
uint8_t fb_xpcom_rlbx_rearm_timer(uint8_t empty);
int64_t fb_xpcom_rlbx_last_index(int64_t len);


/* === GARGO Media/Toolkit/Docshell Wave 45 (fb_media_*, 51 exports -> 801!) === */
int32_t fb_media_uci_no_out_ptr(int32_t has_ptr);
int64_t fb_media_uci_default_expiry(void);
int32_t fb_media_uci_has_match_idx(uint32_t idx, uint64_t len);
int32_t fb_media_uci_has_entry_idx(uint32_t idx, uint64_t len);
uint32_t fb_media_uci_next_idx(uint32_t idx);
int32_t fb_media_uci_has_expiry(int64_t exp);
int32_t fb_media_vi_id_ok(int64_t id);
int32_t fb_media_vi_date_valid(int64_t d);
int32_t fb_media_vi_trans_nonzero(uint32_t t);
int32_t fb_media_vi_has_ref(int32_t has_ptr);
int32_t fb_media_cbui_bad_principal(int32_t has_ptr, int32_t is_sys);
int32_t fb_media_cbui_is_parent(int32_t is_parent);
int32_t fb_media_cbui_no_perm_mgr(int32_t has_ptr);
uint32_t fb_media_cbui_exp_ms(uint32_t sec);
int64_t fb_media_cbui_when_ms(int64_t now_ms, uint32_t exp_ms);
int32_t fb_media_cbui_is_private(int32_t rv_ok, uint32_t pb_id);
int32_t fb_media_cbui_is_allowed(uint32_t res, uint32_t allow_action);
int32_t fb_media_extc_no_instance(int32_t has_ptr);
int32_t fb_media_extc_is_content(int32_t is_content);
int32_t fb_media_extc_missing_inproc(int32_t has_child, int32_t has_parent);
int32_t fb_media_extc_has_both_inproc(int32_t has_child, int32_t has_parent);
int32_t fb_media_extc_is_startup(int32_t cmp);
int32_t fb_media_extp_no_webnav(int32_t has_ptr);
int32_t fb_media_extp_bool_flag(int32_t v);
int32_t fb_media_extp_bc_invalid(int32_t is_bad);
int32_t fb_media_extp_bc_or_src_bad(int32_t bc_bad, int32_t src_null);
int32_t fb_media_extp_has_obj(int32_t has_ptr);
int32_t fb_media_extp_all_props_ok(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e);
int32_t fb_media_cpcl_has_args(int32_t has_val);
int32_t fb_media_cpcl_has_cb(int32_t has_val);
int32_t fb_media_cpcl_no_singleton(int32_t has_ptr);
int32_t fb_media_cpcl_id_nonzero(uint64_t id);
int32_t fb_media_cpcl_has_pending(int32_t has_val);
int32_t fb_media_dse_is_forward(int32_t dir, int32_t fwd_dir);
int32_t fb_media_dse_type_match(int32_t want, int32_t all_t, int32_t item_t);
int32_t fb_media_dse_has_child_idx(int32_t idx, int32_t cnt);
int32_t fb_media_dse_back_start(uint32_t cnt);
int32_t fb_media_dse_back_ok(int32_t idx);
int32_t fb_media_dse_append_failed(int32_t ok);
int32_t fb_media_slc_no_channel(int32_t has_ptr);
int32_t fb_media_slc_no_ctx(int32_t has_ptr);
int32_t fb_media_slc_override_valid(int32_t has_pb, int32_t rv_ok, int32_t is_ovr);
int32_t fb_media_slc_has_ws_chan(int32_t has_ptr);
int32_t fb_media_slc_has_ctx(int32_t has_ptr);
int32_t fb_media_slc_default_content(void);
int32_t fb_media_oshc_rv_failed(int32_t failed);
int32_t fb_media_oshc_init_false(void);
int32_t fb_media_oshc_not_impl_ok(uint32_t rv, uint32_t not_impl);
int32_t fb_media_oshc_has_svc(int32_t has_ptr);
int32_t fb_media_oshc_rv_ok(uint32_t rv, uint32_t ok_rv);
int32_t fb_media_oshc_has_scheme(int32_t has_ptr);

/* GARGO Wave 45 (intl/locale, parser/html, xpcom/base): */
uint8_t fb_xpcom_quo_missing_table(uint8_t has);
uint8_t fb_xpcom_quo_has_entry(uint8_t has);
uint8_t fb_xpcom_quo_parse_err(uint8_t is_err);
uint8_t fb_xpcom_quo_has_region(uint8_t present);
uint8_t fb_xpcom_quo_has_script(uint8_t present);
uint8_t fb_xpcom_quo_has_fallback(uint8_t has);
uint8_t fb_xpcom_e2l_use_no_locale(uint8_t ignore_locale);
uint8_t fb_xpcom_e2l_is_same_enc(uint8_t same);
uint8_t fb_xpcom_e2l_lang_missing(uint8_t has);
uint8_t fb_xpcom_e2l_noloc_missing(uint8_t has);
uint8_t fb_xpcom_hsl_has_delegate_drop(uint8_t has);
uint8_t fb_xpcom_hsl_dispatch_failed(uint32_t rv);
uint8_t fb_xpcom_hsl_check_chain_missing(uint8_t has);
uint8_t fb_xpcom_hsl_start_missing(uint8_t has);
uint8_t fb_xpcom_hsl_stop_missing(uint8_t has);
uint8_t fb_xpcom_hsl_data_missing(uint8_t has);
uint8_t fb_xpcom_hsl_fin_missing(uint8_t has);
uint8_t fb_xpcom_hdb_has_link_style(uint8_t has);
uint8_t fb_xpcom_hdb_should_block_sheet(uint8_t is_ok, uint8_t should_block, uint8_t runs_to_comp);
uint8_t fb_xpcom_hdb_has_script_loader(uint8_t has);
uint8_t fb_xpcom_hdb_should_warn_mode(uint8_t has_err, uint8_t is_data);
uint8_t fb_xpcom_hdb_skip_null_principal(uint8_t is_null, uint8_t is_data, uint8_t is_http);
uint32_t fb_xpcom_hdb_inc_pending(uint32_t count);
uint8_t fb_xpcom_cos_is_path_sep(uint8_t ch);
uint8_t fb_xpcom_cos_is_past_phase(uint8_t past);
uint8_t fb_xpcom_cos_missing_list(uint8_t has);
uint8_t fb_xpcom_cos_has_phase_list(uint8_t has);
uint8_t fb_xpcom_cos_phase_in_range(uint64_t phase, uint64_t limit);
uint64_t fb_xpcom_cos_next_phase(uint64_t phase);
uint8_t fb_xpcom_enm_has_static_name(uint8_t has);
uint32_t fb_xpcom_enm_get_module(uint32_t rv);
uint32_t fb_xpcom_enm_get_code(uint32_t rv);
uint8_t fb_xpcom_enm_is_security_mod(uint32_t mod_id, uint32_t sec_mod);
uint8_t fb_xpcom_enm_is_succeeded(uint32_t rv);
uint8_t fb_xpcom_enm_lookup_nspr(uint8_t is_sec, uint8_t is_main);
int32_t fb_xpcom_enm_neg_code(int32_t code);
uint8_t fb_xpcom_enm_has_nspr_name(uint8_t has);
uint8_t fb_xpcom_ira_missing_target(uint8_t has);
uint8_t fb_xpcom_ira_has_first(uint8_t has);
uint8_t fb_xpcom_ira_try_second(uint8_t has_second, uint32_t rv);
uint32_t fb_xpcom_ira_ok_status(void);

/* GARGO Wave 46 (parser/html, xpcom/base, intl/l10n, xpcom/io, xpcom/ds): */
uint8_t fb_xpcom_hm5_has_thread(uint8_t has);
uint8_t fb_xpcom_hp5_zero_len(int32_t len);
uint8_t fb_xpcom_hp5_has_interner(uint8_t has);
uint8_t fb_xpcom_hp5_len_lt_max(uint32_t len);
uint8_t fb_xpcom_nmp_has_input(uint8_t has);
uint8_t fb_xpcom_nmp_has_word(uint8_t ok);
uint8_t fb_xpcom_nmp_has_colon(uint8_t ok);
uint8_t fb_xpcom_nmp_has_int(uint8_t ok);
uint8_t fb_xpcom_nmp_cont_mod_sep(uint8_t sep, uint8_t word);
uint8_t fb_xpcom_flr_ctor_has_errs(uint8_t has);
uint8_t fb_xpcom_flr_text_has_errs(uint8_t has);
uint8_t fb_xpcom_flr_has_src_text(uint8_t empty);
uint8_t fb_xpcom_flr_init_err_flag(void);
uint8_t fb_xpcom_mmf_fd_neg(int32_t fd);
uint8_t fb_xpcom_mmf_stat_bad(int32_t stat_rc, uint8_t is_reg, int64_t st_size, uint64_t max_size);
uint8_t fb_xpcom_mmf_size_zero(uint64_t size);
uint8_t fb_xpcom_mmf_map_ok(uint8_t not_failed);
uint8_t fb_xpcom_mmf_has_prfile(uint8_t has);
uint8_t fb_xpcom_mmf_has_map_size(uint64_t size);
uint64_t fb_xpcom_mmf_zero_size(void);
uint8_t fb_xpcom_ub5_has_more(int32_t start, int32_t end);
int32_t fb_xpcom_ub5_len(int32_t start, int32_t end);
uint8_t fb_xpcom_ub5_should_skip_lf(uint8_t last_cr, uint16_t ch);
int32_t fb_xpcom_ub5_get_start(int32_t start);
int32_t fb_xpcom_ub5_get_end(int32_t end);
int32_t fb_xpcom_ub5_inc_start(int32_t start);
uint8_t fb_xpcom_ob5_tail_alive(uint8_t has_tail, uint64_t refcnt);
uint8_t fb_xpcom_ob5_has_buf(uint8_t has);
uint8_t fb_xpcom_ob5_has_obj(uint8_t has);
uint64_t fb_xpcom_ob5_tail_len(int32_t buf_size, int32_t end);
int32_t fb_xpcom_ob5_new_end(int32_t end, int32_t delta);
uint8_t fb_xpcom_ob5_buf_size_ok(int32_t buf_size, int32_t end);
uint8_t fb_xpcom_ob5_is_ref_one(uint64_t refcnt);
uint8_t fb_xpcom_ob5_has_length(int32_t len);
uint8_t fb_xpcom_prp_get_has_prop(uint8_t has);
uint8_t fb_xpcom_prp_get_found(uint8_t found);
uint8_t fb_xpcom_prp_get_has_val(uint8_t has);
uint8_t fb_xpcom_prp_set_has_prop(uint8_t has);
uint8_t fb_xpcom_prp_undef_has_prop(uint8_t has);
uint8_t fb_xpcom_prp_undef_removed(uint8_t removed);
uint8_t fb_xpcom_prp_has_has_prop(uint8_t has);
uint8_t fb_xpcom_prp_has_contains(uint8_t contains);


/* GARGO Wave 46 (url-classifier, antitracking, docshell, exthandler, xre): */
int32_t fb_media_ucp_should_dispatch_worker(int32_t has_thread);
int32_t fb_media_ucp_is_not_implemented_op(uint32_t op_code);
int32_t fb_media_ucp_has_callback(int32_t has_cb);
int32_t fb_media_ucp_should_notify_error(uint32_t err_code);
int32_t fb_media_ucp_has_update_entries(uint32_t count);
int32_t fb_media_cbal_matches_pb_mode(int32_t is_private, int32_t entry_is_private);
int32_t fb_media_cbal_is_allow_action(uint32_t perm_action, uint32_t allow_action);
int32_t fb_media_cbal_should_bypass_for_scheme(int32_t is_chrome, int32_t is_about);
int32_t fb_media_cbal_should_return_null_for_host(uint64_t host_len);
int32_t fb_media_cbal_can_skip_check(int32_t is_succeeded, int32_t is_allowed);
int32_t fb_media_cbal_should_check_domain(uint64_t domain_len);
int32_t fb_media_sph_should_partition(int32_t allowed, int32_t should_part, int32_t enabled);
int32_t fb_media_sph_needs_partition_key(int32_t force_part, int32_t should_part);
int32_t fb_media_sph_principal_types_match(uint32_t lhs_type, uint32_t rhs_type);
int32_t fb_media_sph_allowlist_lengths_match(uint32_t lhs_len, uint32_t rhs_len);
int32_t fb_media_sph_should_use_foreign_partitioned(uint32_t cookie_behavior, uint32_t partition_foreign, int32_t is_third_party);
int32_t fb_media_sph_should_compute_third_party(int32_t is_parent, int32_t bc_id_nonzero);
int32_t fb_media_sph_is_valid_content_info_match(int32_t attrs_eq, int32_t origin_eq, int32_t spec_ok, int32_t domain_ok, int32_t base_eq);
int32_t fb_media_ping_is_enabled_with_limit(int32_t allow, int32_t max_pings);
int32_t fb_media_ping_can_send_more(int32_t num_pings, int32_t max_pings);
uint32_t fb_media_ping_timeout_ms(void);
int32_t fb_media_ping_should_send_from(int32_t same_origin, int32_t referrer_secure);
int32_t fb_media_ping_should_send_referrer(int32_t same_origin, int32_t referrer_secure);
uint32_t fb_media_ping_sec_flag(int32_t require_same_host, uint32_t same_origin_flag, uint32_t cross_origin_flag);
int32_t fb_media_chs_can_init_content(int32_t is_content_process);
int32_t fb_media_chs_should_use_remote(int32_t is_content_process);
int32_t fb_media_chs_has_more_extensions(int32_t is_mime_info, int32_t has_iter);
int32_t fb_media_chs_is_valid_send_result(int32_t send_ok, int32_t rv_succeeded);
int32_t fb_media_chs_has_handler_app(int32_t has_app);
int32_t fb_media_hsp_within_mime_bounds(uint64_t mime_len, uint64_t max_mime, uint64_t ext_len, uint64_t max_ext);
int32_t fb_media_hsp_within_scheme_bounds(uint64_t scheme_len, uint64_t max_scheme);
int32_t fb_media_hsp_within_ext_bounds(uint64_t ext_len, uint64_t max_ext);
int32_t fb_media_hsp_should_append_ext(uint64_t ext_len, int32_t exists);
int32_t fb_media_hsp_has_primary_ext(uint64_t count);
int32_t fb_media_hsp_is_mime_wrap(int32_t is_mime_info);
int32_t fb_media_eph_can_open_url(int32_t have_handler);
int32_t fb_media_eph_should_skip_async_open(int32_t connected_parent);
int32_t fb_media_eph_can_start_async_open(int32_t was_opened);
int64_t fb_media_eph_default_content_length(void);
int32_t fb_media_eph_should_update_status(int32_t status_succeeded);
int32_t fb_media_lha_use_leaf_name(uint64_t name_len, int32_t has_exec);
int32_t fb_media_lha_exec_pair_state(int32_t has_self, int32_t has_other);
int32_t fb_media_lha_param_count_matches(uint32_t lhs_len, uint32_t rhs_len);
int32_t fb_media_lha_param_in_bounds(uint32_t index, uint32_t length);
int32_t fb_media_lha_can_run_async(int32_t has_exec, uint64_t path_len);
uint32_t fb_media_garg_max_initial_fds(void);
int32_t fb_media_garg_is_valid_fd_count(uint64_t count);
int32_t fb_media_garg_is_valid_fd_index(uint32_t index);
int32_t fb_media_garg_fd_slot_value(uint64_t index, uint64_t count, int32_t fd);
int32_t fb_media_garg_is_shmem_sep(uint8_t ch);
int32_t fb_media_garg_has_shmem_parts(int32_t has_handle_id, int32_t has_size);

/* GARGO Wave 47 (parser/htmlparser, parser/html, xpcom/base, intl/locale): */
uint8_t fb_xpcom_pmu_has_service(uint8_t has);
uint8_t fb_xpcom_pmu_has_bundle_name(uint32_t rv, uint8_t has_bundle);
uint8_t fb_xpcom_pmu_name_succeeded(uint32_t rv);
uint8_t fb_xpcom_pmu_has_bundle_id(uint32_t rv, uint8_t has_bundle);
uint8_t fb_xpcom_pmu_id_succeeded(uint32_t rv);
uint8_t fb_xpcom_pmu_has_prop_file(uint8_t has);
uint8_t fb_xpcom_pmu_has_key(uint8_t has);
uint32_t fb_xpcom_gci_addref_val(void);
uint32_t fb_xpcom_gci_release_val(void);
uint8_t fb_xpcom_gci_has_helper(uint8_t has);
uint32_t fb_xpcom_gci_flags_val(uint32_t flags);
uint32_t fb_xpcom_gci_ok_status(void);
uint8_t fb_xpcom_vsu_has_tab_size(int32_t tab_size);
int32_t fb_xpcom_vsu_body_line(void);
int32_t fb_xpcom_vsu_link_line(void);
int32_t fb_xpcom_vsu_meta_line(void);
uint8_t fb_xpcom_tos_move_from_ok(uint8_t ok);
uint8_t fb_xpcom_tos_move_both_ok(uint8_t ok);
uint8_t fb_xpcom_tos_move_to_ok(uint8_t ok);
uint8_t fb_xpcom_tos_true_ret(void);
uint8_t fb_xpcom_dgc_has_event(uint8_t has);
uint8_t fb_xpcom_dgc_fire_ok(uint8_t ok);
uint32_t fb_xpcom_dgc_run_ok(void);
uint32_t fb_xpcom_dgc_cancel_ok(void);
uint32_t fb_xpcom_at5_table_index(uint32_t scrambled, uint32_t shift);
uint8_t fb_xpcom_at5_has_cached(uint8_t has);
uint8_t fb_xpcom_at5_hash_match(uint32_t cached_hash, uint32_t query_hash);
uint8_t fb_xpcom_at5_key_match(uint8_t hash_eq, uint8_t str_eq);
uint8_t fb_xpcom_at5_is_pow2(uint32_t n);
uint8_t fb_xpcom_ups_search_found(uint8_t found);
uint32_t fb_xpcom_ups_search_ok(void);
uint8_t fb_xpcom_ups_count_nonneg(int32_t count);
uint64_t fb_xpcom_ups_zero_start(void);
uint8_t fb_xpcom_sp5_move_ok(uint8_t ok);
uint8_t fb_xpcom_sp5_flush_ok(uint8_t ok);
uint8_t fb_xpcom_opb_can_recycle(uint64_t len, uint64_t limit);
uint8_t fb_xpcom_opb_runs_to_comp(void);
uint8_t fb_xpcom_opb_should_clear(uint64_t len, uint64_t limit);
uint8_t fb_xpcom_sld_bubbles_flag(void);
uint8_t fb_xpcom_sld_unblock_flag(void);
uint32_t fb_xpcom_sld_ok_status(void);


/* GARGO Wave 47 (alerts, bouncetracking, antitracking, autocomplete, sessionstore): */
int32_t fb_media_alrt_is_initialized(uint64_t id_len);
int32_t fb_media_alrt_use_content_id(int32_t has_principal, int32_t is_content);
int32_t fb_media_alrt_has_tag_name(uint64_t name_len);
int32_t fb_media_alrt_is_actionable(int32_t is_actionable);
int32_t fb_media_alrt_can_init_id(uint64_t id_len);
uint64_t fb_media_alrt_next_count_id(uint64_t prev);
int32_t fb_media_btr_site_active(int32_t is_null, int32_t pred_match);
int32_t fb_media_btr_should_remove_site(int32_t is_null, int32_t attrs_eq);
int32_t fb_media_btr_can_add_activation(int32_t is_null);
int32_t fb_media_btr_should_append_host(int32_t is_null, int32_t already_contains);
int32_t fb_media_btr_matches_any_endpoint(int32_t init_match, int32_t final_match);
int32_t fb_media_cdc_is_enabled_mode(uint32_t mode, uint32_t enabled_mode);
int32_t fb_media_cdc_is_dry_run_mode(uint32_t mode, uint32_t dry_run_mode);
int32_t fb_media_cdc_delete_succeeded(uint32_t failed_flags);
int32_t fb_media_cdc_has_classifier_hits(uint64_t count);
int32_t fb_media_cdc_should_record_event(int32_t is_private);
int64_t fb_media_cdc_bounce_time_sec(int64_t usec);
int32_t fb_media_atoh_should_reject_third_party(int32_t reject_flag);
int32_t fb_media_atoh_exclude_first_party_tracker(int32_t pref_on, int32_t is_tracker);
int32_t fb_media_atoh_should_skip_same_party(int32_t inner_tp, int32_t opener_tp);
int32_t fb_media_atoh_should_allow_access(int32_t is_resolve, int32_t resolve_val);
int32_t fb_media_atoh_is_parent_proc(int32_t is_parent);
int32_t fb_media_acsr_valid_match_index(int32_t index, uint64_t length, int32_t is_insert);
int32_t fb_media_acsr_valid_default_index(int32_t rv_ok, int32_t idx);
int32_t fb_media_acsr_has_error_desc(int32_t rv_ok, uint64_t len);
int32_t fb_media_acsr_use_value_fallback(uint64_t len);
int32_t fb_media_acsr_has_listener(int32_t has_ptr);
int32_t fb_media_acsr_default_removable(void);
int32_t fb_media_bss_should_update(int32_t has_bc, int32_t epoch_eq, int32_t is_replaced, int32_t is_dynamic);
int32_t fb_media_bss_valid_child_offset(int32_t offset);
int32_t fb_media_bss_offset_in_range(int32_t offset, uint64_t length);
int32_t fb_media_bss_is_before_last(int32_t offset, uint64_t length);
int32_t fb_media_bss_has_any_payload(int32_t has_form, int32_t has_scroll);
int32_t fb_media_bss_should_clear_root(int32_t is_top);
int32_t fb_media_sscl_should_collect_window(int32_t is_current, int32_t is_discarded);
int32_t fb_media_sscl_exceeds_form_limit(uint32_t size, uint32_t max_limit);
int32_t fb_media_sscl_should_schedule_timer(int32_t has_timer, int32_t no_auto_updates);
int32_t fb_media_sscl_is_resize_top(int32_t is_resize, int32_t is_top);
int32_t fb_media_sscl_can_record_bc(int32_t has_bc, int32_t is_dynamic);
int32_t fb_media_sscl_merge_history_flag(int32_t prev, int32_t has_change);
int32_t fb_media_ssc_can_send_ipc(int32_t is_content, int32_t can_send);
int32_t fb_media_ssc_should_collect_shistory(int32_t cleared, int32_t requested);
int32_t fb_media_ssc_has_listener(int32_t has_ptr);
int32_t fb_media_ssc_has_change_listener(int32_t has_ptr);
int32_t fb_media_ssc_is_in_process_parent(int32_t has_parent);
int32_t fb_media_ssp_allowed_target(int32_t in_proc, int32_t has_bc, int32_t same_top, int32_t owned_by_proc);
int32_t fb_media_ssp_has_bc(int32_t has_bc);
int32_t fb_media_ssp_should_void_caps(uint64_t caps_len);
int32_t fb_media_ssp_has_new_data(int32_t has_new);
int32_t fb_media_ssp_can_update_bc(int32_t has_bc, int32_t is_allowed);
int32_t fb_media_ssp_is_discarded_lookup(int32_t is_discarded);

/* GARGO Wave 48 (xpcom/ds, xpcom/base, xpcom/io, parser/html): */
uint8_t fb_xpcom_sen_getnext_failed(uint32_t rv);
uint8_t fb_xpcom_sen_tojs_failed(uint8_t ok);
uint32_t fb_xpcom_sen_ok_status(void);
uint8_t fb_xpcom_cct_is_array_flag(uint32_t flags, uint32_t bit);
uint8_t fb_xpcom_cct_is_cc_kind(uint8_t is_cc);
uint8_t fb_xpcom_cct_val_is_gc(uint8_t is_gc);
uint8_t fb_xpcom_cct_id_is_gc(uint8_t is_gc);
uint8_t fb_xpcom_cct_has_obj(uint8_t has);
uint8_t fb_xpcom_cct_has_wrapper(uint8_t has);
uint8_t fb_xpcom_cct_has_tenured(uint8_t has);
uint8_t fb_xpcom_cct_has_func(uint8_t has);
uint8_t fb_xpcom_cct_has_str(uint8_t has);
uint8_t fb_xpcom_ccp_same_isupports(uint8_t same);
uint8_t fb_xpcom_cmp_has_raw_ptr(uint8_t has);
uint8_t fb_xpcom_cmp_has_raw_ptr_err(uint8_t has);
uint8_t fb_xpcom_cmp_has_err_ptr(uint8_t has);
uint32_t fb_xpcom_cmp_null_err(uint32_t err_code);
uint32_t fb_xpcom_cmp_null_err2(uint32_t err_code);
uint8_t fb_xpcom_ptu_wrap_long_lines(uint8_t wrap);
int32_t fb_xpcom_ptu_link_line(void);
int32_t fb_xpcom_ptu_body_line(void);
uint8_t fb_xpcom_iru_has_source(uint8_t has);
uint8_t fb_xpcom_iru_has_factory(uint8_t has);
uint8_t fb_xpcom_iru_status_failed(uint32_t rv);
uint8_t fb_xpcom_iru_has_err_ptr(uint8_t has);
uint32_t fb_xpcom_iru_null_err(uint32_t err_code);
uint8_t fb_xpcom_iou_has_in_stream(uint8_t has);
uint8_t fb_xpcom_iou_has_out_stream(uint8_t has);
uint32_t fb_xpcom_iou_in_ok(void);
uint32_t fb_xpcom_iou_out_ok(void);
uint8_t fb_xpcom_uug_gen_failed(uint32_t rv);
uint8_t fb_xpcom_toa_has_iter(uint8_t has);
uint8_t fb_xpcom_toa_should_adjust(uint64_t pos, uint64_t mod_pos);
uint64_t fb_xpcom_toa_adjust_pos(uint64_t pos, int64_t adj);
uint8_t fb_xpcom_toa_clear_has_iter(uint8_t has);
uint64_t fb_xpcom_toa_zero_pos(void);
uint8_t fb_xpcom_toa_valid_adj(int64_t adj);
int32_t fb_xpcom_dub_new_len(int32_t end, int32_t start);
uint8_t fb_xpcom_dub_has_obj(uint8_t has);
uint64_t fb_xpcom_dub_byte_len(int32_t len);
int32_t fb_xpcom_dub_start_offset(int32_t start);


/* GARGO Wave 48 (alerts, backgroundtasks, credentialmgmt, extensions): */
int32_t fb_media_alsv_should_report_closed(int32_t shown, int32_t already_reported);
int32_t fb_media_alsv_should_capture(int32_t enabled, int32_t actionable, int32_t in_pb, int32_t has_prin, int32_t prin_pb);
int32_t fb_media_alsv_can_show_now(int32_t is_shutdown);
int32_t fb_media_alsv_use_system_backend(int32_t pref_on);
int32_t fb_media_alsv_has_backend(int32_t has_ptr);
int32_t fb_media_alsv_combine_suppress(int32_t prev, int32_t suppress);
int32_t fb_media_xula_is_same_window(int32_t cur_eq);
int32_t fb_media_xula_should_queue_persistent(int32_t req_interact, int32_t already_named, int32_t active_count, int32_t max_count);
int32_t fb_media_xula_should_suppress_dnd(int32_t dnd_on);
int32_t fb_media_xula_has_pending(uint64_t count);
uint32_t fb_media_xula_next_persistent_count(uint32_t count, int32_t delta);
int32_t fb_media_xula_is_private_feature(int32_t in_pb);
int32_t fb_media_bgtr_should_add_sleep(uint32_t sleep_ms);
int32_t fb_media_bgtr_telemetry_enabled(int32_t upload_on, int32_t fog_port);
int32_t fb_media_bgtr_should_add_metrics_id(uint64_t id_len, int32_t telemetry_on);
int32_t fb_media_bgtr_rv_ok(int32_t succeeded);
int32_t fb_media_bgtr_launch_ok(int32_t is_err);
int32_t fb_media_icrm_is_nsresult_resp(uint32_t resp_type, uint32_t nsres_type);
int32_t fb_media_icrm_is_bc_resp(uint32_t resp_type, uint32_t bc_type);
int32_t fb_media_icrm_has_valid_popup_bc(int32_t has_mgr, int32_t has_bc, int32_t has_chrome_bc);
int32_t fb_media_icrm_has_pending_promise(int32_t is_some);
int32_t fb_media_icrm_has_override_account(int32_t was_passed);
int32_t fb_media_icrm_has_singleton(int32_t has_ptr);
int32_t fb_media_earq_is_plain_target(uint64_t obj_type_len);
int32_t fb_media_earq_request_type_valid(uint32_t req_type);
int32_t fb_media_earq_need_sw_info(int32_t has_client_info, int32_t has_sw_info);
int32_t fb_media_earq_has_err(int32_t is_err);
int32_t fb_media_earq_has_listener(int32_t has_ptr);
uint64_t fb_media_earq_sw_desc_id(uint64_t id);
int32_t fb_media_ebrs_is_allowed(void);
int32_t fb_media_ebrs_need_color_mgmt(int32_t has_ptr);
int32_t fb_media_ebrs_has_global(int32_t has_ptr);
int32_t fb_media_ebrs_has_browser(int32_t has_ptr);
int32_t fb_media_eevm_can_release(int32_t is_empty);
int32_t fb_media_eevm_valid_callback(int32_t has_cb);
int32_t fb_media_eevm_should_track_wakeup(int32_t failed, uint64_t obj_type_len);
int32_t fb_media_eevm_has_any_listeners(int32_t is_empty);
int32_t fb_media_eevm_should_untrack_wakeup(uint64_t obj_type_len);
int32_t fb_media_eevm_has_entry(int32_t found);
int32_t fb_media_eprt_is_object_desc(int32_t is_obj);
int32_t fb_media_eprt_init_ok(int32_t init_ok);
int32_t fb_media_eprt_has_browser(int32_t has_ptr);
int32_t fb_media_eprt_has_descriptor(int32_t has_ptr);
int32_t fb_media_eprt_has_global(int32_t has_ptr);
int32_t fb_media_stfl_has_actor(int32_t has_ptr);
int32_t fb_media_stfl_is_alive(int32_t has_wrapper, int32_t allowed);
int32_t fb_media_stfl_endpoint_valid(int32_t is_valid);
int32_t fb_media_stfl_use_content_child(int32_t has_cc);
int32_t fb_media_stfl_has_buffer(int32_t has_buf);
int32_t fb_media_stfl_can_set_error(uint64_t err_len);
int32_t fb_media_stfl_write_ok(int32_t append_ok);

/* GARGO Wave 49 (intl/l10n, parser/html, xpcom/io): */
uint8_t fb_xpcom_loc3_is_utf8_key(uint8_t is_utf8);
uint8_t fb_xpcom_loc3_args_not_null(uint8_t is_null);
uint8_t fb_xpcom_loc3_attr_cap_ok(uint8_t ok);
uint8_t fb_xpcom_loc3_msg_cap_ok(uint8_t ok);
uint8_t fb_xpcom_loc3_msg_present(uint8_t present);
uint8_t fb_xpcom_loc3_msg_val_ok(uint8_t is_void);
uint8_t fb_xpcom_loc3_msg_has_attrs(uint8_t is_empty);
uint8_t fb_xpcom_loc3_api_enabled(uint8_t doc_ok, uint8_t is_chrome);
uint8_t fb_xpcom_loc3_locales_passed(uint8_t passed);
uint8_t fb_xpcom_loc3_ctor_ok(uint8_t ok);
uint8_t fb_xpcom_loc3_has_obs(uint8_t has);
uint8_t fb_xpcom_loc3_args_passed(uint8_t passed);
uint8_t fb_xpcom_loc3_fmt_sync_ok(uint8_t ok);
uint8_t fb_xpcom_loc3_is_sys_principal(uint8_t has_p, uint8_t is_sys);
uint8_t fb_xpcom_hp_has_spec_tok(uint8_t has);
uint8_t fb_xpcom_hp_is_about_blank(uint8_t blank);
uint8_t fb_xpcom_hp_has_stream_ch(uint8_t has);
uint8_t fb_xpcom_hp_can_unblock(int32_t blocked);
int32_t fb_xpcom_hp_dec_blocked(int32_t blocked);
uint8_t fb_xpcom_hp_should_resume(int32_t blocked, uint8_t has_exec);
uint8_t fb_xpcom_hp_has_exec_cont(uint8_t has);
int32_t fb_xpcom_hp_inc_blocked(int32_t blocked);
uint8_t fb_xpcom_hp_exec_failed(uint32_t rv);
uint8_t fb_xpcom_hp_exec_complete(uint8_t done);
uint8_t fb_xpcom_hp_is_doc_close(uint8_t last_call, uint8_t is_empty, uint8_t has_key);
uint8_t fb_xpcom_hp_can_parse_close(int32_t blocked, uint8_t in_write, uint8_t flushing);
uint8_t fb_xpcom_hp_src_is_empty(uint8_t empty);
uint8_t fb_xpcom_hp_should_cont_tok(int32_t blocked, uint8_t has_more);
uint8_t fb_xpcom_sis_cloneable_ok(uint8_t has_s, uint8_t same_id);
uint8_t fb_xpcom_sis_serial_ok(uint8_t has_s, uint8_t same_id);
uint8_t fb_xpcom_sis_seekable_ok(uint8_t has_s, uint8_t same_id);
uint8_t fb_xpcom_sis_tellable_ok(uint8_t has_s, uint8_t same_id);
uint8_t fb_xpcom_sis_async_ok(uint8_t has_s, uint8_t same_id);
uint8_t fb_xpcom_sis_not_exact(uint8_t exact);
uint8_t fb_xpcom_sis_avail_closed(uint8_t closed);
uint8_t fb_xpcom_sis_is_stream_closed(uint32_t rv, uint32_t closed_code);
uint8_t fb_xpcom_sis_status_closed(uint8_t closed);
uint8_t fb_xpcom_sis_read_closed(uint8_t closed);
uint32_t fb_xpcom_sis_clamp_read_count(uint64_t cur, uint32_t count, uint64_t start, uint64_t len);
uint8_t fb_xpcom_sis_count_zero(uint32_t count);
uint8_t fb_xpcom_sis_eof_read(uint32_t rv, uint32_t bytes);
uint8_t fb_xpcom_sis_wait_cb_conflict(uint8_t has_cur, uint8_t has_new, uint8_t same);


/* GARGO Wave 49 (content-classifier, finalization, gecko-trace, ml, mozintl, processtools): */
uint32_t fb_media_ccpm_normalize_mode(uint32_t raw);
int32_t fb_media_ccpm_should_append_exceptions(uint64_t len);
int32_t fb_media_ccpm_add_minor_exceptions(int32_t baseline, int32_t convenience);
int32_t fb_media_ccpm_any_enabled(uint64_t normal_len, uint64_t pbm_len);
int32_t fb_media_ccpm_can_schedule_sync(int32_t already_scheduled);
int32_t fb_media_ccpm_is_mode_on(uint32_t mode);
int32_t fb_media_fws_should_notify(int32_t has_event, int32_t shutting_down);
int32_t fb_media_fws_has_zero_args(uint32_t argc);
int32_t fb_media_fws_has_event(int32_t has_ptr);
int32_t fb_media_fws_can_define_obj(int32_t has_obj);
int32_t fb_media_fws_has_obs(int32_t has_ptr);
int32_t fb_media_fws_is_undefined(int32_t is_undef);
uint32_t fb_media_gtr_to_otel_level(uint32_t moz_level);
uint32_t fb_media_gtr_to_moz_level(uint32_t otel_level);
int32_t fb_media_gtr_is_supported_process(int32_t is_def, int32_t is_content, int32_t is_util);
int32_t fb_media_gtr_has_active_span(int32_t has_span);
int32_t fb_media_gtr_tracing_enabled(int32_t pref_on);
int32_t fb_media_gtr_is_parent_or_content(int32_t is_def, int32_t is_content);
int32_t fb_media_mlu_has_phys_mem(uint64_t bytes);
int32_t fb_media_mlu_collect_ok(int32_t succeeded);
int32_t fb_media_mlu_sysinfo_ok(int32_t rc);
uint64_t fb_media_mlu_avail_bytes(uint64_t free_ram, uint64_t mem_unit);
uint8_t fb_media_mlu_default_cpu_count(uint8_t cores);
int32_t fb_media_hwic_bind_ok(int32_t bound);
int32_t fb_media_hwic_has_lib(int32_t has_ptr);
int32_t fb_media_hwic_has_devices(uint64_t count);
int32_t fb_media_hwic_valid_task(uint64_t task_len);
int32_t fb_media_hwic_valid_id(uint64_t id_len);
int32_t fb_media_tgp_has_keepalive(int32_t has_ptr);
int32_t fb_media_tgp_is_load_success(uint32_t resp_type, uint32_t ok_type);
int32_t fb_media_tgp_need_actor_gone(int32_t loaded_none, int32_t fail_none);
int32_t fb_media_tgp_should_delay_release(uint32_t grace_ms);
int32_t fb_media_tgp_is_retired(int32_t weak_null);
int32_t fb_media_tgp_has_delta_handler(int32_t has_fn);
int32_t fb_media_mih_is_object_val(int32_t is_obj);
int32_t fb_media_mih_has_unwrapped(int32_t has_ptr);
int32_t fb_media_mih_is_string_val(int32_t is_str);
int32_t fb_media_mih_init_ok(int32_t ok);
int32_t fb_media_mih_define_ok(int32_t ok);
uint32_t fb_media_pip_timeout_ms(void);
int32_t fb_media_pip_can_send_now(int32_t can_send);
int32_t fb_media_pip_should_send_request(int32_t awaiting);
int32_t fb_media_pip_has_reply_value(int32_t is_resolve, int32_t is_some);
int32_t fb_media_pip_should_clear_actors(int32_t is_empty);
int32_t fb_media_pip_has_actors(int32_t has_ptr);
int32_t fb_media_pic_rv_failed(int32_t failed);
int32_t fb_media_pic_dispatch_failed(int32_t failed);
int32_t fb_media_pic_valid_actor_id(uint32_t actor_id);
int32_t fb_media_pic_has_requests(uint64_t count);
int32_t fb_media_pic_is_known_actor(uint32_t actor_id);
uint32_t fb_media_pic_default_unknown_id(void);

/* GARGO Wave 50 (parser/html, xpcom/base): */
uint8_t fb_xpcom_toe_should_clear_ops(uint8_t terminated, uint32_t flush_state);
uint8_t fb_xpcom_toe_need_state_err(uint8_t has_doc_shell, uint8_t has_window, uint8_t is_ext_view_src);
uint8_t fb_xpcom_toe_is_broken_or_term(uint8_t terminated, uint32_t broken_rv);
uint8_t fb_xpcom_toe_should_start_layout(uint8_t destroying, uint8_t layout_started);
uint8_t fb_xpcom_toe_should_cancel_bg_runner(uint8_t is_empty, uint8_t has_runner);
uint8_t fb_xpcom_toe_need_bg_flush(uint8_t has_doc, uint8_t is_bg_win);
uint8_t fb_xpcom_toe_is_init_flush(uint32_t flush_type, uint32_t threshold);
uint8_t fb_xpcom_toe_can_dispatch_term(uint8_t has_parser, uint8_t has_doc);
uint8_t fb_xpcom_toe_has_bg_list_node(uint8_t has_list, uint8_t in_list);
uint8_t fb_xpcom_hl2_has_pending_chars(int32_t cstart, int32_t pos);
uint8_t fb_xpcom_hl2_is_cr_u16(uint16_t c);
int32_t fb_xpcom_hl2_next_char_idx(int32_t i);
int32_t fb_xpcom_hl2_char_run_len(int32_t end_pos, int32_t start_pos);
int32_t fb_xpcom_hl2_next_line_num(int32_t line);
uint32_t fb_xpcom_hl2_next_handle_idx(uint32_t used);
uint8_t fb_xpcom_hl2_need_flush_ops(uint8_t is_empty);
uint8_t fb_xpcom_hl2_should_add_base(uint8_t seen_base);
int32_t fb_xpcom_hl2_buf_copy_len(int32_t len);
uint8_t fb_xpcom_cc2_log_this_cc(uint8_t log_all, uint8_t log_this_thread, int32_t shutdown_count, uint8_t log_shutdown, int32_t log_shutdown_skip);
uint8_t fb_xpcom_cc2_all_traces(uint8_t all_traces_all, uint8_t is_shutdown, uint8_t all_traces_shutdown);
uint8_t fb_xpcom_cc2_lss_valid(uint32_t rv, int32_t lss);
uint8_t fb_xpcom_cc2_log_this_thread(uint8_t thread_log, uint8_t proc_log);
uint8_t fb_xpcom_cc2_need_win_log_skip(uint8_t log_win_only, uint8_t is_main, uint32_t win_count);
uint8_t fb_xpcom_cc2_is_slow_checkpoint(double dur_ms);
uint8_t fb_xpcom_cc2_is_env_set(uint8_t ptr_non_null);
uint8_t fb_xpcom_cc2_is_log_all_proc(int32_t cmp_res);
uint8_t fb_xpcom_cc2_nursery_has_room(uint32_t count, uint32_t cap);
uint8_t fb_xpcom_si2_is_new_core(uint32_t mask, uint32_t m);
uint32_t fb_xpcom_si2_merge_mask(uint32_t mask, uint32_t m);
int32_t fb_xpcom_si2_inc_cores(int32_t cores);
int32_t fb_xpcom_si2_valid_speed(int32_t cpu_speed);
uint8_t fb_xpcom_si2_has_nonneg_i32(int32_t val);
uint8_t fb_xpcom_si2_elf_dyn_valid(uint64_t verdef_ptr, uint64_t verdefnum, uint64_t strtab_ptr);
uint64_t fb_xpcom_si2_resolve_elf_addr(uint64_t ptr, uint64_t base);
uint8_t fb_xpcom_si2_has_verdef_cnt(uint16_t cnt);
uint8_t fb_xpcom_si2_is_better_ver(uint8_t has_highest, int32_t cmp_res);
uint8_t fb_xpcom_tr2_skip_dump_header(uint8_t log_leaks_only, uint8_t have_leaks);
uint8_t fb_xpcom_tr2_should_dump_entry(uint8_t have_leaks, uint64_t creates);
uint8_t fb_xpcom_tr2_should_dump_sorted(uint8_t log_leaks_only, uint8_t leaked);
uint8_t fb_xpcom_tr2_need_new_bloat(uint8_t has_entry, uint32_t inst_size);
int64_t fb_xpcom_tr2_total_leaked_bytes(uint8_t is_total, int64_t total_leaked, int64_t num_leaked, uint32_t class_size);
uint8_t fb_xpcom_tr2_dump_missing(uint8_t has_log, uint8_t has_view);
uint64_t fb_xpcom_tr2_add_stat_count(uint64_t a, uint64_t b);
uint8_t fb_xpcom_tr2_is_not_total(int32_t cmp_total);
uint8_t fb_xpcom_tr2_only_string_buf(uint8_t has_types, uint32_t count, uint8_t contains_sb);


/* GARGO Wave 50 (uniffi-js, ml/ipc, url-classifier, extensions, xre): */
int32_t fb_media_ufc_has_error_buf(int32_t has_data);
int32_t fb_media_ufc_error_failed(int32_t failed);
int32_t fb_media_ufc_dispatch_failed(int32_t failed);
int32_t fb_media_ufc_status_class(int8_t code, int8_t ok_code, int8_t err_code);
int32_t fb_media_ufc_future_code_class(int8_t code, int8_t ready_code, int8_t maybe_code);
int32_t fb_media_ufc_has_err_buf_set(int32_t is_set);
uint64_t fb_media_ufcb_tag_handle(uint64_t addr);
uint64_t fb_media_ufcb_untag_handle(uint64_t handle);
int32_t fb_media_ufcb_has_handler(int32_t has_ptr);
int32_t fb_media_ufcb_has_global(int32_t has_ptr);
int32_t fb_media_ufcb_has_promise(int32_t has_ptr);
int32_t fb_media_ufcb_init_ok(int32_t ok);
int32_t fb_media_ufp_range_valid(uint32_t pos, uint64_t buf_len);
int32_t fb_media_ufp_same_type(int32_t eq);
int32_t fb_media_ufp_status_ok(int8_t code, int8_t ok_code);
uint32_t fb_media_ufp_pointer_size(void);
int32_t fb_media_ufp_has_type(int32_t has_ptr);
int32_t fb_media_ufs_has_sync_handler(int32_t has_ptr);
int32_t fb_media_ufs_has_async_handler(int32_t has_ptr);
int32_t fb_media_ufs_has_pointer(int32_t is_some);
int32_t fb_media_ufs_write_ok(int32_t ok);
int32_t fb_media_ufs_handle_nonzero(uint64_t handle);
int32_t fb_media_hwip_is_up(int32_t has_ka, int32_t ka_alive, int32_t has_actor);
int32_t fb_media_hwip_budget_exhausted(uint32_t restarts, uint32_t max_restarts);
uint32_t fb_media_hwip_next_restarts(uint32_t restarts, int32_t is_normal_shutdown);
int32_t fb_media_hwip_has_actor(int32_t has_ptr);
int32_t fb_media_hwip_has_manager(int32_t has_ptr);
int32_t fb_media_hwip_should_bump_on_cancel(int32_t has_ka);
int32_t fb_media_uctu_valid_name(uint64_t name_len);
int32_t fb_media_uctu_valid_wait_pair(uint64_t names_len, uint64_t waits_len);
int32_t fb_media_uctu_valid_hash32(uint64_t name_len, uint64_t hash_len);
int32_t fb_media_uctu_lengths_match(uint64_t lhs, uint64_t rhs);
int32_t fb_media_uctu_has_cache_duration(uint32_t sec);
int32_t fb_media_uctu_has_singleton(int32_t has_ptr);
int32_t fb_media_eab_is_optional_null(int32_t ret_opt, int32_t is_null_or_undef);
int32_t fb_media_eab_is_string_val(int32_t is_str);
int32_t fb_media_eab_is_bool_val(int32_t is_bool);
int32_t fb_media_eab_is_callable_last(int32_t is_obj, int32_t is_callable);
int32_t fb_media_eab_has_callback(int32_t has_cb);
int32_t fb_media_eab_rv_failed(int32_t failed);
int32_t fb_media_prst_valid_backup_name(int32_t err_failed, uint64_t name_len);
int32_t fb_media_prst_dir_already_ok(int32_t rv_failed, int32_t is_dir);
int32_t fb_media_prst_has_watcher(int32_t has_ptr);
int32_t fb_media_prst_has_startup(int32_t has_ptr);
int32_t fb_media_prst_rv_failed(int32_t failed);
int32_t fb_media_prst_has_window(int32_t has_ptr);
int32_t fb_media_x11e_can_query_exts(int32_t is_empty, int32_t has_display);
int32_t fb_media_x11e_is_core_request(uint32_t req_code);
int32_t fb_media_x11e_opcode_matches(int32_t ext_opcode, int32_t req_code);
int32_t fb_media_x11e_has_message(uint64_t msg_len);
int32_t fb_media_x11e_has_buffer_text(uint8_t first_byte);

/* GARGO Wave 51 (xpcom/base, intl/strres, parser/htmlparser): */
uint8_t fb_xpcom_cla_is_comment_char(uint8_t c);
uint8_t fb_xpcom_cla_can_match_lit(uint64_t lit_len, uint64_t buf_len, uint64_t curr);
uint8_t fb_xpcom_cla_is_ws_char(uint8_t c);
uint8_t fb_xpcom_cla_is_cr(uint8_t c);
uint8_t fb_xpcom_cla_is_lf(uint8_t c);
uint8_t fb_xpcom_cla_need_skip_cr(uint64_t curr, uint64_t len, uint8_t c);
uint8_t fb_xpcom_cla_is_eof_or_not_lf(uint64_t curr, uint64_t len, uint8_t c);
uint64_t fb_xpcom_cla_advance_by(uint64_t curr, uint64_t delta);
uint64_t fb_xpcom_cla_rem_len(uint64_t buf_len, uint64_t curr);
uint8_t fb_xpcom_cla_is_empty_span(uint8_t end_eq_begin);
uint8_t fb_xpcom_cla_is_uninit(uint8_t initialized);
uint8_t fb_xpcom_sb_is_unshared_ref(uint32_t ref_cnt);
uint64_t fb_xpcom_sb_size_if_unshared(uint32_t ref_cnt, uint64_t size);
uint8_t fb_xpcom_sb_is_shared_ref(uint32_t ref_cnt);
uint32_t fb_xpcom_sb_reported_ref_cnt(uint32_t ref_cnt);
uint64_t fb_xpcom_sb_add_size(uint64_t a, uint64_t b);
uint8_t fb_xpcom_sb_has_props(uint8_t has_props);
uint8_t fb_xpcom_sb_has_string_map(uint8_t has_map);
uint8_t fb_xpcom_sb_has_shared_size(uint64_t sz);
uint8_t fb_xpcom_sb_is_parent_shared(uint8_t is_parent);
uint64_t fb_xpcom_sb_base_size_excl(void);
uint8_t fb_xpcom_sb_has_handle(uint8_t has_h);
uint8_t fb_xpcom_ed_use_stack_slots(uint64_t size, uint64_t slots);
uint8_t fb_xpcom_ed_has_catalog(uint8_t has_cat);
uint8_t fb_xpcom_ed_file_name_empty(uint8_t is_empty);
uint8_t fb_xpcom_ed_has_dtd_url(uint8_t has_url);
uint8_t fb_xpcom_ed_can_free_parser(uint8_t has_sandbox, uint8_t has_parser);
uint8_t fb_xpcom_ed_is_idx_valid(int32_t idx);
uint8_t fb_xpcom_ed_has_driver(uint8_t has_drv);
uint32_t fb_xpcom_ed_len_to_u32(int32_t len);
uint8_t fb_xpcom_ed_is_stack_limit(uint64_t size);
uint8_t fb_xpcom_ed_need_dtd_lookup(uint8_t has_cat, uint8_t empty_name);
uint8_t fb_xpcom_ed_has_sink(uint8_t has_self, uint8_t has_sink);
uint8_t fb_xpcom_ccjc_has_incumbent(uint8_t has_inc);
uint8_t fb_xpcom_ccjc_need_sched_wrap(uint8_t has_state, uint8_t has_maybe);
uint8_t fb_xpcom_ccjc_has_sched_res(uint8_t has_res);
uint8_t fb_xpcom_ccjc_is_js_microtask(uint8_t is_js);
uint8_t fb_xpcom_ccjc_has_runnable(uint8_t has_mtr);
uint32_t fb_xpcom_ccjc_inc_dbg_depth(uint32_t depth);
uint32_t fb_xpcom_ccjc_dec_dbg_depth(uint32_t depth);
uint8_t fb_xpcom_ccjc_is_unhandled_state(uint32_t state, uint32_t unhandled);
uint8_t fb_xpcom_ccjc_can_clear_pending(uint64_t idx, uint64_t len, uint8_t same_ptr);
uint32_t fb_xpcom_ccjc_next_u32_idx(uint32_t i);
uint8_t fb_xpcom_ccjc_should_notify_rej(uint8_t muted);
uint8_t fb_xpcom_ccjc_has_suppressed_tasks(uint8_t has_sup);


/* GARGO Wave 51 (bouncetracking, hangmonitor, find, llama, remote, uniffi, crashreporter, gdk, preload): */
int32_t fb_media_bts_should_track(int32_t is_content, int32_t is_http_or_https);
int32_t fb_media_bts_has_principal(int32_t has_ptr);
int32_t fb_media_bts_has_uri(int32_t has_ptr);
int32_t fb_media_bts_host_nonzero(uint64_t len);
int32_t fb_media_bts_should_normalize(int32_t is_null);
int32_t fb_media_han_bool_flag(int32_t val);
int32_t fb_media_han_erased_one(uint64_t count);
int32_t fb_media_han_is_empty(int32_t empty);
int32_t fb_media_han_inserted(int32_t ok);
int32_t fb_media_han_has_annotators(int32_t empty);
int32_t fb_media_fns_default_wrap(void);
int32_t fb_media_fns_default_backwards(void);
int32_t fb_media_fns_default_entire_word(void);
int32_t fb_media_fns_default_match_case(void);
int32_t fb_media_fns_bool_val(int32_t v);
int32_t fb_media_fns_has_out_ptr(int32_t has_ptr);
uint32_t fb_media_lrl_log_level_class(uint32_t ggml_level);
int32_t fb_media_lrl_has_lib(int32_t has_ptr);
int32_t fb_media_lrl_link_status_state(uint32_t status, uint32_t ok_val, uint32_t fail_val);
int32_t fb_media_lrl_has_path(uint64_t path_len);
int32_t fb_media_lrl_link_succeeded(uint32_t res, uint32_t ok_val);
int32_t fb_media_lrl_should_disable_metal(int32_t is_content, int32_t rosetta_flag);
uint32_t fb_media_rmu_to_le32(uint32_t x);
int32_t fb_media_rmu_has_cwd(int32_t has_ptr);
int32_t fb_media_rmu_need_startup_token(int32_t idx, int32_t has_token);
uint64_t fb_media_rmu_calc_buf_size(uint64_t argv_len, uint64_t argc);
int32_t fb_media_rmu_has_args(int32_t argc);
int32_t fb_media_orb_alloc_ok(int8_t status_code);
int32_t fb_media_orb_should_free_other(int32_t is_self);
int32_t fb_media_orb_should_free_data(int32_t is_valid);
int32_t fb_media_orb_free_ok(int8_t status_code);
int32_t fb_media_orb_has_obj(int32_t has_ptr);
uint64_t fb_media_orb_copy_len(uint64_t len);
int32_t fb_media_efp_can_start_object(int32_t already_in_obj);
int32_t fb_media_efp_can_end_object(int32_t in_obj);
int32_t fb_media_efp_reject_non_string(void);
int32_t fb_media_efp_has_annotation(int32_t is_some);
int32_t fb_media_efp_parse_ok(int32_t ok);
int32_t fb_media_efp_string_ok(void);
int32_t fb_media_gdkh_found_offset(int32_t idx, int32_t not_found);
int32_t fb_media_gdkh_has_errno(int32_t err);
int32_t fb_media_gdkh_has_prefix(int32_t ok);
int32_t fb_media_gdkh_is_x11_msg(int32_t has_match);
int32_t fb_media_gdkh_has_sync_env(int32_t has_env);
int32_t fb_media_fprl_is_2xx_status(uint32_t status);
int32_t fb_media_fprl_has_early_hints(uint64_t id);
int32_t fb_media_fprl_policy_accepted(int32_t rv_ok, int32_t accepted);
int32_t fb_media_fprl_can_consume(int32_t failed);
int32_t fb_media_fprl_has_listener(int32_t has_ptr);
int32_t fb_media_fprl_has_document(int32_t has_ptr);
int32_t fb_media_fprl_has_window(int32_t has_ptr);

#if defined(__cplusplus) && (__cplusplus >= 201103L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201103L))
static_assert(sizeof(FbSurfaceStats) == 80 && alignof(FbSurfaceStats) == 8, "FbSurfaceStats ABI mismatch");
static_assert(sizeof(FbCacheStats) == 64 && alignof(FbCacheStats) == 8, "FbCacheStats ABI mismatch");
static_assert(sizeof(FbSpan) == 8 && alignof(FbSpan) == 4, "FbSpan ABI mismatch");
static_assert(sizeof(FbParsedUrl) == 52 && alignof(FbParsedUrl) == 4, "FbParsedUrl ABI mismatch");
static_assert(sizeof(FbHttpHeader) == 16 && alignof(FbHttpHeader) == 4, "FbHttpHeader ABI mismatch");
static_assert(sizeof(FbHttpResponseHead) == 40 && alignof(FbHttpResponseHead) == 8, "FbHttpResponseHead ABI mismatch");
static_assert(sizeof(FbParsedMime) == 36 && alignof(FbParsedMime) == 4, "FbParsedMime ABI mismatch");
static_assert(sizeof(FbDnsStats) == 80 && alignof(FbDnsStats) == 8, "FbDnsStats ABI mismatch");
static_assert(sizeof(FbDnsResult) == 40 && alignof(FbDnsResult) == 8, "FbDnsResult ABI mismatch");
static_assert(sizeof(FbCookieStats) == 64 && alignof(FbCookieStats) == 8, "FbCookieStats ABI mismatch");
static_assert(sizeof(FbFilterStats) == 64 && alignof(FbFilterStats) == 8, "FbFilterStats ABI mismatch");
static_assert(sizeof(FbHpackHeader) == 16 && alignof(FbHpackHeader) == 4, "FbHpackHeader ABI mismatch");
static_assert(sizeof(FbHpackStats) == 64 && alignof(FbHpackStats) == 8, "FbHpackStats ABI mismatch");
static_assert(sizeof(FbEtldStats) == 64 && alignof(FbEtldStats) == 8, "FbEtldStats ABI mismatch");
static_assert(sizeof(FbBidiRun) == 24 && alignof(FbBidiRun) == 8, "FbBidiRun ABI mismatch");
static_assert(sizeof(FbLineBreak) == 16 && alignof(FbLineBreak) == 8, "FbLineBreak ABI mismatch");
static_assert(sizeof(FbCacheControl) == 64 && alignof(FbCacheControl) == 8, "FbCacheControl ABI mismatch");
static_assert(sizeof(FbHstsDirective) == 16 && alignof(FbHstsDirective) == 8, "FbHstsDirective ABI mismatch");
static_assert(sizeof(FbCspSummary) == 16 && alignof(FbCspSummary) == 4, "FbCspSummary ABI mismatch");
static_assert(sizeof(FbWsFrameHeader) == 24 && alignof(FbWsFrameHeader) == 8, "FbWsFrameHeader ABI mismatch");
static_assert(sizeof(FbHttp1Status) == 32 && alignof(FbHttp1Status) == 8, "FbHttp1Status ABI mismatch");
static_assert(sizeof(FbQcmsProfileInfo) == 16 && alignof(FbQcmsProfileInfo) == 4, "FbQcmsProfileInfo ABI mismatch");
static_assert(sizeof(FbMp4Summary) == 24 && alignof(FbMp4Summary) == 8, "FbMp4Summary ABI mismatch");
static_assert(sizeof(FbAvifDims) == 16 && alignof(FbAvifDims) == 4, "FbAvifDims ABI mismatch");
static_assert(sizeof(FbMediaTypeBounds) == 56 && alignof(FbMediaTypeBounds) == 8, "FbMediaTypeBounds ABI mismatch");
static_assert(sizeof(FbTokenValueBounds) == 48 && alignof(FbTokenValueBounds) == 8, "FbTokenValueBounds ABI mismatch");
static_assert(sizeof(FbNameValueBounds) == 40 && alignof(FbNameValueBounds) == 8, "FbNameValueBounds ABI mismatch");
static_assert(sizeof(FbTokenItemBounds) == 32 && alignof(FbTokenItemBounds) == 8, "FbTokenItemBounds ABI mismatch");
static_assert(sizeof(FbUrlPathBounds) == 24 && alignof(FbUrlPathBounds) == 4, "FbUrlPathBounds ABI mismatch");
static_assert(sizeof(FbUrlFileNameBounds) == 16 && alignof(FbUrlFileNameBounds) == 4, "FbUrlFileNameBounds ABI mismatch");
static_assert(sizeof(FbUrlFilePathBounds) == 24 && alignof(FbUrlFilePathBounds) == 4, "FbUrlFilePathBounds ABI mismatch");
static_assert(sizeof(FbUrlUserInfoBounds) == 16 && alignof(FbUrlUserInfoBounds) == 4, "FbUrlUserInfoBounds ABI mismatch");
static_assert(sizeof(FbUrlServerInfoBounds) == 16 && alignof(FbUrlServerInfoBounds) == 4, "FbUrlServerInfoBounds ABI mismatch");
static_assert(sizeof(FbUrlAuthorityBounds) == 32 && alignof(FbUrlAuthorityBounds) == 4, "FbUrlAuthorityBounds ABI mismatch");
static_assert(sizeof(FbUrlHeadBounds) == 24 && alignof(FbUrlHeadBounds) == 4, "FbUrlHeadBounds ABI mismatch");
static_assert(sizeof(FbUrlAuthPathBounds) == 16 && alignof(FbUrlAuthPathBounds) == 4, "FbUrlAuthPathBounds ABI mismatch");
static_assert(sizeof(FbDigestChallenge) == 40 && alignof(FbDigestChallenge) == 4, "FbDigestChallenge ABI mismatch");
static_assert(sizeof(FbCoalesceResult) == 16 && alignof(FbCoalesceResult) == 4, "FbCoalesceResult ABI mismatch");
static_assert(sizeof(FbHtmlIntResult) == 8 && alignof(FbHtmlIntResult) == 4, "FbHtmlIntResult ABI mismatch");
static_assert(sizeof(FbDateTimeLocal) == 16 && alignof(FbDateTimeLocal) == 4, "FbDateTimeLocal ABI mismatch");
static_assert(sizeof(FbHtmlDimension) == 16 && alignof(FbHtmlDimension) == 8, "FbHtmlDimension ABI mismatch");
static_assert(sizeof(FbAtlasSize) == 8 && alignof(FbAtlasSize) == 4, "FbAtlasSize ABI mismatch");
static_assert(sizeof(FbAtlasRect) == 16 && alignof(FbAtlasRect) == 4, "FbAtlasRect ABI mismatch");
static_assert(sizeof(FbExifResult) == 20 && alignof(FbExifResult) == 4, "FbExifResult ABI mismatch");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(FbSurfaceStats) == 80 && _Alignof(FbSurfaceStats) == 8, "FbSurfaceStats ABI mismatch");
_Static_assert(sizeof(FbCacheStats) == 64 && _Alignof(FbCacheStats) == 8, "FbCacheStats ABI mismatch");
_Static_assert(sizeof(FbSpan) == 8 && _Alignof(FbSpan) == 4, "FbSpan ABI mismatch");
_Static_assert(sizeof(FbParsedUrl) == 52 && _Alignof(FbParsedUrl) == 4, "FbParsedUrl ABI mismatch");
_Static_assert(sizeof(FbHttpHeader) == 16 && _Alignof(FbHttpHeader) == 4, "FbHttpHeader ABI mismatch");
_Static_assert(sizeof(FbHttpResponseHead) == 40 && _Alignof(FbHttpResponseHead) == 8, "FbHttpResponseHead ABI mismatch");
_Static_assert(sizeof(FbParsedMime) == 36 && _Alignof(FbParsedMime) == 4, "FbParsedMime ABI mismatch");
_Static_assert(sizeof(FbDnsStats) == 80 && _Alignof(FbDnsStats) == 8, "FbDnsStats ABI mismatch");
_Static_assert(sizeof(FbDnsResult) == 40 && _Alignof(FbDnsResult) == 8, "FbDnsResult ABI mismatch");
_Static_assert(sizeof(FbCookieStats) == 64 && _Alignof(FbCookieStats) == 8, "FbCookieStats ABI mismatch");
_Static_assert(sizeof(FbFilterStats) == 64 && _Alignof(FbFilterStats) == 8, "FbFilterStats ABI mismatch");
_Static_assert(sizeof(FbHpackHeader) == 16 && _Alignof(FbHpackHeader) == 4, "FbHpackHeader ABI mismatch");
_Static_assert(sizeof(FbHpackStats) == 64 && _Alignof(FbHpackStats) == 8, "FbHpackStats ABI mismatch");
_Static_assert(sizeof(FbEtldStats) == 64 && _Alignof(FbEtldStats) == 8, "FbEtldStats ABI mismatch");
_Static_assert(sizeof(FbBidiRun) == 24 && _Alignof(FbBidiRun) == 8, "FbBidiRun ABI mismatch");
_Static_assert(sizeof(FbLineBreak) == 16 && _Alignof(FbLineBreak) == 8, "FbLineBreak ABI mismatch");
_Static_assert(sizeof(FbCacheControl) == 64 && _Alignof(FbCacheControl) == 8, "FbCacheControl ABI mismatch");
_Static_assert(sizeof(FbHstsDirective) == 16 && _Alignof(FbHstsDirective) == 8, "FbHstsDirective ABI mismatch");
_Static_assert(sizeof(FbCspSummary) == 16 && _Alignof(FbCspSummary) == 4, "FbCspSummary ABI mismatch");
_Static_assert(sizeof(FbWsFrameHeader) == 24 && _Alignof(FbWsFrameHeader) == 8, "FbWsFrameHeader ABI mismatch");
_Static_assert(sizeof(FbHttp1Status) == 32 && _Alignof(FbHttp1Status) == 8, "FbHttp1Status ABI mismatch");
_Static_assert(sizeof(FbQcmsProfileInfo) == 16 && _Alignof(FbQcmsProfileInfo) == 4, "FbQcmsProfileInfo ABI mismatch");
_Static_assert(sizeof(FbMp4Summary) == 24 && _Alignof(FbMp4Summary) == 8, "FbMp4Summary ABI mismatch");
_Static_assert(sizeof(FbAvifDims) == 16 && _Alignof(FbAvifDims) == 4, "FbAvifDims ABI mismatch");
_Static_assert(sizeof(FbMediaTypeBounds) == 56 && _Alignof(FbMediaTypeBounds) == 8, "FbMediaTypeBounds ABI mismatch");
_Static_assert(sizeof(FbTokenValueBounds) == 48 && _Alignof(FbTokenValueBounds) == 8, "FbTokenValueBounds ABI mismatch");
_Static_assert(sizeof(FbNameValueBounds) == 40 && _Alignof(FbNameValueBounds) == 8, "FbNameValueBounds ABI mismatch");
_Static_assert(sizeof(FbTokenItemBounds) == 32 && _Alignof(FbTokenItemBounds) == 8, "FbTokenItemBounds ABI mismatch");
_Static_assert(sizeof(FbUrlPathBounds) == 24 && _Alignof(FbUrlPathBounds) == 4, "FbUrlPathBounds ABI mismatch");
_Static_assert(sizeof(FbUrlFileNameBounds) == 16 && _Alignof(FbUrlFileNameBounds) == 4, "FbUrlFileNameBounds ABI mismatch");
_Static_assert(sizeof(FbUrlFilePathBounds) == 24 && _Alignof(FbUrlFilePathBounds) == 4, "FbUrlFilePathBounds ABI mismatch");
_Static_assert(sizeof(FbUrlUserInfoBounds) == 16 && _Alignof(FbUrlUserInfoBounds) == 4, "FbUrlUserInfoBounds ABI mismatch");
_Static_assert(sizeof(FbUrlServerInfoBounds) == 16 && _Alignof(FbUrlServerInfoBounds) == 4, "FbUrlServerInfoBounds ABI mismatch");
_Static_assert(sizeof(FbUrlAuthorityBounds) == 32 && _Alignof(FbUrlAuthorityBounds) == 4, "FbUrlAuthorityBounds ABI mismatch");
_Static_assert(sizeof(FbUrlHeadBounds) == 24 && _Alignof(FbUrlHeadBounds) == 4, "FbUrlHeadBounds ABI mismatch");
_Static_assert(sizeof(FbUrlAuthPathBounds) == 16 && _Alignof(FbUrlAuthPathBounds) == 4, "FbUrlAuthPathBounds ABI mismatch");
_Static_assert(sizeof(FbDigestChallenge) == 40 && _Alignof(FbDigestChallenge) == 4, "FbDigestChallenge ABI mismatch");
_Static_assert(sizeof(FbCoalesceResult) == 16 && _Alignof(FbCoalesceResult) == 4, "FbCoalesceResult ABI mismatch");
_Static_assert(sizeof(FbHtmlIntResult) == 8 && _Alignof(FbHtmlIntResult) == 4, "FbHtmlIntResult ABI mismatch");
_Static_assert(sizeof(FbDateTimeLocal) == 16 && _Alignof(FbDateTimeLocal) == 4, "FbDateTimeLocal ABI mismatch");
_Static_assert(sizeof(FbHtmlDimension) == 16 && _Alignof(FbHtmlDimension) == 8, "FbHtmlDimension ABI mismatch");
_Static_assert(sizeof(FbAtlasSize) == 8 && _Alignof(FbAtlasSize) == 4, "FbAtlasSize ABI mismatch");
_Static_assert(sizeof(FbAtlasRect) == 16 && _Alignof(FbAtlasRect) == 4, "FbAtlasRect ABI mismatch");
_Static_assert(sizeof(FbExifResult) == 20 && _Alignof(FbExifResult) == 4, "FbExifResult ABI mismatch");
#endif

#ifdef __cplusplus
}
#endif

#endif /* FIREBLOOD_GECKO_H */
