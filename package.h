#ifndef ARC_PACKAGE_H
#define ARC_PACKAGE_H

int isPackagePath(const char *path);
int packageGet(int argc, char **argv);
char *packageResolve(const char *path);

#endif
