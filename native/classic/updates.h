#ifndef SPROUT_UPDATES_H
#define SPROUT_UPDATES_H
#include "release.h"

void load_updates(void);
bool save_updates(bool automatic);
bool automatic_updates(void);
bool update_busy(void);
bool downloading(void);
bool can_download(void);
const Release *download_info(void);
void request_download(void);
const char *update_message(void);
const char *update_available(void);
uint32_t last_check_time(void);
void request_update(void);
void poll_update(void);
void cancel_update(void);

/* Single outbound socket, owned separately from the MCP listener. */
int update_connect(void **socket, bool asset);
int update_connected(void *socket);
void update_close(void *socket);
int update_crypto(void);
void update_crypto_done(void);
void updates_changed(void);
bool update_allowed(void);
#endif
