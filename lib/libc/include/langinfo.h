#ifndef _LIBC_LANGINFO_H
#define _LIBC_LANGINFO_H

typedef int nl_item;

#define CODESET   0
#define RADIXCHAR 1
#define THOUSEP   2

char *nl_langinfo(nl_item item);

#endif
