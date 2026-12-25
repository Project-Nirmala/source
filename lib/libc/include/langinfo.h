#ifndef _LIBC_LANGINFO_H
#define _LIBC_LANGINFO_H

typedef int nl_item;

#define CODESET   0
#define RADIXCHAR 1
#define THOUSEP   2
#define ABMON_1   100
#define ABMON_2   101
#define ABMON_3   102
#define ABMON_4   103
#define ABMON_5   104
#define ABMON_6   105
#define ABMON_7   106
#define ABMON_8   107
#define ABMON_9   108
#define ABMON_10   109
#define ABMON_11   110
#define ABMON_12   111

char *nl_langinfo(nl_item item);

#endif
