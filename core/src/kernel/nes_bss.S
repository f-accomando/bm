/*
 * nes_bss.S - Zero-initialized .bss storage for Native NES/SMB1 Engine
 */

#include "nes_smb.inc"

    .syntax unified
    .section .bss

    .align 4
    .global nes_bg_opaque
    .type   nes_bg_opaque, %object
nes_bg_opaque:
    .space  61440
    .size   nes_bg_opaque, 61440

    .align 4
    .global nes_fb
    .type   nes_fb, %object
nes_fb:
    .space  122880
    .size   nes_fb, 122880

    .align 4
    .global nes_x_idx
    .type   nes_x_idx, %object
nes_x_idx:
    .space  8192
    .size   nes_x_idx, 8192

    .align 4
    .global nes_x_frac
    .type   nes_x_frac, %object
nes_x_frac:
    .space  4096
    .size   nes_x_frac, 4096

    .align 4
    .global nes_row_tmp
    .type   nes_row_tmp, %object
nes_row_tmp:
    .space  4096
    .size   nes_row_tmp, 4096

    .align 4
    .global nes_level_tmp
    .type   nes_level_tmp, %object
nes_level_tmp:
    .space  1536
    .size   nes_level_tmp, 1536

    .align 4
    .global nes_ppu
    .type   nes_ppu, %object
nes_ppu:
    .space  PPU_SIZEOF
    .size   nes_ppu, PPU_SIZEOF

    .align 4
    .global nes_lvl
    .type   nes_lvl, %object
nes_lvl:
    .space  LVL_SIZEOF
    .size   nes_lvl, LVL_SIZEOF

    .align 4
    .global nes_ents
    .type   nes_ents, %object
nes_ents:
    .space  EMGR_SIZEOF
    .size   nes_ents, EMGR_SIZEOF

    .align 4
    .global nes_ctx
    .type   nes_ctx, %object
nes_ctx:
    .space  CTX_SIZEOF
    .size   nes_ctx, CTX_SIZEOF
