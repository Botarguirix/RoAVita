#!/bin/bash
# RivalsConversor.exe (Windows, 32 bits: vale en cualquier Windows 10/11) -> work/pc/. Necesita MSYS2 con mingw32 (gcc y zlib) y la VPK publica ya hecha.
#   bash tools/directo/conversor_pc.sh [vpk base, por defecto work/directo/f3/solo.vpk]
set -eu
cd "$(dirname "$0")/../.."; export PATH=${MINGW:-/c/msys64/mingw32/bin}:$PATH; W=work/pc; mkdir -p $W; cp "${1:-work/directo/f3/solo.vpk}" $W/base.vpk
cat > $W/app.manifest <<'M'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
<trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges><requestedExecutionLevel level="asInvoker" uiAccess="false"/></requestedPrivileges></security></trustInfo>
<application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings><activeCodePage xmlns="http://schemas.microsoft.com/SMI/2019/WindowsSettings">UTF-8</activeCodePage></windowsSettings></application>
</assembly>
M
printf '1 24 "work/pc/app.manifest"\nVPK RCDATA "work/pc/base.vpk"\n' > $W/r.rc
windres $W/r.rc $W/r.o
gcc -O2 -Wall -Wno-parentheses -Wno-misleading-indentation -Wno-format-truncation -Itools -Itools/directo -static -s -Wl,--large-address-aware -o $W/RivalsConversor.exe tools/directo/conversor_pc.c tools/directo/convierte.c tools/directo/datos.c tools/directo/emit.c tools/directo/x86dec.c $W/r.o -lz
ls -l $W/RivalsConversor.exe
