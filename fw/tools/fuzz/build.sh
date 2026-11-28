#!/bin/sh
# build.sh ogg|vorbis|opus|vorbis-heap|mp3|flac|alac|alac-ns|mpc|wv|mule|mp4|aac|aacpkt|tags|fat [TREMOR_DIR]
# flac, alac, mpc, wv: codec_flac.c (dr_flac), mp4.c + codec_alac.c + alacdec.c, codec_mpc.c +
# libmpcdec, codec_wavpack.c + libwavpack (its malloc: libc's, for ASan);
# the accelerators (ECHO_HIFIACC, ECHO_SYNTH) are off, ECHO_NO_HWALAC stubs the ALAC one.
# Host builds of the core B Ogg code for fuzz_host.c (docs/FUZZING.md). ogg, vorbis and opus:
# ASan + UBSan (signed shifts and Tremor's deliberate overflows left out), trace-pc coverage on
# the code under test only. vorbis-heap: core B's own hifi/heap.c in place of libc malloc, no
# ASan (it cannot see inside that heap), for faults that only that allocator shows.
# -funsigned-char as on ARM. Output: build/<target>/fuzz next to this script. Paths are relative
# to this script's directory (the repository path may contain spaces): TREMOR_DIR too.
set -e
cd "$(dirname "$0")"
T=$1; FW=../..; TP=../../../third_party; TREM=${2:-$TP/tremor-lowmem}
SAN="-fsanitize=address,undefined -fno-sanitize=shift-base,signed-integer-overflow -fno-sanitize-recover=all -fno-omit-frame-pointer"
COV="-fsanitize-coverage=trace-pc"
CF="${OPT:--O1} -g -w -std=gnu99 -funsigned-char -I$FW/hifi -I$FW/src"
OUT=build/$T; mkdir -p $OUT
REN=""; LIBS=""
TREM_SRC=""
for f in bitwise codebook dsp floor1 floor_lookup info mapping0 mdct misc res012; do TREM_SRC="$TREM_SRC $TREM/$f.c"; done
case $T in
ogg)    DEF=-DT_OGG; INC=""; SRC="$FW/hifi/oggpage.c";;
vorbis) DEF="-DT_VORBIS -DECHO_NO_HWFFT -DECHO_NO_FLOOR0 -DECHO_HEAP_ALLOCA"; INC="-I$TREM"
        SRC="$FW/hifi/oggpage.c $FW/hifi/codec_vorbis.c $TREM_SRC";;
vorbis-heap)
        DEF="-DT_VORBIS -DECHO_NO_HWFFT -DREAL_HEAP -DECHO_NO_FLOOR0 -DECHO_HEAP_ALLOCA"; INC="-I$TREM"; SAN=""
        REN="-Dmalloc=hmalloc -Dfree=hfree -Dcalloc=hcalloc -Drealloc=hrealloc"
        SRC="$FW/hifi/oggpage.c $FW/hifi/codec_vorbis.c $FW/hifi/heap.c $TREM_SRC";;
opus)   OD=$TP/opus
        DEF="-DT_OPUS -DOPUS_BUILD -DFIXED_POINT -DDISABLE_FLOAT_API -DNONTHREADSAFE_PSEUDOSTACK -DCUSTOM_SUPPORT -DGLOBAL_STACK_SIZE=16384 -DDEC_MEM_SIZE=26624 -DECHO_DECODER_ONLY"
        INC="-I$FW/hifi/opus -I$OD/include -I$OD/celt -I$OD/silk -I$OD/silk/fixed -I$OD"
        SRC="$FW/hifi/oggpage.c $FW/hifi/codec_opus.c"
        for v in CELT_SOURCES SILK_SOURCES SILK_SOURCES_FIXED OPUS_SOURCES; do
          SRC="$SRC $(make -s -f - -C $OD print V=$v <<MK
include celt_sources.mk
include silk_sources.mk
include opus_sources.mk
print: ; @echo \$(addprefix $OD/,\$(\$(V)))
MK
)"; done;;
mp4)    DEF=-DT_MP4; INC="-I$FW/src"; SRC="$FW/src/mp4.c";;
tags)   DEF=-DT_TAGS; INC="-I$FW/src"; SRC="$FW/src/tags.c";;
fat)    DEF=-DT_FAT; INC="-I$FW/src"; SRC="$FW/src/fat.c";;
aac|aacpkt)
        PA=$TP/pvaacdec/src
        DEF="-DT_$(echo $T | tr a-z A-Z) -DECHO_NO_HWFFT -DOSCL_IMPORT_REF= -DOSCL_EXPORT_REF="; INC="-I$FW/src -I$PA"
        SRC="$FW/hifi/codec_aac.c $(ls $PA/*.cpp)"
        [ $T = aac ] && SRC="$FW/src/mp4.c $SRC";;
flac)   REN="-Wno-error=incompatible-pointer-types"   # dr_flac: uint64_t * vs unsigned long long * on the PC
        DEF="-DT_FLAC"; INC="-I$FW/hifi"; SRC="$FW/hifi/codec_flac.c";;
alac|alac-ns)   DEF="-DT_ALAC -DECHO_NO_HWALAC"; INC="-I$FW/src"; SRC="$FW/src/mp4.c $FW/hifi/codec_alac.c $FW/hifi/alacdec.c";;
mpc)    PC=${MPC_DIR:-$TP/libmpcdec}; REN="-fcommon"      # codec_mpc.c: see CMPC below
        DEF="-DT_MPC -DMPC_FIXED_POINT"; INC="-I$PC/include -I$PC"
        SRC="$FW/hifi/codec_mpc.c"
        for f in huffman mpc_bits_reader mpc_decoder mpc_demux requant streaminfo synth_filter; do SRC="$SRC $PC/$f.c"; done;;
wv)     PW=$TP/wavpack
        DEF="-DT_WV -DNO_TAGS -DECHO_MINI"; INC="-I$PW/include -I$PW/src"
        SRC="$FW/hifi/codec_wavpack.c"
        for f in open_utils unpack unpack_utils unpack_floats unpack_seek read_words common_utils decorr_utils entropy_utils; do SRC="$SRC $PW/src/$f.c"; done;;
mule)   PU=$TP/mule                             # the fixed-point decoder, its FFT in software
        DEF="-DT_MULE -DECHO_NO_HWFFT -DMULE_NO_MALLOC -DMULE_DEC_V5_ONLY"; INC="-I$PU"
        SRC="$FW/hifi/oggpage.c $FW/hifi/codec_mule.c $PU/dec.c $PU/model.c $PU/models.c"
        LIBS=-lm;;                              # model.c's encoder-side cost (log2), unused
mp3)    PM=$TP/pvmp3dec
        DEF=-DT_MP3; INC="-I$PM/include -I$PM/src"
        SRC="$FW/hifi/codec_mp3.c $(ls $PM/src/*.cpp)";;
*) echo "usage: build.sh ogg|vorbis|opus|vorbis-heap|mp3|flac|alac|mpc|wv|mule|mp4|aac|aacpkt|tags|fat [TREMOR_DIR]"; exit 1;;
esac
# alac-ns: alac without the shift-exponent check; alacdec.c shifts by 32 or more on odd streams
# (as the Apple reference does, and as ARM defines it), which stops the run before the real bugs
[ "$T" = alac-ns ] && SAN="$SAN -fno-sanitize=shift-exponent"
OBJS=""
# the PacketVideo decoders are C++ (no exceptions, no RTTI), as in the firmware Makefile, but
# without PV_ARM_GCC_V5: their portable C fixed-point operations instead of the ARM ones
CXXF="${OPT:--O1} -g -w -funsigned-char -fno-exceptions -fno-rtti -Wno-narrowing -DOSCL_UNUSED_ARG(x)=(void)(x)"
# Files built without ASan (UBSan and coverage kept): pipelined loops that read one element past
# a table on their last pass, a value never used (docs/FUZZING.md, "Limits")
NOASAN="trans4m_freq_2_time_fxp.cpp"
SAN_NA=$(echo "$SAN" | sed 's/address,//')
# codec_mpc.c defines the C library functions libmpcdec needs (malloc over core B's heap, a stub
# pow and sprintf...); on the PC they would replace libc's and recurse. Renamed there, libmpcdec
# then calls libc's: ASan sees its blocks.
CMPC="-Dmalloc=mpc_malloc -Dcalloc=mpc_calloc -Dfree=mpc_free -Dsprintf=mpc_sprintf"
# codec_wavpack.c likewise defines strcpy, strncmp, labs, newlib's _ctype_ and malloc (over
# heap.c's heap_malloc..., here libc's)
CWV="-Dstrcpy=wv_strcpy -Dstrncmp=wv_strncmp -Dlabs=wv_labs -D_ctype_=wv_ctype_ -Dmalloc=wv_malloc -Dcalloc=wv_calloc -Drealloc=wv_realloc -Dfree=wv_free"
for s in $SRC; do
  case " $NOASAN " in *" $(basename $s) "*) S=$SAN_NA;; *) S=$SAN;; esac
  case $s in
  *.cpp) o=$OUT/$(basename $(dirname $s))_$(basename $s .cpp).o
         # shifts of 32 bits or more: arithmetic on ARM (sign fill), used by the PV decoders on
         # valid files (ms_synt.cpp); not a memory error, so not checked here
         g++ $CXXF $S -fno-sanitize=shift $COV $DEF $INC -c $s -o $o;;
  *)     o=$OUT/$(basename $(dirname $s))_$(basename $s .c).o
         X=""; [ "$T:$(basename $s)" = mpc:codec_mpc.c ] && X=$CMPC
         [ "$T:$(basename $s)" = wv:codec_wavpack.c ] && X=$CWV
         gcc $CF $S $COV $DEF $INC $REN $X -c $s -o $o;;
  esac
  OBJS="$OBJS $o"
done
gcc $CF $SAN $DEF $INC fuzz_host.c $OBJS $LIBS -o $OUT/fuzz
echo "$(pwd)/$OUT/fuzz"
