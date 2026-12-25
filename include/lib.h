#pragma once
#include "abi.h"
#include <stdarg.h>
void *memcpy(void *, const void *, u32);
void *memmove(void *, const void *, u32);
void *memset(void *, int, u32);
int memcmp(const void *, const void *, u32);
u32 strlen(const char *);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, u32);
char *strchr(const char *, int);
char *strstr(const char *, const char *);
void strlcpy(char *, const char *, u32);
int atoi(const char *);
int vsnprintf(char *, u32, const char *, va_list);
int snprintf(char *, u32, const char *, ...) __attribute__((format(printf, 3, 4)));
