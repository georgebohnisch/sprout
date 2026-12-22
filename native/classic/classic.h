#ifndef CLASSIC_MCP_H
#define CLASSIC_MCP_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
enum {
    CodeBytes = 256,
    TokenChars = 32,
    BadCode = -200,
    NoState = -202,
    BadClock = -204,
    BadChain = -205
};
extern uint8_t unlock_code[CodeBytes];
typedef struct {
    bool https, bearer;
    char token[TokenChars + 1];
} Options;
extern Options options;
extern char fingerprint[65];
bool has_certificate(void);

bool stored_keys(void);
int load_options(void);
bool valid_options(const Options *value);
bool decode_options(Options *dest, uint32_t version, uint8_t transport, uint8_t auth,
                    const char token[TokenChars], bool keys);
bool lan_address(char *out);
void clear_failures(void);
int save_options(const Options *value);
int generate_token(char *token);
int export_ca(void);
int check_authorization(const char *auth, uint32_t now);
void stop_server(void);
#endif
