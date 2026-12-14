/* Save and continue: the game as it was at the start of the current level (whole machine, as when the level
 * began: score, lives and money then, no scrolls or items collected yet). Taken at each level start; written to
 * disk by SAVE AND QUIT; offered as CONTINUE on the next start. */
#pragma once

typedef struct {
    int have;            /* a level start has been taken in the current game */
    int level;           /* 0..6 */
    long run_frames, level_start;
    int cheated;
} CheckpointInfo;

void checkpoint_take(int level, long run_frames, long level_start, int cheated);   /* at the end of a frame */
void checkpoint_forget(void);                         /* no game in progress any more */
const CheckpointInfo *checkpoint_current(void);
int  checkpoint_write(const char *path);              /* 0 on success */
/* read a saved one into memory (machine not touched yet); the level it is at, or -1 */
int  checkpoint_peek(const char *path);
int  checkpoint_restore(const char *path, CheckpointInfo *out);   /* 0 on success: M is now the level start */
void checkpoint_delete(const char *path);
