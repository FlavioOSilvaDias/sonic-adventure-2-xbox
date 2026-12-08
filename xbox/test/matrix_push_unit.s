! matrix_push_unit for the SH-4 run, whole: src/system/vector.c's shipped
! #pragma asm block, which is the function's body but for its C return of
! TRUE, here the RTS after it. tools/split.py can't take a block from
! inside a function. the block's one FSCHG run, which mixes memory and
! register pair moves, here is three, each of one kind, in the same order,
! so that pairs.py rewrites the memory moves for qemu-sh4
        .text
        .global _matrix_push_unit
        .align  2
_matrix_push_unit:
        mov.l   max_size,r1
        mov.l   size,r6
        mov.l   @r1,r3
        mov.l   @r6,r2
        cmp/ge  r3,r2
        bf      room
        rts
        mov     #0,r0
room:
        add     #1,r2
        mov.l   current,r1
        mov.l   r2,@r6
        mov.l   @r1,r5
        add     #64,r5
        mov.l   r5,@r1
        mov     r5,r4
        fldi1   fr0
        fldi0   fr1
        fldi0   fr2
        fldi1   fr3
        fldi0   fr4
        fldi0   fr5
        fschg
        fmov    xd14,@-r5
        fmov    xd12,@-r5
        fmov    xd10,@-r5
        fmov    xd8,@-r5
        fmov    xd6,@-r5
        fmov    xd4,@-r5
        fmov    xd2,@-r5
        fmov    xd0,@-r5
        fschg
        add     #64,r4
        fschg
        fmov    dr0,xd0
        fmov    dr4,xd2
        fmov    dr2,xd4
        fmov    dr4,xd6
        fmov    dr4,xd8
        fmov    dr0,xd10
        fmov    dr4,xd12
        fmov    dr2,xd14
        fschg
        fschg
        fmov    xd14,@-r4
        fmov    xd12,@-r4
        fmov    xd10,@-r4
        fmov    xd8,@-r4
        fmov    xd6,@-r4
        fmov    xd4,@-r4
        fmov    xd2,@-r4
        fmov    xd0,@-r4
        fschg
        rts
        mov     #1,r0
        .align  2
max_size:
        .long   __nj_max_stack_size_
size:
        .long   __nj_stack_size_
current:
        .long   __nj_current_matrix_ptr_
