#!/usr/bin/env python3
"""Read-only decoder for Xenon VMX128 and selected classic Altivec instructions.

Opcode masks/register fields are transcribed from Xenia's PPC instruction
metadata (BSD-3-Clause; https://github.com/xenia-project/xenia). Ordinary PPC
instructions are handled by Capstone. The input image is never modified.
Addresses passed to this tool are original guest virtual addresses.
"""
from __future__ import annotations
import argparse
import struct
from pathlib import Path
try:
    from capstone import Cs, CS_ARCH_PPC, CS_MODE_BIG_ENDIAN, CS_MODE_64
except ImportError as error:  # Optional offline toolchain dependency.
    Cs = None
    CS_ARCH_PPC = CS_MODE_BIG_ENDIAN = CS_MODE_64 = None
    _CAPSTONE_IMPORT_ERROR = error
else:
    _CAPSTONE_IMPORT_ERROR = None

BASE = 0x82000000
# mnemonic, base opcode, format; exact instruction encodings as in Xenia's
# tools/ppc-instructions.xml. Operand bits are removed with FORMAT_MASK.
TABLE = r"""
lvewx128 10000083 VX128_1
lvsl128 10000003 VX128_1
lvsr128 10000043 VX128_1
lvx128 100000c3 VX128_1
lvxl128 100002c3 VX128_1
lvlx128 10000403 VX128_1
lvlxl128 10000603 VX128_1
lvrx128 10000443 VX128_1
lvrxl128 10000643 VX128_1
stvewx128 10000183 VX128_1
stvx128 100001c3 VX128_1
stvxl128 100003c3 VX128_1
stvlx128 10000503 VX128_1
stvlxl128 10000703 VX128_1
stvrx128 10000543 VX128_1
stvrxl128 10000743 VX128_1
vaddfp128 14000010 VX128
vand128 14000210 VX128
vandc128 14000250 VX128
vmaddfp128 140000d0 VX128
vnmsubfp128 14000150 VX128
vnor128 14000290 VX128
vor128 140002d0 VX128
vperm128 14000000 VX128_2
vpkshss128 14000200 VX128
vpkshus128 14000240 VX128
vpkswss128 14000280 VX128
vpkswus128 140002c0 VX128
vpkuhum128 14000300 VX128
vpkuhus128 14000340 VX128
vpkuwum128 14000380 VX128
vpkuwus128 140003c0 VX128
vsel128 14000350 VX128
vslo128 14000390 VX128
vsro128 140003d0 VX128
vsubfp128 14000050 VX128
vxor128 14000310 VX128
vmulfp128 14000090 VX128
vmaddcfp128 14000110 VX128
vmsum3fp128 14000190 VX128
vmsum4fp128 140001d0 VX128
vcmpbfp128 18000180 VX128_R
vcmpeqfp128 18000000 VX128_R
vcmpequw128 18000200 VX128_R
vcmpgefp128 18000080 VX128_R
vcmpgtfp128 18000100 VX128_R
vexptefp128 180006b0 VX128_3
vlogefp128 180006f0 VX128_3
vmaxfp128 18000280 VX128
vminfp128 180002c0 VX128
vmrghw128 18000300 VX128
vmrglw128 18000340 VX128
vrefp128 18000630 VX128_3
vrfim128 18000330 VX128_3
vrfin128 18000370 VX128_3
vrfip128 180003b0 VX128_3
vrfiz128 180003f0 VX128_3
vrlw128 18000050 VX128
vrsqrtefp128 18000670 VX128_3
vslw128 180000d0 VX128
vspltisw128 18000770 VX128_3
vspltw128 18000730 VX128_3
vsraw128 18000150 VX128
vsrw128 180001d0 VX128
vupkhsb128 18000380 VX128
vupklsb128 180003c0 VX128
vpermwi128 18000210 VX128_P
vcfpsxws128 18000230 VX128_3
vcfpuxws128 18000270 VX128_3
vcsxwfp128 180002b0 VX128_3
vcuxwfp128 180002f0 VX128_3
vpkd3d128 18000610 VX128_4
vrlimi128 18000710 VX128_4
vupkd3d128 180007f0 VX128_3
vsldoi128 10000010 VX128_5
"""
FORMAT_MASK = {
    "VX128":   0xFC000000 | 0x3D0,
    "VX128_1": 0xFC000000 | 0x7F3,
    "VX128_2": 0xFC000000 | 0x210,
    "VX128_3": 0xFC000000 | 0x7F0,
    "VX128_4": 0xFC0000000 | 0x730,
    "VX128_5": 0xFC0000000 | 0x010,
    "VX128_P": 0xFC0000000 | 0x630,
    "VX128_R": 0xFC0000000 | 0x390,
}
LEGACY_XOPS = {0x7C00040E: "lvlx"}  # PowerPC X-form load-vector-left indexed
OPS = []
for line in TABLE.splitlines():
    fields = line.split()
    if len(fields) == 3:
        name, encoded, fmt = fields
        OPS.append((name, int(encoded, 16), fmt))


def field(word: "int", first: int, last: int) -> int:
    """Extract PowerPC IBM-numbered instruction bits [first:last]."""
    return (word >> (31 - last)) & ((1 << (last - first + 1)) - 1)


def vec_fields(word: "int") -> tuple[int, int, int]:
    vd = field(word, 6, 10) | (field(word, 28, 29) << 5)
    va = field(word, 11, 15) | (field(word, 26, 26) << 5) | (field(word, 21, 21) << 6)
    vb = field(word, 16, 20) | (field(word, 30, 31) << 5)
    return vd, va, vb


def decode_vmx128(word: "int") -> str | None:
    # Capstone 5.0.6 lacks this classic Altivec X-form in its PPC64 table.
    xop = word & 0xFC0007FE
    if xop in LEGACY_XOPSN‚ˆ˜[YHHQÐPÖWÖÔÖÞÜBˆ™]\›ˆ
ˆžÛ˜[YNMHžÙšY[
ÛÜ™‹L_K‚ˆˆœžÙšY[
ÛÜ™LKMJ_KžÙšY[
ÛÜ™M‹Œ
_H‚ˆˆŽÈÝÛÜ™ŒHÖHŠBˆ]ÈHÊ˜[YK›]
H›Üˆ˜[YKÜÛÙK›][ˆÔÂˆYˆ
ÛÜ™	ˆ“Ô“PUÓPTÒÖÙ›]JHOHÜÛÙWBˆYˆ›Ý]Î‚ˆ™]\›ˆ›Û™BˆYˆ[Š]ÊHOHN‚ˆ˜Z\ÙH˜[YQ\œ›ÜŠˆ˜[XšYÝ[Ý\È“VLŽÜÛÙHÝÛÜ™ŒNˆÚ]ßHŠBˆ˜[YK›]H]ÖÌBˆYˆ›]OH•–LŽÌHŽ‚ˆ™HšY[
ÛÜ™‹L
H
šY[
ÛÜ™ŽŽJHJBˆ\™ÜÈHˆœžÝ™KžÙšY[
ÛÜ™LKMJ_KžÙšY[
ÛÜ™M‹Œ
_H‚ˆ[Yˆ›]OH•–LŽŽ‚ˆ™˜K˜ˆH™X×ÙšY[ÊÛÜ™
Bˆ\™ÜÈHˆœžÝ™KœžÝ˜_KœžÝ˜ŸH‚ˆ[Yˆ›]OH•–LŽÌˆŽ‚ˆ™˜K˜ˆH™X×ÙšY[ÊÛÜ™
Bˆ\™ÜÈHˆœžÝ™KœžÝ˜_KœžÝ˜ŸKÙšY[
ÛÜ™ŒËJ_H‚ˆ[Yˆ›]OH•–LŽÌÈŽ‚ˆ™HšY[
ÛÜ™‹L
H
šY[
ÛÜ™ŽŽJHJBˆ˜ˆHšY[
ÛÜ™M‹Œ
H
šY[
ÛÜ™ÌÌJHJBˆ\™ÜÈHˆœžÝ™KœžÝ˜ŸKÙšY[
ÛÜ™LKMJ_H‚ˆ[Yˆ›]OH•–LŽÍŽ‚ˆ™HšY[
ÛÜ™‹L
H
šY[
ÛÜ™ŽŽJHJBˆ˜ˆHšY[
ÛÜ™M‹Œ
H
šY[
ÛÜ™ÌÌJHJBˆ\™ÜÈHˆœžÝ™KœžÝ˜ŸKÙšY[
ÛÜ™LKMJ_K^ÙšY[
ÛÜ™J_H‚ˆ[Yˆ›]OH•–LŽÍHŽ‚ˆ™˜K˜ˆH™X×ÙšY[ÊÛÜ™
Bˆ\™ÜÈHˆœžÝ™KœžÝ˜_KœžÝ˜ŸKÙšY[
ÛÜ™Œ‹J_H‚ˆ[Yˆ›]OH•–LŽÔŽ‚ˆ™HšY[
ÛÜ™‹L
H
šY[
ÛÜ™ŽŽJHJBˆ˜ˆHšY[
ÛÜ™M‹Œ
H
šY[
ÛÜ™ÌÌJHJBˆ\›HHšY[
ÛÜ™LKMJH
šY[
ÛÜ™ŒËJHJBˆ\™ÜÈHˆœžÝ™KœžÝ˜ŸK\›NŒÞH‚ˆ[Yˆ›]OH•–LŽÔˆŽ‚ˆ™˜K˜ˆH™X×ÙšY[ÊÛÜ™
Bˆ\™ÜÈHˆœžÝ™KœžÝ˜_KœžÝ˜ŸHˆ
È
‹˜ÈˆYˆšY[
ÛÜ™KJH[ÙHˆŠBˆ[ÙN‚ˆ˜Z\ÙH\ÜÙ\[Û‘\œ›ÜŠ›]
Bˆ™]\›ˆˆžÛ˜[YNMHØ\™ÜÎÍHÈÝÛÜ™ŒHÞÙ›]WH‚‚‚™Yˆ\Ø\ÜÙ[X›J]Nˆž]\ËÝ\ˆ[[™ˆ[˜\ÙNˆ[HTÑJHOˆ\ÝÜÝ—N‚ˆˆˆ‘\Ø\ÜÙ[X›HÜÝ\[™
Hœ›ÛHH›][XYÙHX\Y]˜\ÙXˆˆˆ‚ˆYˆ
Ý\[™˜\ÙJH	ˆÈÜˆ›Ý
˜\ÙHHÝ\[™H˜\ÙH
È[Š]JJN‚ˆ˜Z\ÙH˜[YQ\œ›ÜŠ[˜[YÛ™YÜˆÝ][Ù‹Z[XYÙHÝY\ÝY™\ÜÈ˜[™ÙHŠBˆYˆÜÈ\È›Û™N‚ˆ˜Z\ÙH[[YQ\œ›ÜŠØ\ÝÛ™H\È™\]Z\™YÈXÛÙHÜ™[˜\žHÈ[œÝXÝ[ÛœÈŠHœ›ÛHÐÐTÕÓ‘WÒSTÔ•ÑT”“Ô‚ˆØ\HÜÊÔ×ÐTÒÔËÔ×ÓSÑWÐ’Q×ÑS‘PSˆÔ×ÓSÑWÍ
BˆÝ]H×Bˆ›ÜˆYˆ[ˆ˜[™ÙJÝ\[™
N‚ˆÙ™œÙ]HYˆH˜\ÙBˆÛÜ™HÝXÝ[œXÚ×Ùœ›ÛJ’H‹]KÙ™œÙ]
VÌBˆ›^HXÛÙWÝ›^LŽ
ÛÜ™
BˆYˆ›^‚ˆ^H›^ˆ[ÙN‚ˆ[œÈH™^
Ø\™\Ø\ÛJ]VÛÙ™œÙ]›Ù™œÙ]
ÈKY‹JK›Û™JBˆ^H
ˆžÚ[œË›[™[[ÛšXÎMHÚ[œË›ÜÜÝŽÍHÈÝÛÜ™ŒH‚ˆYˆ[œÈ[™[œËœÚ^™HOH[ÙHˆ‹›Û™ÈÝÛÜ™ŒHÈ[™XÛÙYŠBˆÝ]˜\[™
ˆžØYŽŒHÝ^HŠBˆ™]\›ˆÝ]‚‚™YˆXZ[Š
HOˆ[‚ˆ\H\™Ü\œÙK\™Ý[Y[\œÙ\Š
Bˆ\˜YØ\™Ý[Y[
‹KZ[XYÙH‹™\]Z\™YUYK[H™›]šYËY[™X[ˆÈ[XYÙHŠBˆ\˜YØ\™Ý[Y[
‹KX˜\ÙH‹\O[[X™Hˆ[

KY˜][PTÑKˆ[H™ÝY\Ýš\X[Y™\ÜÈX\Y]š[HÙ™œÙ]
Y˜][ˆŒ
HŠBˆ\˜YØ\™Ý[Y[
‹K\Ý\‹™\]Z\™YUYK\O[[X™Hˆ[

Kˆ[H™š\œÝÝY\Ý[œÝXÝ[ÛˆY™\ÜÈ
[˜Û\Ú]™JHŠBˆ\˜YØ\™Ý[Y[
‹KY[™‹™\]Z\™YUYK\O[[X™Hˆ[

Kˆ[H™[™ÝY\Ý[œÝXÝ[ÛˆY™\ÜÈ
^Û\Ú]™JHŠBˆ\˜YØ\™Ý[Y[
‹K[Ý]]‹[H›Ü[Û˜[U‹NÝ]]š[NÈY˜][ÈÈÝÝ]ŠBˆ\™ÜÈH\œ\œÙWØ\™ÜÊ
Bˆ]HH]
\™ÜËš[XYÙJKœ™XYØž]\Ê
Bˆ›ÝÜÈH\Ø\ÜÙ[X›J]K\™ÜËœÝ\\™ÜË™[™\™ÜË˜˜\ÙJBˆXÛÙYÝ›^HÝ[J–Õ–LŽˆ[ˆ›ÝÈ›Üˆ›ÝÈ[ˆ›ÝÜÊBˆXÛÙYØ[]™XÈHÝ[J–ÖHˆ[ˆ›ÝÈ›Üˆ›ÝÈ[ˆ›ÝÜÊBˆ[œ™\ÛÛ™YHÝ[J[™XÛÙYˆ[ˆ›ÝÈ›Üˆ›ÝÈ[ˆ›ÝÜÊBˆ™\Ý[H—ˆ‹š›Ú[Š›ÝÜÊH
È—ˆ‚ˆYˆ\™ÜË›Ý]]‚ˆÝ]H]
\™ÜË›Ý]]
BˆÝ]œ\™[›ZÙ\Š\™[ÏUYK^\ÝÛÚÏUYJBˆÝ]Üš]WÝ^
™\Ý[[˜ÛÙ[™ÏH]‹NŠBˆš[
ˆ›Ý]]^ÛÝ]HŠBˆ[ÙN‚ˆš[
™\Ý[[™HˆŠBˆš[
ˆš[œÝXÝ[ÛœÏ^Û[Š›ÝÜÊ_H›^LŽ^ÙXÛÙYÝ›^H[]™X×Þ^ÙXÛÙYØ[]™XßH[œ™\ÛÛ™Y^Ý[œ™\ÛÛ™YH‹š[OW×Ú[\Ü×ÊœÞ\ÈŠKœÝ\œŠBˆ™]\›ˆYˆ[œ™\ÛÛ™YOH[ÙH‚‚šYˆ×Û˜[YW×ÈOH—×ÛXZ[—×ÈŽ‚ˆ˜Z\ÙHÞ\Ý[Q^]
XZ[Š
JB