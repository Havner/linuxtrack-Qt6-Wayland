#ifndef REST__H
#define REST__H

#include <stdbool.h>
#include <stdint.h>
typedef struct{const char *name; bool encrypted; uint32_t key1, key2;} game_desc_t;

#ifdef __cplusplus
extern "C" {
#endif

bool game_data_get_desc(int id, game_desc_t *gd);
/* Profile name for a game whose ID isn't in gamedata.txt: its executable's
 * name without directory and ".exe" ("Default" if it can't be determined). */
const char *game_exe_profile_name(void);
bool getSomeSeriousPoetry(char *verse1, char *verse2);
bool getDebugFlag(const int flag);
char *file_path(const char *file);
bool tryExclusiveLock(const char *file);
bool sharedLock(const char *file);
bool runFile(const char *file);

#ifdef __cplusplus
}
#endif

#endif
