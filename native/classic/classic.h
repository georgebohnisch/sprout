#ifndef CLASSIC_MCP_H
#define CLASSIC_MCP_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
enum {
    DefaultPort = 19862,
    TokenChars = 32,
    HostChars = 31,
    SeedBytes = 256,
    NoEntropy = -200,
    NoState = -202,
    BadClock = -204,
    BadChain = -205,
    ExpiredCertificate = -206,
    FutureCertificate = -207
};
typedef struct {
    bool https, bearer;
    uint16_t port;
    char token[TokenChars + 1];
    bool autoStart;
    char hostname[HostChars + 1];
} Options;
extern Options options;
extern char fingerprint[65], certificate_end[16];
bool has_certificate(void);

bool stored_keys(void);
int load_options(void);
int load_settings(void);
int fresh_seed(uint8_t seed[SeedBytes]);
uint16_t parse_port(const char *s, size_t length);
uint32_t profile_version(uint16_t port, bool autoStart);
bool valid_options(const Options *value);
bool decode_options(Options *dest, uint32_t version, uint8_t transport, uint8_t auth,
                    const char token[TokenChars], bool keys);
bool lan_address(char *out);
bool local_hardware(uint8_t address[6]);
bool parse_hostname(char dest[HostChars + 1], const char *src, size_t length);
void clear_failures(void);
int save_options(const Options *value);
int generate_token(char *token);
int export_ca(void);
int check_authorization(const char *auth, uint32_t now, uint32_t peer);
void stop_server(void);
#endif
