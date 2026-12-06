#ifndef INSN_H
#define INSN_H

#include "as.h"

enum tok {
	T_NONE,
	T_R8, T_R16, T_R32, T_R64, T_RV,
	T_RM8, T_RM16, T_RM32, T_RM64, T_RMV,
	T_RR8, T_RR16, T_RR32, T_RR64, T_RRV, T_RRN,
	T_M, T_M8, T_M16, T_M32, T_M64, T_M80, T_M128, T_M256,
	T_IB, T_IW, T_ID, T_IQ, T_IV, T_IVQ, T_SB, T_ONE,
	T_AL, T_CL, T_DX, T_AX, T_AV, T_ST0, T_STI,
	T_SREG, T_ES, T_CS, T_SS, T_DS, T_FS, T_GS,
	T_CR, T_DR, T_MM, T_MMRM, T_MMR, T_XMM, T_XMMRM, T_XMMR, T_XMM0,
	T_YMM, T_YMMRM, T_YMMR, T_MOFFS
};

#define IF_W 0x001
#define IF_D64 0x002
#define IF_X32 0x004
#define IF_X64 0x008
#define IF_D32 0x010
#define IF_N16 0x020
#define IF_MOVABS 0x040
#define IF_NOSFX 0x080

struct ient {
	const char *mn;
	int nop;
	unsigned char tok[4];
	unsigned char pfx[2];
	int npfx;
	unsigned char opc[4];
	int nopc;
	int modrm;
	int digit;
	int plusr;
	int plusi;
	int trail;
	unsigned flags;
	int hasv;
	int native;
	struct ient *next;
};

void itab_add(const char *mn, const char *ops, const char *enc);
void itab_build(void);
const struct ient *itab_find(const char *mn);

#endif
