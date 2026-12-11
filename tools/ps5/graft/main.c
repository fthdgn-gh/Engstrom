// Engstrom PS5 loader helper: graft the player's own game-data folder into
// the installed Engstrom title's sandbox, so the packaged game can read its
// own files (docs/port/ps5.md, "Reading the game files").
//
// Installed as a package, Engstrom runs in an app sandbox whose root is
// remapped, so it cannot see /data/engstrom. The folder title sees it only
// because ShadowMountPlus grafts /data in; we do not want that dependency,
// and we do not want to bundle the game's files in the package. Instead this
// tiny payload is pushed to the console's ELF loader (port 9021): it
// bind-mounts (nullfs) the real /data/engstrom onto the same path inside
// Engstrom's sandbox — scoped to that one folder, nothing else — then exits.
// Engstrom's own open("/data/engstrom/...") then resolves there.
//
// Push it BEFORE launching Engstrom: it waits for the title's sandbox to
// appear and grafts the moment it does, so the files are in place before the
// game looks (main.cpp: resolveGameFolderOnPlatform also retries briefly).
//
// Built with ps5-payload-dev/sdk (GPL-3.0); needs a jailbroken console with
// kstuff active and the ELF loader listening. Untested until the live check.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <ps5/kernel.h>

#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/uio.h>

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

// The installed title (cmake/ps5/sce_sys/param.json). Its sandbox directory
// is /mnt/sandbox/<TITLE_ID>_<n>; graft.sh may override this at build time.
#ifndef ENGSTROM_TITLE_ID
#define ENGSTROM_TITLE_ID "PPSA98371"
#endif

// The real folder (the player's Juiced files and Engstrom's own files), and
// the path it must appear at inside the sandbox — the same, so the game's
// own path (kPs5DataDir in platform_sdl3.cpp) works unchanged.
#define HOST_DIR "/data/engstrom"
#define GUEST_SUBPATH "/data/engstrom"

// One (key, value) pair of an nmount() option vector.
static void opt(struct iovec* iov, int* n, const char* key, const void* val, size_t len) {
    iov[*n].iov_base = (void*)key;
    iov[*n].iov_len = strlen(key) + 1;
    ++*n;
    iov[*n].iov_base = (void*)val;
    iov[*n].iov_len = len;
    ++*n;
}

int main(void) {
    // See the real filesystem: swap our own sandbox root for the kernel root
    // (ps5-payload-sdk samples/list_files pattern), restored on the way out.
    pid_t pid = getpid();
    intptr_t ourRoot = kernel_get_proc_rootdir(pid);
    kernel_set_proc_rootdir(pid, kernel_get_root_vnode());

    // The result, written where the player can read it over FTP even if the
    // game never comes up.
    FILE* log = fopen(HOST_DIR "/graft-result.txt", "w");
#define REPORT(...)                      \
    do {                                 \
        if (log) fprintf(log, __VA_ARGS__); \
        printf(__VA_ARGS__);             \
    } while (0)

    // Graft into the live game's sandbox. Pushed before launch, we poll
    // /mnt/sandbox for the title's sandbox(es): there may be more than one
    // (a crashed run leaves a stale /mnt/sandbox/<TITLE_ID>_<n> behind, still
    // carrying an earlier graft), so we skip any that already has the files
    // and graft the one that does not — the freshly launched game. We keep
    // polling, so the live sandbox is caught even when a stale one sits there.
    // Some launches also make a protected base sandbox that refuses the mount
    // (EPERM); we skip to the writable one and report each failure only once.
    const size_t idLen = strlen(ENGSTROM_TITLE_ID);
    const int kTries = 1200; // ~2 minutes at 100 ms
    int grafted = 0;
    char lastFail[256] = {0};
    for (int tries = 0; tries < kTries && !grafted; ++tries) {
        DIR* dir = opendir("/mnt/sandbox");
        if (dir) {
            struct dirent* e;
            while ((e = readdir(dir)) && !grafted) {
                if (strncmp(e->d_name, ENGSTROM_TITLE_ID, idLen) != 0) continue;

                char sandbox[256];
                snprintf(sandbox, sizeof sandbox, "/mnt/sandbox/%s", e->d_name);

                // Already grafted (a known game file shows through)? Leave it.
                char probe[600];
                snprintf(probe, sizeof probe, "%s%s/scripts.dat", sandbox, GUEST_SUBPATH);
                if (access(probe, F_OK) == 0) continue;

                char target[512], parent[512];
                snprintf(parent, sizeof parent, "%s/data", sandbox);
                snprintf(target, sizeof target, "%s%s", sandbox, GUEST_SUBPATH);
                mkdir(parent, 0777);
                mkdir(target, 0777);

                // A nullfs bind of HOST_DIR, scoped to this one folder.
                struct iovec iov[8];
                int n = 0;
                opt(iov, &n, "fstype", "nullfs", sizeof "nullfs");
                opt(iov, &n, "fspath", target, strlen(target) + 1);
                opt(iov, &n, "target", HOST_DIR, strlen(HOST_DIR) + 1);
                if (nmount(iov, n, 0) == 0) {
                    REPORT("grafted %s -> %s\n", HOST_DIR, target);
                    grafted = 1;
                } else if (strcmp(lastFail, sandbox) != 0) {
                    REPORT("nmount failed onto %s (errno %d), trying others\n", target, errno);
                    snprintf(lastFail, sizeof lastFail, "%s", sandbox);
                }
            }
            closedir(dir);
        }
        if (!grafted) usleep(100 * 1000);
    }

    if (!grafted) REPORT("no ungrafted %s sandbox seen: did Engstrom launch?\n", ENGSTROM_TITLE_ID);
    if (log) fclose(log);
    kernel_set_proc_rootdir(pid, ourRoot);
    return grafted ? 0 : 1;
}
