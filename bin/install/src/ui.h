#ifndef INSTALL_UI_H
#define INSTALL_UI_H

#include "profile.h"

int ui_text_run(struct inst_profile *p);
int ui_tui_run(struct inst_profile *p);
int ui_run_unattended(struct inst_profile *p);

#endif
