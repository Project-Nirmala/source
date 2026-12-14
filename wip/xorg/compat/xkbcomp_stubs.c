/*
 * xkbcomp is only run here in file-output mode (-xkm -o file). The calls
 * below belong to its optional X server connection mode; they are never
 * reached, so they fail loudly instead of dragging in the whole of Xlib.
 */
#include <stdio.h>
#include <stdlib.h>

#define STUB(name) void name(void) { fputs("xkbcomp: " #name ": no X connection support\n", stderr); exit(1); }
STUB(XCloseDisplay) STUB(XESetWireToEvent) STUB(XFreeModifiermap) STUB(XGetAtomName)
STUB(XGetErrorText) STUB(XGetKeyboardMapping) STUB(XGetModifierMapping) STUB(XInitExtension)
STUB(XInternAtom) STUB(XOpenDisplay) STUB(XSynchronize) STUB(XrmEnumerateDatabase)
STUB(XrmPermStringToQuark) STUB(XrmQGetResource)
STUB(XrmQuarkToString) STUB(XrmStringToQuark) STUB(_XAllocTemp) STUB(_XData32) STUB(_XFlush)
STUB(_XFreeTemp) STUB(_XGetRequest) STUB(_XRead) STUB(_XReply) STUB(_XSend)
STUB(_XSetLastRequestRead) STUB(_XrmInternalStringToQuark)
STUB(_XimGetCharCode) STUB(_XimGetLocaleCode) STUB(_XlcCurrentLC)
void XrmInitialize(void) {}
void *XrmGetFileDatabase(const char *name) { (void)name; return NULL; }
int XkbUseExtension(void *dpy, int *major, int *minor) { (void)dpy; (void)major; (void)minor; return 0; }
unsigned int XkbKeysymToModifiers(void *dpy, unsigned long ks) { (void)dpy; (void)ks; return 0; }
