/* ARM Thumb assembly: Cortex-M4, ARM EABI.
 * r0 = first integer argument; r1 = second; return result in r0.
 */
.syntax unified
.cpu cortex-m4
.thumb
.text
.align 2

.global calculate_damage
.type calculate_damage, %function
.thumb_func
calculate_damage:
    subs r0, r0, r1        /* attack - defense */
    cmp  r0, #1
    bge  1f
    movs r0, #1            /* minimum damage is 1 */
1:  bx   lr
.size calculate_damage, .-calculate_damage

.global update_health
.type update_health, %function
.thumb_func
update_health:
    subs r0, r0, r1        /* current HP - damage */
    cmp  r0, #0
    bge  2f
    movs r0, #0            /* don't allow negative HP */
2:  bx   lr
.size update_health, .-update_health

.global check_puzzle
.type check_puzzle, %function
.thumb_func
check_puzzle:
    cmp  r0, r1            /* guess == correct answer ? */
    bne  3f
    movs r0, #1
    bx   lr
3:  movs r0, #0
    bx   lr
.size check_puzzle, .-check_puzzle
