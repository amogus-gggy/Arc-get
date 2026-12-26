#ifndef _WIN32
#define _XOPEN_SOURCE 700
#include <ftw.h>
#else
#include <windows.h>
#endif
#include "../include/package.h"
#include "../include/utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define mkdir(p, mode) _mkdir(p)
#define getpid _getpid
#define unlink _unlink
#include <io.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#endif

typedef struct {
  char id[256], pin[320], dir[400];
  const char *file;
} Package;

int isPackagePath(const char *s) {
  return !strncmp(s, "github.com/", 11) || !strncmp(s, "https://github.com/", 19);
}

static int component(const char *s, size_t n) {
  return n && n <= 100 && s[0] != '.' && s[0] != '-' && s[n-1] != '.' &&
    strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") >= n;
}

static int parse(Package *p, const char *s) {
  if (!isPackagePath(s)) return 0;
  s += s[0] == 'h' ? 19 : 11;
  const char *repo = strchr(s, '/');
  if (!repo || !component(s, repo - s)) return 0;
  repo++;
  size_t n = strcspn(repo, "/");
  p->file = repo[n] ? repo + n + 1 : "";
  if (n >= 4 && !strncmp(repo + n - 4, ".git", 4)) n -= 4;
  if (!component(repo, n)) return 0;
  snprintf(p->id, sizeof p->id, "%.*s", (int)(repo - s + n), s);
  snprintf(p->pin, sizeof p->pin, "arc.lock/%s.sha", p->id);
  for (const char *part = p->file; *part;) {
    size_t len = strcspn(part, "/");
    if (!component(part, len)) return 0;
    part += len;
    if (*part) part++;
  }
  return 1;
}

static int parents(const char *path) {
  char buf[512];
  if (strlen(path) >= sizeof buf) return 0;
  strcpy(buf, path);
  for (char *s = buf; *s; s++) {
    if (*s != '/') continue;
    *s = 0;
    if (mkdir(buf, 0755) && errno != EEXIST) return 0;
    *s = '/';
  }
  return 1;
}

static int gitRun(const char *const args[]) {
#ifdef _WIN32
  return _spawnvp(_P_WAIT, "git", args) == 0;
#else
  pid_t pid = fork();
  if (pid == 0) {
    execvp("git", (char *const *)args);
    perror("git");
    _exit(127);
  }
  if (pid < 0) return 0;
  int status;
  while (waitpid(pid, &status, 0) < 0)
    if (errno != EINTR) return 0;
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

#define GIT(...) gitRun((const char *const[]){"git", __VA_ARGS__, NULL})

static int readSHA(const char *path, char sha[41]) {
  FILE *f = fopen(path, "r");
  if (!f) return 0;
  size_t n = fread(sha, 1, 40, f);
  int end = fgetc(f);
  fclose(f);
  sha[40] = 0;
  return n == 40 && (end == EOF || end == '\n' || end == '\t') &&
    strspn(sha, "0123456789abcdef") == 40;
}

static int snapshot(Package *p, const char *sha) {
  struct stat st;
  snprintf(p->dir, sizeof p->dir, ".arc/github.com/%s/%s", p->id, sha);
  return !stat(p->dir, &st) && S_ISDIR(st.st_mode);
}

#ifndef _WIN32
static int removeEntry(const char *path, const struct stat *st, int type, struct FTW *info) {
  (void)st; (void)type; (void)info;
  return remove(path);
}
#endif

static int install(Package *p, int update) {
  char sha[41], url[300], tmp[400], head[450], pinTmp[360];
  struct stat pin;
  int pinned = !update && stat(p->pin, &pin) == 0;
  if (!update && !pinned && errno != ENOENT) return 0;
  if (pinned && !readSHA(p->pin, sha)) return 0;
  if (pinned && snapshot(p, sha)) return 1;
  snprintf(url, sizeof url, "https://github.com/%s.git", p->id);
  snprintf(tmp, sizeof tmp, ".arc/github.com/%s/tmp-%ld", p->id, (long)getpid());
  snprintf(head, sizeof head, "%s/.git/FETCH_HEAD", tmp);
  snprintf(pinTmp, sizeof pinTmp, "%s.%ld", p->pin, (long)getpid());
  if (!parents(tmp) || !parents(p->pin) || mkdir(tmp, 0700)) return 0;
  int ok = GIT("init", "-q", tmp) &&
    GIT("-C", tmp, "fetch", "-q", "--depth=1", "--no-tags", url, pinned ? sha : "HEAD") &&
    (pinned || readSHA(head, sha));
  if (ok && !snapshot(p, sha)) {
    ok = GIT("-C", tmp, "checkout", "-q", "--detach", sha) &&
      (!rename(tmp, p->dir) || snapshot(p, sha));
  }
  // Only remove the private staging directory created by this invocation.
#ifndef _WIN32
  nftw(tmp, removeEntry, 16, FTW_DEPTH | FTW_PHYS);
#else
  char paths[402] = {0};
  if (_fullpath(paths, tmp, sizeof paths - 1)) {
    SHFILEOPSTRUCTA op = {0};
    op.wFunc = FO_DELETE; op.pFrom = paths;
    op.fFlags = FOF_NO_UI;
    SHFileOperationA(&op);
  }
#endif
  if (!ok || pinned) return ok;
  FILE *out = fopen(pinTmp, "wx");
  if (!out) return 0;
  ok = fprintf(out, "%s\n", sha) == 41;
  if (fclose(out)) ok = 0;
#ifdef _WIN32
  if (ok && MoveFileExA(pinTmp, p->pin, MOVEFILE_REPLACE_EXISTING)) return 1;
#else
  if (ok && !rename(pinTmp, p->pin)) return 1;
#endif
  unlink(pinTmp);
  return 0;
}

int packageGet(int argc, char **argv) {
  int update = argc == 4 && !strcmp(argv[2], "-u");
  Package p;
  if ((!update && argc != 3) || !parse(&p, argv[argc-1]) || *p.file) {
    fprintf(stderr, "Usage: arc get [-u] github.com/owner/repo\n");
    return 2;
  }
  if (!install(&p, update)) {
    fprintf(stderr, "arc get: cannot install %s (check Git, arc.lock and permissions)\n", p.id);
    return 1;
  }
  puts(p.dir);
  return 0;
}

char *packageResolve(const char *name) {
  Package p;
  char result[4096];
  if (!parse(&p, name) || !install(&p, 0)) {
    fprintf(stderr, "Arc: cannot resolve package %s\n", name);
    return NULL;
  }
  const char *file = *p.file ? p.file : "lib.arc";
  const char *base = strrchr(file, '/');
  int n = snprintf(result, sizeof result, "%s/%s%s", p.dir, file,
                   strchr(base ? base : file, '.') ? "" : ".arc");
  return n < 0 || (size_t)n >= sizeof result ? NULL : stringDup(result);
}
