/* The files the player reads while starting, linked in (see osdep/resfs.c). */
	.section .rodata.resfs, "a"
	.macro resfile name, path
	.global \name
	.global \name\()_end
	.balign 32
\name:
	.incbin "\path"
\name\()_end:
	.byte 0
	.endm
	resfile res_input_conf, "res/input.conf"
	resfile res_menu_conf, "res/menu.conf"
	resfile res_subfont_ttf, "res/subfont.ttf"
