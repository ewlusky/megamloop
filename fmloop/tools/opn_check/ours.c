/* Ours: one of FMLOOP's W_OPN sounds played through the engine, dry (no vibrato, tremolo, chorus, sends, drive, glide),
 * to measure against the chip (chip.c).
 *     ours PART FROM_END NOTE HOLD RELEASE OUT      (PART 1 bass, 2 chords, 3 lead; FROM_END 0..9: the Mega Drive
 *                                                    sounds are the last ten of each list; OUT float32 mono, 44.1 kHz)
 * DUMP=file: per 32 samples, the time and each operator's envelope (op1..op4), float32 x 5. NOFB=1: no feedback.
 * The name of the sound goes to stderr. A host tool, MIT. */
#include "../../app/fl_engine.c"
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
    int part, idx, note, j;
    long n = 0, off, end, i;
    static int32_t b[64];
    FILE *f, *dump;
    if (argc < 7)
        return 2;
    part = atoi(argv[1]);
    note = atoi(argv[3]);
    off = (long)(atof(argv[4]) * FL_SR);
    end = off + (long)(atof(argv[5]) * FL_SR);
    f = fopen(argv[6], "wb");
    dump = getenv("DUMP") ? fopen(getenv("DUMP"), "wb") : 0;
    fl_eng_init();
    idx = fl_eng_npatch(part) - 10 + atoi(argv[2]);
    fl_eng_patch(part, idx);
    {
        fl_part *pp = &P[part];
        pp->vib = pp->trem = pp->chorus = pp->send_echo = pp->send_verb = pp->drive = pp->glide = pp->crush = 0.0f;
        if (getenv("NOFB"))
            pp->fb = 0.0f;
    }
    fprintf(stderr, "%s\n", fl_eng_patch_name(part, idx));
    fl_eng_level(part, 0.7f);
    fl_eng_note_on(part, note, 1.0f, 0, 0);
    for (; n < end; n += 32) {
        if (n == off / 32 * 32)
            fl_eng_note_off(part, note, 0);
        fl_eng_render(b, 32, 1.0f);
        for (i = 0; i < 32; i++) {
            float v = (float)(b[2 * i] + b[2 * i + 1]) * 0.5f / 8388608.0f;
            fwrite(&v, 4, 1, f);
        }
        if (dump)
            for (j = 0; j < NV; j++)
                if (V[j].p == P[part].p && V[j].opn) {
                    float e[5] = {(float)(n + 32), V[j].oatt[0], V[j].oatt[1], V[j].oatt[2], V[j].oatt[3]};
                    fwrite(e, 4, 5, dump);
                    break;
                }
    }
    fclose(f);
    return 0;
}
