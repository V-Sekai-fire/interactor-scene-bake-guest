/*
 * SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
 * SPDX-License-Identifier: MIT
 */
	.section .rodata
	.balign 16
	.globl uastc_spirv, uastc_spirv_end, uastc_hdr_spirv, uastc_hdr_spirv_end
uastc_spirv:
	.incbin "uastc.spv"
uastc_spirv_end:
	.balign 16
uastc_hdr_spirv:
	.incbin "uastc_hdr.spv"
uastc_hdr_spirv_end:
