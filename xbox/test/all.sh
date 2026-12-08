#!/bin/sh
# run every translation test of xbox/test/, each by run.sh with the shipped
# assembly and the port's C, and fail where any shows a real difference.
# Run it from the checkout's root after make dc and make xbox-pc-test.
#
# the SH-4 side is the shipped assembly, which make dc doesn't build where
# its non-matching side is C: a .src file translates by build/shckit, and a
# C source's shipped bodies are cut to the shipped side (shc_side.py),
# split from the C by tools/split.py, and translated by build/shckit
set -u
o=build/pc/test/orig x=xbox/sdk/ninja m=xbox/test/xmtrx.c b=build/pc/test/orig/sdk/ninja
status=0
mkdir -p build/pc/test $b
run() {
    xbox/test/run.sh "$@" > build/pc/test/run.log 2>&1
    line=$(grep 'lines;' build/pc/test/run.log)
    echo "${line:-$1: failed to run, as build/pc/test/run.log shows}"
    case $line in
    *" 0 real,"*) ;;
    *) status=1 ;;
    esac
}
# $o/PATH.s, the GNU as text of the shipped PATH.src
src_asm() {
    mkdir -p "$o/$(dirname "$1")"
    build/shckit translate -o "$o/$1.s" "$1.src"
}
# $o/PATH_inline.s, the GNU as text of PATH.c's shipped bodies, inline and
# file-scope, and $o/PATH.c, its shipped side's C, which includes them
c_asm() {
    mkdir -p "$o/$(dirname "$1")"
    python3 tools/shc_side.py "$1.c" > "$o/$1_shc.c" && \
        python3 tools/split.py "$o/$1_shc.c" "$o/$1.c" "$o/$1_inline.src" && \
        build/shckit translate -o "$o/$1_inline.s" "$o/$1_inline.src"
}
# $b/NAME_inline.s, the GNU as text of sdk/ninja/NAME.c's shipped bodies
ninja_asm() {
    c_asm "sdk/ninja/$1"
}
for f in src/collision/mesh modules/chao/pose_matrix sdk/ninja/njMem sdk/sofdec/mpeg_matrix sdk/sofdec/mpeg_window; do
    src_asm $f
done
for f in src/system/matrix modules/shared/vertex_colors; do
    c_asm $f
done
# vector.c's shipped matrix_push_unit holds its block mid-function, which
# tools/split.py refuses: its file-scope blocks go by asm_blocks.py, and
# matrix_push_unit's SH-4 side is xbox/test/matrix_push_unit.s
python3 xbox/test/asm_blocks.py src/system/vector.c "$o/src/system/vector_blocks.src" && \
    build/shckit translate -o "$o/src/system/vector_blocks.s" "$o/src/system/vector_blocks.src"
for f in njAddVector njSubVector njOuterProduct njFraction njRoundOff njGetMatrix njUnitMatrix njSetMatrix \
    njInitMatrix njRotateX njRotateY njRotateZ njRotateXYZ njRotateZXY njRotate njCalcVector njClipZ \
    njProjectScreen njMultiMatrix njMirror njInvertMatrix njDetMatrix njPushMatrix njTranslate \
    njTranslateV njScale njScaleV njGetTranslation njCalcPoint njInnerProduct njUnitVector njScalor njScalor2 \
    njSqrt njSin njCos njTan njRotateEx njCalcPoints njPushMatrixEx njTranslateEx njScaleEx njRoundUp \
    njSetCameraAngle njRollCameraInterest; do
    ninja_asm $f
done
# NAME and its Ninja sources, each by its shipped side's split C, which
# includes its bodies, and its C in xbox/
ninja() {
    name=$1
    shift
    asm= c=
    for f in "$@"; do
        case $f in
        +*) c="$c $x/${f#+}.c" ;;
        *) asm="$asm $b/$f.c" c="$c $x/$f.c" ;;
        esac
    done
    SH_DEFINES=-DDREAMCAST run "$name" "$asm" "$c $m"
}
run mesh $o/src/collision/mesh.s "xbox/src/collision/mesh.c $m"
ninja ninja1 njAddVector njSubVector njOuterProduct njFraction njRoundOff njGetMatrix
ninja ninja2 njUnitMatrix njSetMatrix njInitMatrix
ninja ninja3 njRotateX njRotateY njRotateZ
# the combined rotations call the single ones, whose C the x86 run links
ninja ninja4 njRotateXYZ njRotateZXY njRotate +njRotateX +njRotateY +njRotateZ
ninja ninja6 njCalcVector njClipZ njProjectScreen
ninja ninja7 njMultiMatrix njMirror njRotateX njRotateY
ninja ninja10 njInvertMatrix
ninja ninja11 njDetMatrix
# njPopMatrix's shipped C holds its block mid-function, so its SH-4 side is
# xbox/test/njPopMatrix.s
SH_DEFINES=-DDREAMCAST run ninja13 "xbox/test/njPopMatrix.s $(for f in njPushMatrix njTranslate njTranslateV njScale \
    njScaleV njGetTranslation njCalcPoint njInnerProduct njUnitVector njScalor njScalor2 njSqrt njSin njCos njTan; do
    printf '%s ' "$b/$f.c"; done)" "$(for f in njPushMatrix njPopMatrix njTranslate njTranslateV njScale njScaleV \
    njGetTranslation njCalcPoint njInnerProduct njUnitVector njScalor njScalor2 njSqrt njSin njCos njTan; do
    printf '%s ' "$x/$f.c"; done) $m"
# the second game's own: their shipped bodies with those they call on the
# SH-4, and on x86 the port's C, whose njRotateEx calls the single turns
SH_DEFINES=-DDREAMCAST run ninja14 "xbox/test/njPopMatrix.s $(for f in njRotateEx njCalcPoints njPushMatrixEx \
    njTranslateEx njScaleEx njRoundUp njSetCameraAngle njRollCameraInterest njUnitMatrix njRotate njCalcVector \
    njUnitVector; do printf '%s ' "$b/$f.c"; done)" "$(for f in njRotateEx njCalcPoints njPushMatrixEx njPopMatrixEx \
    njTranslateEx njScaleEx njRoundUp njSetCameraAngle njRollCameraInterest njUnitMatrix njRotate njCalcVector \
    njUnitVector njRotateX njRotateY njRotateZ; do printf '%s ' "$x/$f.c"; done) $m"
# the game's own
SH_DEFINES=-DDREAMCAST run game "$o/src/system/vector_blocks.s xbox/test/matrix_push_unit.s $o/src/system/matrix.c \
    $o/modules/chao/pose_matrix.s $o/modules/shared/vertex_colors.c" "xbox/src/system/vector.c \
    $x/njPushMatrixEx.c xbox/src/system/matrix.c xbox/modules/chao/pose_matrix.c xbox/modules/shared/vertex_colors.c $m"
# tools/sh2c.py's translations, as make xbox-pc-test writes them under
# build/pc/sh2c/: the Chunk vertex kernels that read no global, and
# njMem.src's copies, by tools/src2inline.py
k="njCnkEasyVertexV njCnkEasyVertexV1 njCnkEasyVertexVD8 njCnkEasyVertexVN njCnkEasyVertexVN1 njCnkEasyVertexVND8 njCnkEasyVertexVNX njCnkEasyVertexVNX1 njCnkEasyVertexSHV njCnkEasyVertexSHVN njCnkSimpleVertexV njCnkSimpleVertexV1 njCnkSimpleVertexVD8 njCnkSimpleVertexVN njCnkSimpleVertexVN1 njCnkSimpleVertexSHV njCnkSimpleVertexSHVN"
for f in $k; do
    ninja_asm $f
done
g=build/pc/sh2c/sdk/ninja
SH_DEFINES=-DDREAMCAST run drawers "$o/sdk/ninja/njMem.s $(for f in $k; do printf '%s ' "$b/$f.c"; done)" \
    "$g/njMem.c $(for f in $k; do printf '%s ' "$g/$f.c"; done) $m"
# AHX's synthesis filter, the voices' (xbox/sdk/sofdec/mpeg_window.c)
run sofdec "$o/sdk/sofdec/mpeg_matrix.s $o/sdk/sofdec/mpeg_window.s" xbox/sdk/sofdec/mpeg_window.c
exit $status
