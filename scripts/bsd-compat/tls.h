#ifndef NIRMALA_BSD_TLS_H
#define NIRMALA_BSD_TLS_H

#include <stdint.h>
#include <sys/types.h>
#include <time.h>

#define TLS_WANT_POLLIN  (-2)
#define TLS_WANT_POLLOUT (-3)
#define TLS_OCSP_RESPONSE_SUCCESSFUL 0
#define TLS_OCSP_CERT_GOOD           0
#define TLS_OCSP_CERT_REVOKED        1
#define TLS_CRL_REASON_UNSPECIFIED   0

struct tls;
struct tls_config;

static inline int tls_accept_socket() { return -1; }
static inline int tls_close() { return -1; }
static inline int tls_config_parse_protocols() { return -1; }
static inline int tls_config_set_alpn() { return -1; }
static inline int tls_config_set_ca_file() { return -1; }
static inline int tls_config_set_cert_file() { return -1; }
static inline int tls_config_set_ciphers() { return -1; }
static inline int tls_config_set_key_file() { return -1; }
static inline int tls_config_set_ocsp_staple_file() { return -1; }
static inline int tls_config_set_protocols() { return -1; }
static inline int tls_configure() { return -1; }
static inline int tls_connect_socket() { return -1; }
static inline int tls_handshake() { return -1; }
static inline int tls_peer_cert_contains_name() { return -1; }
static inline int tls_peer_cert_provided() { return -1; }
static inline int tls_peer_ocsp_cert_status() { return -1; }
static inline int tls_peer_ocsp_crl_reason() { return -1; }
static inline int tls_peer_ocsp_response_status() { return -1; }
static inline const char *tls_peer_ocsp_result() { return "TLS is not supported"; }
static inline void tls_config_free() {}
static inline void tls_config_insecure_noverifycert() {}
static inline void tls_config_insecure_noverifyname() {}
static inline void tls_config_ocsp_require_stapling() {}
static inline void tls_config_verify_client_optional() {}
static inline void tls_free() {}
static inline const char *tls_config_error() { return "TLS is not supported"; }
static inline const char *tls_conn_alpn_selected() { return "TLS is not supported"; }
static inline const char *tls_conn_cipher() { return "TLS is not supported"; }
static inline const char *tls_conn_version() { return "TLS is not supported"; }
static inline const char *tls_default_ca_cert_file() { return "TLS is not supported"; }
static inline const char *tls_error() { return "TLS is not supported"; }
static inline const char *tls_peer_cert_hash() { return "TLS is not supported"; }
static inline const char *tls_peer_cert_issuer() { return "TLS is not supported"; }
static inline const char *tls_peer_cert_subject() { return "TLS is not supported"; }
static inline const char *tls_peer_ocsp_url() { return "TLS is not supported"; }
static inline time_t tls_peer_cert_notafter() { return -1; }
static inline time_t tls_peer_cert_notbefore() { return -1; }
static inline time_t tls_peer_ocsp_next_update() { return -1; }
static inline time_t tls_peer_ocsp_revocation_time() { return -1; }
static inline time_t tls_peer_ocsp_this_update() { return -1; }
static inline struct tls *tls_client() { return 0; }
static inline struct tls *tls_server() { return 0; }
static inline struct tls_config *tls_config_new() { return 0; }
static inline ssize_t tls_read() { return -1; }
static inline ssize_t tls_write() { return -1; }
static inline const uint8_t *tls_peer_cert_unverified_bundle_pem() { return 0; }
static inline const uint8_t *tls_peer_cert_chain_pem() { return 0; }

#endif
