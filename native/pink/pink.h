#ifndef PINK_H
#define PINK_H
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
    char token[TokenChars + 1];
} Options;
extern Options options;
extern char fingerprint[65];
bool has_certificate(void);

int profile_exists(void);
int save_options(const Options *value);
int generate_token(char *token);
int export_ca(void);
int check_authorization(const char *auth, uint32_t now);
void pause_sharing(void);
#endif
