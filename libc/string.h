#ifndef STRING_H
#define STRING_H

#include "../include/types.h"

size_t  strlen(const char *s);
char   *strcpy(char *dst, const char *src);
char   *strncpy(char *dst, const char *src, size_t n);
char   *strcat(char *dst, const char *src);
char   *strncat(char *dst, const char *src, size_t n);
int     strcmp(const char *a, const char *b);
int     strncmp(const char *a, const char *b, size_t n);
char   *strchr(const char *s, int c);
char   *strstr(const char *haystack, const char *needle);

void   *memcpy(void *dst, const void *src, size_t n);
void   *memmove(void *dst, const void *src, size_t n);
void   *memset(void *s, int c, size_t n);
int     memcmp(const void *a, const void *b, size_t n);

/* Integer conversion */
void    itoa(int32_t val, char *buf, int base);
void    utoa(uint32_t val, char *buf, int base);
int32_t atoi(const char *s);

#endif /* STRING_H */
