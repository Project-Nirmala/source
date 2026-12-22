#ifndef PKG_CMDS_H
#define PKG_CMDS_H

#include "common.h"

int cmd_update(int argc, char **argv);
int cmd_query(int argc, char **argv);
int cmd_delete(int argc, char **argv);
int cmd_install(int argc, char **argv);
int cmd_build(int argc, char **argv, int with_deps);
int cmd_configure(int argc, char **argv);
int cmd_sums(int argc, char **argv);
int cmd_repo(int argc, char **argv);
int cmd_image(int argc, char **argv);

void adopt_live(void);
void build_pkg(const char *spec, char **name, char **ver, char **art);
void drop_artifact(const char *art);
int dep_blocks_removal(const char *owner, const struct strv *removing);
void resolve_plan(int missing_only, int n, char **specs, struct strv *out);

#endif
