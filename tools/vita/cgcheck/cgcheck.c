/* cgcheck: which Cg shaders the PS Vita's own compiler (libshacccg) takes.
 *
 * Reads ux0:data/cgcheck/list.txt, one job a line: a Cg file in that folder,
 * "v" or "f" (vertex or fragment) and an optimisation level 0..4, e.g.
 *     tarmac.cg f 2
 * and appends each result to ux0:data/cgcheck/results.txt: ok (with the
 * program's size), failed (with the compiler's messages), or CRASHED. The
 * compiler can take the whole program down on some shaders; the job in
 * progress is kept in current.txt, so the next start marks it CRASHED and
 * goes on after it. Start it again until results.txt ends with "done".
 * docs/port/vita.md, "Shaders". */

#include <psp2/kernel/processmgr.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitashark.h>

#define FOLDER "ux0:data/cgcheck/"

static FILE *results;

static void note(const char *text) {
    fputs(text, results);
    fflush(results);
}

static void compilerLog(const char *msg, shark_log_level level, int line) {
    char text[600];
    snprintf(text, sizeof text, "    %s line %d: %s\n",
             level == SHARK_LOG_ERROR ? "error" : level == SHARK_LOG_WARNING ? "warning" : "info", line, msg);
    note(text);
}

static char *readText(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)size + 1);
    if (text && fread(text, 1, (size_t)size, f) != (size_t)size) {
        free(text);
        text = NULL;
    }
    if (text) text[size] = 0;
    fclose(f);
    return text;
}

/* True if `job` already has a result line. */
static int done(const char *job, const char *previous) {
    if (!previous) return 0;
    char key[300];
    snprintf(key, sizeof key, "%s: ", job);
    return strstr(previous, key) != NULL;
}

int main(void) {
    char *previous = readText(FOLDER "results.txt");
    results = fopen(FOLDER "results.txt", "a");
    if (!results) sceKernelExitProcess(1);

    /* The job the last start was in when the compiler took it down. */
    char *crashed = readText(FOLDER "current.txt");
    if (crashed && *crashed && !done(crashed, previous)) {
        char line[400];
        snprintf(line, sizeof line, "%s: CRASHED\n", crashed);
        note(line);
        size_t n = strlen(previous ? previous : "") + strlen(line) + 1;
        char *both = malloc(n);
        snprintf(both, n, "%s%s", previous ? previous : "", line);
        free(previous);
        previous = both;
    }
    free(crashed);
    remove(FOLDER "current.txt");

    if (shark_init(NULL) < 0) {
        note("shark_init failed: no ur0:data/libshacccg.suprx?\n");
        sceKernelExitProcess(0);
    }
    shark_install_log_cb(compilerLog);
    shark_set_warnings_level(SHARK_WARN_SILENT);

    char *list = readText(FOLDER "list.txt");
    if (!list) {
        note("no list.txt\n");
        sceKernelExitProcess(0);
    }
    for (char *line = strtok(list, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char file[200], stage = 0;
        int level = 2;
        if (sscanf(line, "%199s %c %d", file, &stage, &level) < 2) continue;
        char job[300];
        snprintf(job, sizeof job, "%s %c O%d", file, stage, level);
        if (done(job, previous)) continue;

        FILE *current = fopen(FOLDER "current.txt", "w");
        if (current) {
            fputs(job, current);
            fclose(current);
        }
        char path[300];
        snprintf(path, sizeof path, FOLDER "%s", file);
        char *source = readText(path);
        char text[400];
        if (!source) {
            snprintf(text, sizeof text, "%s: no such file\n", job);
            note(text);
            continue;
        }
        snprintf(text, sizeof text, "%s: compiling\n", job);
        note(text);
        uint32_t size = (uint32_t)strlen(source);
        SceGxmProgram *program = shark_compile_shader_extended(
            source, &size, stage == 'v' ? SHARK_VERTEX_SHADER : SHARK_FRAGMENT_SHADER, (shark_opt)level, 0, 0, 0);
        snprintf(text, sizeof text, program ? "%s: ok (%u bytes)\n" : "%s: failed\n", job, (unsigned)size);
        note(text);
        shark_clear_output();
        free(source);
        remove(FOLDER "current.txt");
        if (!program) {  /* not to be trusted after a failure: started again */
            shark_end();
            shark_init(NULL);
            shark_install_log_cb(compilerLog);
            shark_set_warnings_level(SHARK_WARN_SILENT);
        }
    }
    note("done\n");
    shark_end();
    sceKernelExitProcess(0);
    return 0;
}
