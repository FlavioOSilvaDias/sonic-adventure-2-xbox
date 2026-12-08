! njPopMatrix and njPopMatrixEx for the SH-4 run, whole: each the depth
! test its shipped C makes, then the shipped #pragma asm block, which
! tools/split.py can't take from inside a function. the blocks are
! sdk/ninja/njPopMatrix.c's and sdk/ninja/njPopMatrixEx.c's as they are; the
! tests ahead of them, here hand-written, give the blocks the registers the
! sources' comments say SHC leaves: for njPopMatrix the count in R4, the
! depth's address in R5 and depth - count in R3, for njPopMatrixEx the
! depth less 1 in R0 and its address in R5
        .text
        .global _njPopMatrix
        .global _njPopMatrixEx
        .align  2
_njPopMatrix:
        mov.l   depth,r5
        mov.l   @r5,r3
        sub     r4,r3                   ! the subtraction is unsigned: only 0
        tst     r3,r3                   ! is under 1
        bf      pop
        rts
        mov     #0,r0
pop:
        shll2   r4
        mov.l   r3,@r5
        shll2   r4
        mov.l   current,r5
        shll2   r4
        mov.l   @r5,r1
        sub     r4,r1
        mov.l   r1,@r5
        fschg
        fmov    @r1+,xd0
        fmov    @r1+,xd2
        fmov    @r1+,xd4
        fmov    @r1+,xd6
        fmov    @r1+,xd8
        fmov    @r1+,xd10
        fmov    @r1+,xd12
        fmov    @r1+,xd14
        fschg
        rts
        mov     #1,r0

        .align  2
_njPopMatrixEx:
        mov.l   depth,r5
        mov.l   @r5,r0
        add     #-1,r0
        cmp/pl  r0                      ! the decrement, as a signed word
        bt      pop_ex
        rts
        mov     #0,r0
pop_ex:
        mov.l   r0,@r5
        mov.l   current,r5
        mov.l   @r5,r1
        add     #-64,r1
        mov.l   r1,@r5
        fschg
        fmov    @r1+,xd0
        fmov    @r1+,xd2
        fmov    @r1+,xd4
        fmov    @r1+,xd6
        fmov    @r1+,xd8
        fmov    @r1+,xd10
        fmov    @r1+,xd12
        fmov    @r1+,xd14
        fschg
        rts
        mov     #1,r0

        .align  2
depth:
        .long   __nj_stack_size_
current:
        .long   __nj_current_matrix_ptr_
