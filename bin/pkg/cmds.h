#ifndef PKG_CMDS_H
#define PKG_CMDS_H

#include "common.h"

int cmd_update(int argc, char **argv);
int cmd_query(int argc, char **argv);
int cmd_resolve(int argc, char **argv);
int cmd_delete(int argc, char **argv);
int cmd_install(int argc, char **argv);

void resolve_plan(int missing_only, int n, char **specs, struct strv *out);

#endif
