/*
 * SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
 * SPDX-License-Identifier: MIT
 * Files that the guest carries as text, each with a zero at its end.
 */
	.section .rodata
	.globl profiles_text, performer_script, performer_idle_script
profiles_text:
	.incbin "profiles.txt"
	.byte 0
performer_script:
	.incbin "performer.gd"
	.byte 0
performer_idle_script:
	.incbin "performer_idle.gd"
	.byte 0
