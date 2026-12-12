#!/bin/bash
# build-clang.sh - ShiftDeck's head-unit parts without the QNX SDK.
#
#   out/clang/shift-deck-qnx    the worker (executable, /usr/lib/ldqnx.so.2)
#   out/clang/libShiftDeck.so   the HMI plugin
#   out/clang/libclusterhud.so  the clusterhud client library, when CLUSTERHUD_SRC names a clusterhud checkout
#
# The method of nbtevo-carplay-advanced and clusterhud: clang for armv7-none-eabi, freestanding, ld.lld, and soname
# stand-ins instead of the unit's libraries; the unit resolves the imports when it loads the part. The C library headers
# are the minimal ones in qnx/include (every value there says where it was checked). qnx/imports.txt lists every symbol a
# part may import and the unit library that exports it; the stand-ins are made from it.
#
# Environment:
#   LLD=, OBJDUMP=, OBJCOPY=     tools (found on their own otherwise)
#   NBTEVO_FRAMEWORKS_DIR=       the unit's libAppFramework.A.so and libCoreFramework.A.so: the plugin is linked against
#                                them as well and must come out byte-identical to the stand-in link (stripped)
#   CLUSTERHUD_SRC=              a clusterhud checkout: its build.sh makes plugin/libclusterhud.so, copied and checked here
#   OUT=                         output directory (out/clang)
#
# Not built here (qcc only, build.sh): the other workers and plugins, gaugedeck-fileops (static).
set -euo pipefail
cd "$(dirname "$0")"
OUT=${OUT:-out/clang}
B=$OUT/obj
die() { echo "build-clang.sh: $*" >&2; exit 1; }

# ---- tools ------------------------------------------------------------------------------------------------------------
command -v clang >/dev/null 2>&1 || die "clang not found (needs one with the ARM target)"
RESOURCE=$(clang -print-resource-dir)
[ -f "$RESOURCE/include/stdint.h" ] || die "clang's own headers are missing ($RESOURCE/include)"

LLD=${LLD:-}
if [ -z "$LLD" ]; then
  for c in "$HOME/.rustup/toolchains/stable-aarch64-apple-darwin/lib/rustlib/aarch64-apple-darwin/bin/gcc-ld/ld.lld" \
           $(command -v ld.lld 2>/dev/null || true) "$HOME"/.rustup/toolchains/*/lib/rustlib/*/bin/gcc-ld/ld.lld; do
    [ -x "$c" ] && { LLD=$c; break; }
  done
fi
[ -n "$LLD" ] && [ -x "$LLD" ] || die "ld.lld not found (install LLVM lld or set LLD=; a rustup toolchain has one under lib/rustlib/*/bin/gcc-ld)"

OBJDUMP=${OBJDUMP:-}
if [ -z "$OBJDUMP" ]; then
  for c in llvm-objdump /opt/homebrew/opt/llvm/bin/llvm-objdump /usr/local/opt/llvm/bin/llvm-objdump objdump; do
    p=$(command -v "$c" 2>/dev/null) && { OBJDUMP=$p; break; }
  done
fi
[ -n "$OBJDUMP" ] || die "llvm-objdump not found (set OBJDUMP=)"

OBJCOPY=${OBJCOPY:-}
if [ -z "$OBJCOPY" ]; then
  for c in $(command -v llvm-objcopy 2>/dev/null || true) "$HOME"/.rustup/toolchains/*/lib/rustlib/*/bin/rust-objcopy; do
    [ -x "$c" ] && { OBJCOPY=$c; break; }
  done
fi

# ---- flags ------------------------------------------------------------------------------------------------------------
# softfp with VFPv3: the qcc build's code uses VFP instructions with doubles passed in core registers (its
# .ARM.attributes: Tag_FP_arch VFPv3, no Tag_ABI_VFP_args); libm.so.2 is called the same way.
TARGET=(-target armv7-none-eabi -march=armv7-a -mfloat-abi=softfp -mfpu=vfpv3 -mno-unaligned-access)
CF=("${TARGET[@]}" -fPIC -O2 -ffreestanding -fno-common -fno-unwind-tables -fno-asynchronous-unwind-tables
    -nostdinc -isystem "$RESOURCE/include" -isystem qnx/include -D__QNX__ -D__QNXNTO__ -Wall -Wextra -Werror)
C99=(-std=c99 -include stddef.h)
CXX98=(-std=gnu++98 -D_QNX_SOURCE -fno-exceptions -fno-rtti)
LDFLAGS=(-z max-page-size=4096 -z common-page-size=4096 -z norelro -z noseparate-code --no-rosegment
         --hash-style=sysv --no-eh-frame-hdr -z nognustack)

mkdir -p "$B" "$OUT/stubs"
rm -f "$OUT/shift-deck-qnx" "$OUT/libShiftDeck.so" "$OUT/libclusterhud.so"

# the objdump must read ARM ELF, or every check below would pass by reading nothing
printf '.text\nf: bx lr\n' > "$B/probe.s"
clang "${TARGET[@]}" -c "$B/probe.s" -o "$B/probe.o" || die "this clang cannot build for armv7-none-eabi"
"$OBJDUMP" -t "$B/probe.o" 2>/dev/null | grep -q ' f$' || die "$OBJDUMP cannot read ARM ELF files (set OBJDUMP= to llvm-objdump)"

# ---- soname stand-ins from qnx/imports.txt ------------------------------------------------------------------------------
# Functions become empty functions, data objects get their size (a stand-in must carry the type and size of the real
# export). The ELF of a part only records the sonames (DT_NEEDED) and the names it imports, so these stand-ins and the
# unit's libraries give the same file (checked against the real frameworks when NBTEVO_FRAMEWORKS_DIR is set).
stub() { # soname
  local so=$1 s=$B/stub-${1//+/x}.s
  printf '.syntax unified\n.arm\n' > "$s"
  awk -v so="$so" '!/^#/ && $1 == so {print $2, $3, $4}' qnx/imports.txt | while read -r sym kind size; do
    if [ "$kind" = object ]; then
      printf '.data\n.globl %s\n.type %s,%%object\n.size %s,%s\n%s: .space %s\n' "$sym" "$sym" "$sym" "$size" "$sym" "$size" >> "$s"
    else
      printf '.text\n.globl %s\n.type %s,%%function\n%s: bx lr\n' "$sym" "$sym" "$sym" >> "$s"
    fi
  done
  # the unit's libAppFramework.A.so exports these linker symbols; carplay-advanced's stand-in carries them for the same reason
  if [ "$so" = libAppFramework.A.so ]; then
    for sym in __exidx_end __bss_start _end _edata __exidx_start; do
      printf '.data\n.globl %s\n.type %s,%%object\n%s: .word 0\n' "$sym" "$sym" "$sym" >> "$s"
    done
  fi
  clang "${TARGET[@]}" -c "$s" -o "${s%.s}.o"
  "$LLD" -shared --hash-style=sysv -soname "$so" -o "$OUT/stubs/$so" "${s%.s}.o"
}
for so in libc.so.3 libm.so.2 libsocket.so.3 libstdc++.so.6 libAppFramework.A.so libCoreFramework.A.so; do stub "$so"; done

# ---- compile ----------------------------------------------------------------------------------------------------------
cc_c() { local o=$B/$(basename "${1%.*}").o; clang "${CF[@]}" "${C99[@]}" -Isrc/common -Isrc/ipc -Isrc/workers -c "$1" -o "$o"; echo "$o"; }
RT=("$(cc_c qnx/rt.c)")
clang "${TARGET[@]}" -c qnx/rt_div.S -o "$B/rt_div.o"; RT+=("$B/rt_div.o")
clang "${TARGET[@]}" -c qnx/crt0.S -o "$B/crt0.o"

WORKER=()
for f in src/workers/shift_deck_worker.c src/workers/shift_hud.c src/workers/shift_strip.c src/workers/shift_gear.c \
         src/workers/shift_light.c src/common/clusterhud_bind.c src/common/gauge_core.c src/common/diag_link.c \
         src/common/most/*.c; do
  WORKER+=("$(cc_c "$f")")
done
clang "${CF[@]}" "${CXX98[@]}" -Isrc/common -Isrc/ipc -Isdk -c src/plugins/shift_deck.cpp -o "$B/shift_deck.o"

# Nothing runs static constructors in the worker (crt0.S), and the plugin rule is the same as carplay-advanced's.
for o in "${WORKER[@]}" "$B/shift_deck.o" "${RT[@]}"; do
  if "$OBJDUMP" -h "$o" | grep -Eq '\.(init_array|fini_array|ctors|dtors)'; then die "$o has static constructors or destructors"; fi
done

# ---- link ---------------------------------------------------------------------------------------------------------------
# NEEDED order as qcc writes it: the libraries named on the command line, then libc.so.3 (build.sh: -lm -lsocket).
"$LLD" "${LDFLAGS[@]}" --dynamic-linker=/usr/lib/ldqnx.so.2 --image-base=0x100000 -e _start -o "$OUT/shift-deck-qnx" \
  "$B/crt0.o" "${WORKER[@]}" "${RT[@]}" -L"$OUT/stubs" -l:libm.so.2 -l:libsocket.so.3 -l:libc.so.3

plugin_link() { # output frameworks-dir
  "$LLD" "${LDFLAGS[@]}" -shared -soname libShiftDeck.so --allow-shlib-undefined -o "$1" \
    "$B/shift_deck.o" "$B/gauge_core.o" "${RT[@]}" \
    "$2/libAppFramework.A.so" "$2/libCoreFramework.A.so" \
    -L"$OUT/stubs" -l:libm.so.2 -l:libsocket.so.3 -l:libstdc++.so.6 -l:libc.so.3
}
plugin_link "$OUT/libShiftDeck.so" "$OUT/stubs"
if [ -n "${NBTEVO_FRAMEWORKS_DIR:-}" ]; then
  for lib in libAppFramework.A.so libCoreFramework.A.so; do
    [ -f "$NBTEVO_FRAMEWORKS_DIR/$lib" ] || die "NBTEVO_FRAMEWORKS_DIR has no $lib"
  done
  [ -n "$OBJCOPY" ] || die "NBTEVO_FRAMEWORKS_DIR is set but no llvm-objcopy/rust-objcopy was found (set OBJCOPY=)"
  plugin_link "$B/libShiftDeck-real.so" "$NBTEVO_FRAMEWORKS_DIR"
  "$OBJCOPY" --strip-all "$OUT/libShiftDeck.so" "$B/a.so"
  "$OBJCOPY" --strip-all "$B/libShiftDeck-real.so" "$B/b.so"
  cmp -s "$B/a.so" "$B/b.so" || die "the plugin linked against the stand-ins differs from the one linked against the real frameworks"
  echo "frameworks: the stand-in link and the link against NBTEVO_FRAMEWORKS_DIR are byte-identical (stripped)"
fi

# ---- the clusterhud client library ----------------------------------------------------------------------------------
if [ -n "${CLUSTERHUD_SRC:-}" ]; then
  [ -x "$CLUSTERHUD_SRC/build.sh" ] || die "CLUSTERHUD_SRC has no build.sh"
  LLD="$LLD" OBJDUMP="$OBJDUMP" "$CLUSTERHUD_SRC/build.sh" > "$B/clusterhud-build.log" 2>&1 \
    || { cat "$B/clusterhud-build.log" >&2; die "clusterhud's build.sh failed"; }
  cp "$CLUSTERHUD_SRC/plugin/libclusterhud.so" "$OUT/libclusterhud.so"
fi

# ---- checks -------------------------------------------------------------------------------------------------------------
word() { od -An -tu"$3" -j"$2" -N"$3" "$1" | tr -d ' '; }   # file offset size
check() { # file type(2 exec, 3 shared) expected-NEEDED...
  local f=$1 type=$2; shift 2
  local want="$*" have bad=0 sym lib n=0 u=0
  [ "$(head -c 4 "$f" | od -An -c | tr -d ' ')" = '177ELF' ] || die "$f is not ELF"
  [ "$(word "$f" 4 1)$(word "$f" 5 1)" = 11 ] || die "$f is not 32-bit little-endian"
  [ "$(word "$f" 16 2)" = "$type" ] || die "$f has ELF type $(word "$f" 16 2), expected $type"
  [ "$(word "$f" 18 2)" = 40 ] || die "$f is not ARM"
  [ $(( $(word "$f" 36 4) >> 24 )) = 5 ] || die "$f is not ARM EABI version 5"
  have=$("$OBJDUMP" -p "$f" | awk '$1 == "NEEDED" {printf "%s%s", sep, $2; sep=" "}')
  [ "$have" = "$want" ] || die "$f NEEDED is '$have', expected '$want'"
  if "$OBJDUMP" -p "$f" | grep -q TEXTREL; then die "$f has text relocations"; fi
  # dynamic relocations: only the kinds the unit's loader handles in the qcc build and carplay-advanced's plugins
  local kinds
  kinds=$("$OBJDUMP" -R "$f" | awk '$2 ~ /^R_ARM_/ {print $2}' | sort -u | tr '\n' ' ')
  for k in $kinds; do
    case $k in R_ARM_RELATIVE|R_ARM_GLOB_DAT|R_ARM_JUMP_SLOT|R_ARM_ABS32) ;; *) die "$f has an unexpected relocation $k" ;; esac
  done
  if "$OBJDUMP" -T "$f" | grep '\*UND\*' | grep -q '__aeabi'; then
    "$OBJDUMP" -T "$f" | grep '\*UND\*' | grep '__aeabi' >&2; die "$f imports __aeabi helpers (rt.c must provide them)"
  fi
  echo "== $f: $(wc -c < "$f" | tr -d ' ') bytes, NEEDED $have, relocations ${kinds% }"
  for sym in $("$OBJDUMP" -T "$f" | awk '/\*UND\*/ && $NF != "*UND*" {print $NF}' | sort -u); do
    n=$((n + 1))
    lib=$(awk -v s="$sym" '!/^#/ && $2 == s {print $1; exit}' qnx/imports.txt)
    if [ -z "$lib" ]; then echo "   NOT LISTED  $sym"; bad=$((bad + 1)); fi
    case $sym in _ZN3bmw*|_ZNK3bmw*) u=$((u + 1)) ;; esac
  done
  echo "   $n imports ($u of them bmw:: framework methods), all listed in qnx/imports.txt: $([ $bad = 0 ] && echo yes || echo NO)"
  [ $bad = 0 ] || die "$f imports $bad symbols that qnx/imports.txt does not list"
}
check "$OUT/shift-deck-qnx" 2 libm.so.2 libsocket.so.3 libc.so.3
# PT_INTERP: the segment's file offset and size from the program headers, then the bytes themselves
read -r ioff isize < <("$OBJDUMP" -p "$OUT/shift-deck-qnx" | awk '$1 == "INTERP" {off = $3; getline; print off, $2}') \
  || die "shift-deck-qnx has no PT_INTERP segment"
interp=$(dd if="$OUT/shift-deck-qnx" bs=1 skip=$((ioff)) count=$((isize)) 2>/dev/null | tr -d '\0')
[ "$interp" = /usr/lib/ldqnx.so.2 ] || die "PT_INTERP is '$interp', expected /usr/lib/ldqnx.so.2"
echo "   PT_INTERP $interp"
check "$OUT/libShiftDeck.so" 3 libAppFramework.A.so libCoreFramework.A.so libm.so.2 libsocket.so.3 libstdc++.so.6 libc.so.3
if [ -f "$OUT/libclusterhud.so" ]; then check "$OUT/libclusterhud.so" 3 libc.so.3; fi
echo "build-clang.sh: done ($OUT)"
