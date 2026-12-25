pkgname=libx11
pkgver=1.8.7
pkgrel=1
resume=1
pkgdesc="Xlib, the X11 client library"
depends="devel xorgproto xtrans libxcb"
source="http://archive.ubuntu.com/ubuntu/pool/main/libx/libx11/libx11_1.8.7.orig.tar.gz dist/libx11-gen-nirmala-1.8.7.tar.gz"
sha256="793ebebf569f12c864b77401798d38814b51790fce206e01a431e5feb982e20b 2093b66921e65bf287608aed7dd97bfead69076dedca973981d7b26199104945"

build() {
    cd "$srcdir/libX11-1.8.7"
    cp "$srcdir/libx11-gen/ks_tables.h" src/ks_tables.h
    sed "s/#undef XTHREADS/#define XTHREADS 1/; s/#undef XUSE_MTSAFE_API/#define XUSE_MTSAFE_API 1/" include/X11/XlibConf.h.in > include/X11/XlibConf.h
    cat > src/config.h <<'EOT'
#define HAVE_CONFIG_H 1
#define HAVE_SOCKLEN_T 1
#define HAVE_STRCASECMP 1
#define HAVE_STRTOL 1
#define HAVE_STDINT_H 1
#define HAVE_UNISTD_H 1
#define HAVE_SYS_IOCTL_H 1
#define HAVE_SYS_SELECT_H 1
#define HAVE_SYS_SOCKET_H 1
#define XCMS 1
#define XLOCALE 1
#define XKB 1
#define UNIXCONN 1
#define USE_POLL 1
#define NO_XLOCALEDIR 0
#define X11_DATADIR "/usr/share/X11"
#define X11_LIBDIR "/usr/lib/X11"
#define XERRORDB "/usr/share/X11/XErrorDB"
#define XKEYSYMDB "/usr/share/X11/XKeysymDB"
#define XLOCALEDATADIR "/usr/share/X11/locale"
#define XLOCALEDIR "/usr/share/X11/locale"
#define XLOCALELIBDIR "/usr/lib/X11/locale"
#define PACKAGE_VERSION "1.8.7"
#define PACKAGE_VERSION_MAJOR 1
#define PACKAGE_VERSION_MINOR 8
#define PACKAGE_VERSION_PATCHLEVEL 7
#define PACKAGE "libX11"
#define VERSION "1.8.7"
#define XCMSDIR "/usr/share/X11"
EOT
    SRC="\
        src/AllCells src/AllowEv src/AllPlanes src/AutoRep src/Backgnd src/BdrWidth \
        src/Bell src/Border src/ChAccCon src/ChActPGb src/ChClMode src/ChCmap \
        src/ChGC src/ChKeyCon src/ChkIfEv src/ChkMaskEv src/ChkTypEv src/ChkTypWEv \
        src/ChkWinEv src/ChPntCon src/ChProp src/ChSaveSet src/ChWAttrs src/ChWindow \
        src/CirWin src/CirWinDn src/CirWinUp src/ClDisplay src/ClearArea src/Clear \
        src/ConfWind src/Context src/ConvSel src/CopyArea src/CopyCmap src/CopyGC \
        src/CopyPlane src/CrBFData src/CrCmap src/CrCursor src/CrGC src/CrGlCur \
        src/CrPFBData src/CrPixmap src/CrWindow src/Cursor src/DefCursor src/DelProp \
        src/Depths src/DestSubs src/DestWind src/DisName src/DrArc src/DrArcs \
        src/DrLine src/DrLines src/DrPoint src/DrPoints src/DrRect src/DrRects \
        src/DrSegs src/ErrDes src/ErrHndlr src/evtomask src/EvToWire src/FetchName \
        src/FillArc src/FillArcs src/FillPoly src/FillRct src/FillRcts src/FilterEv \
        src/Flush src/Font src/FontInfo src/FontNames src/FreeCmap src/FreeCols \
        src/FreeCurs src/FreeEData src/FreeEventData src/FreeGC src/FreePix src/FSSaver \
        src/FSWrap src/GCMisc src/Geom src/GetAtomNm src/GetColor src/GetDflt \
        src/GetEventData src/GetFPath src/GetFProp src/GetGCVals src/GetGeom src/GetHColor \
        src/GetHints src/GetIFocus src/GetImage src/GetKCnt src/GetMoEv src/GetNrmHint \
        src/GetPCnt src/GetPntMap src/GetProp src/GetRGBCMap src/GetSOwner src/GetSSaver \
        src/GetStCmap src/GetTxtProp src/GetWAttrs src/GetWMCMapW src/GetWMProto src/globals \
        src/GrButton src/GrKeybd src/GrKey src/GrPointer src/GrServer src/Host \
        src/Iconify src/IfEvent src/imConv src/ImText16 src/ImText src/ImUtil \
        src/InitExt src/InsCmap src/IntAtom src/KeyBind src/KeysymStr src/KillCl \
        src/LiHosts src/LiICmaps src/LiProps src/ListExt src/LoadFont src/LockDis \
        src/locking src/LookupCol src/LowerWin src/Macros src/MapRaised src/MapSubs \
        src/MapWindow src/MaskEvent src/Misc src/ModMap src/MoveWin src/NextEvent \
        src/OCWrap src/OMWrap src/OpenDis src/ParseCmd src/ParseCol src/ParseGeom \
        src/PeekEvent src/PeekIfEv src/Pending src/PixFormats src/PmapBgnd src/PmapBord \
        src/PolyReg src/PolyTxt16 src/PolyTxt src/PropAlloc src/PutBEvent src/PutImage \
        src/Quarks src/QuBest src/QuColor src/QuColors src/QuCurShp src/QuExt \
        src/QuKeybd src/QuPntr src/QuStipShp src/QuTextE16 src/QuTextExt src/QuTileShp \
        src/QuTree src/RaiseWin src/RdBitF src/RecolorC src/ReconfWin src/ReconfWM \
        src/Region src/RegstFlt src/RepWindow src/RestackWs src/RotProp src/ScrResStr \
        src/SelInput src/SendEvent src/SetBack src/SetClMask src/SetClOrig src/SetCRects \
        src/SetDashes src/SetFont src/SetFore src/SetFPath src/SetFunc src/SetHints \
        src/SetIFocus src/SetLocale src/SetLStyle src/SetNrmHint src/SetPMask src/SetPntMap \
        src/SetRGBCMap src/SetSOwner src/SetSSaver src/SetState src/SetStCmap src/SetStip \
        src/SetTile src/SetTSOrig src/SetTxtProp src/SetWMCMapW src/SetWMProto src/StBytes \
        src/StColor src/StColors src/StName src/StNColor src/StrKeysym src/StrToText \
        src/Sync src/Synchro src/Text16 src/Text src/TextExt16 src/TextExt \
        src/TextToStr src/TrCoords src/UndefCurs src/UngrabBut src/UngrabKbd src/UngrabKey \
        src/UngrabPtr src/UngrabSvr src/UninsCmap src/UnldFont src/UnmapSubs src/UnmapWin \
        src/VisUtil src/WarpPtr src/Window src/WinEvent src/Withdraw src/WMGeom \
        src/WMProps src/WrBitF src/xcb_disp src/xcb_io src/XlibAsync src/XlibInt \
        src/Xrm src/x11_xcb src/reallocarray"
    XCMS="\
        src/xcms/AddDIC src/xcms/AddSF src/xcms/CCC src/xcms/CvColW src/xcms/CvCols src/xcms/HVC \
        src/xcms/HVCGcC src/xcms/HVCGcV src/xcms/HVCGcVC src/xcms/HVCMnV src/xcms/HVCMxC src/xcms/HVCMxV \
        src/xcms/HVCMxVC src/xcms/HVCMxVs src/xcms/HVCWpAj src/xcms/IdOfPr src/xcms/LRGB src/xcms/Lab \
        src/xcms/LabGcC src/xcms/LabGcL src/xcms/LabGcLC src/xcms/LabMnL src/xcms/LabMxC src/xcms/LabMxL \
        src/xcms/LabMxLC src/xcms/LabWpAj src/xcms/Luv src/xcms/LuvGcC src/xcms/LuvGcL src/xcms/LuvGcLC \
        src/xcms/LuvMnL src/xcms/LuvMxC src/xcms/LuvMxL src/xcms/LuvMxLC src/xcms/LuvWpAj src/xcms/OfCCC \
        src/xcms/PrOfId src/xcms/QBlack src/xcms/QBlue src/xcms/QGreen src/xcms/QRed src/xcms/QWhite \
        src/xcms/QuCol src/xcms/QuCols src/xcms/SetCCC src/xcms/SetGetCols src/xcms/StCol src/xcms/StCols \
        src/xcms/UNDEFINED src/xcms/XRGB src/xcms/XYZ src/xcms/cmsAllCol src/xcms/cmsAllNCol src/xcms/cmsCmap \
        src/xcms/cmsColNm src/xcms/cmsGlobls src/xcms/cmsInt src/xcms/cmsLkCol src/xcms/cmsMath src/xcms/cmsProp \
        src/xcms/cmsTrig src/xcms/uvY src/xcms/xyY"
    XKB="\
        src/xkb/XKB src/xkb/XKBBind src/xkb/XKBCompat src/xkb/XKBCtrls src/xkb/XKBCvt src/xkb/XKBGetMap \
        src/xkb/XKBGetByName src/xkb/XKBNames src/xkb/XKBRdBuf src/xkb/XKBSetMap src/xkb/XKBUse src/xkb/XKBleds \
        src/xkb/XKBBell src/xkb/XKBGeom src/xkb/XKBSetGeom src/xkb/XKBExtDev src/xkb/XKBList src/xkb/XKBMisc \
        src/xkb/XKBMAlloc src/xkb/XKBGAlloc src/xkb/XKBAlloc"
    I18N="\
        src/xlibi18n/XlcSL src/xlibi18n/XDefaultIMIF src/xlibi18n/XDefaultOMIF src/xlibi18n/xim_trans src/xlibi18n/ICWrap src/xlibi18n/IMWrap \
        src/xlibi18n/imKStoUCS src/xlibi18n/lcCT src/xlibi18n/lcCharSet src/xlibi18n/lcConv src/xlibi18n/lcDB src/xlibi18n/lcDynamic \
        src/xlibi18n/lcFile src/xlibi18n/lcGeneric src/xlibi18n/lcInit src/xlibi18n/lcPrTxt src/xlibi18n/lcPubWrap src/xlibi18n/lcPublic \
        src/xlibi18n/lcRM src/xlibi18n/lcStd src/xlibi18n/lcTxtPr src/xlibi18n/lcUTF8 src/xlibi18n/lcUtil src/xlibi18n/lcWrap \
        src/xlibi18n/mbWMProps src/xlibi18n/mbWrap src/xlibi18n/utf8WMProps src/xlibi18n/utf8Wrap src/xlibi18n/wcWrap"
    MODS="\
        modules/lc/def/lcDefConv modules/lc/gen/lcGenConv modules/lc/Utf8/lcUTF8Load modules/om/generic/omDefault modules/om/generic/omGeneric modules/om/generic/omImText modules/om/generic/omText \
        modules/om/generic/omTextEsc modules/om/generic/omTextExt modules/om/generic/omTextPer modules/om/generic/omXChar modules/im/ximcp/imCallbk modules/im/ximcp/imDefFlt \
        modules/im/ximcp/imDefIc modules/im/ximcp/imDefIm modules/im/ximcp/imDefLkup modules/im/ximcp/imDispch modules/im/ximcp/imEvToWire modules/im/ximcp/imExten \
        modules/im/ximcp/imImSw modules/im/ximcp/imInsClbk modules/im/ximcp/imInt modules/im/ximcp/imLcFlt modules/im/ximcp/imLcGIc modules/im/ximcp/imLcIc \
        modules/im/ximcp/imLcIm modules/im/ximcp/imLcLkup modules/im/ximcp/imLcPrs modules/im/ximcp/imLcSIc modules/im/ximcp/imRmAttr modules/im/ximcp/imRm \
        modules/im/ximcp/imThaiFlt modules/im/ximcp/imThaiIc modules/im/ximcp/imThaiIm modules/im/ximcp/imTrans modules/im/ximcp/imTransR modules/im/ximcp/imTrX"
    sed 's/char mb2\[XLC_PUBLIC(ic->core.im->core.lcd, mb_cur_max)\];/char mb2[16];/' modules/im/ximcp/imLcLkup.c > imLcLkup.c.new
    mv imLcLkup.c.new modules/im/ximcp/imLcLkup.c
    INC="-Isrc -Iinclude -Iinclude/X11 -Isrc/xcms -Isrc/xkb -Isrc/xlibi18n -Imodules/im/ximcp -Imodules/lc/gen -Imodules/lc/def -Imodules/om/generic"
    DEFS="-O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_POSIX_THREAD_SAFE_FUNCTIONS=200809L -DHAVE_CONFIG_H $INC"
    export DEFS
    if command -v pkgparallel >/dev/null 2>&1; then PAR="pkgparallel ${JOBS:+-j $JOBS}"; else PAR="xargs -n 1"; fi
    printf '%s\n' $SRC $XCMS $XKB $I18N $MODS | $PAR sh -c '
        f=$1
        o=$(echo "$f" | tr / _)
        case $f in
        src/*/*) XD= ;;
        src/*) XD="-DX11_t -DTRANS_CLIENT" ;;
        *) XD= ;;
        esac
        [ -f "$o.o" ] || { cc $DEFS $XD -c "$f.c" -o "$o.tmp" && mv "$o.tmp" "$o.o"; }
    ' sh
    OBJS=
    for f in $SRC $XCMS $XKB $I18N $MODS; do
        OBJS="$OBJS $(echo $f | tr / _).o"
    done
    rm -f libX11.a
    ar rcs libX11.a $OBJS
}

package() {
    cd "$srcdir/libX11-1.8.7"
    mkdir -p "$pkgdir/usr/lib/pkgconfig" "$pkgdir/usr/include/X11"
    cp libX11.a "$pkgdir/usr/lib/"
    for h in Xlib.h Xlibint.h Xutil.h Xresource.h Xregion.h Xcms.h Xlocale.h XKBlib.h cursorfont.h ImUtil.h Xlib-xcb.h XlibConf.h; do
        cp include/X11/$h "$pkgdir/usr/include/X11/"
    done
    cat > "$pkgdir/usr/lib/pkgconfig/x11.pc" <<'EOT'
Name: X11
Description: X Library
Version: 1.8.7
Requires: xproto kbproto
Requires.private: xcb
Libs: -lX11
Cflags:
EOT
}
