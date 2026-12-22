/* Minimal Game Boy Advance hardware definitions. */
#ifndef GBA_H
#define GBA_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed char s8;
typedef signed short s16;
typedef signed int s32;

#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))

#define REG_DISPCNT   REG16(0x04000000)
#define REG_DISPSTAT  REG16(0x04000004)
#define REG_VCOUNT    REG16(0x04000006)
#define REG_BGCNT(n)  REG16(0x04000008 + 2 * (n))
#define REG_BGHOFS(n) REG16(0x04000010 + 4 * (n))
#define REG_BGVOFS(n) REG16(0x04000012 + 4 * (n))
#define REG_WIN0H     REG16(0x04000040)
#define REG_WIN0V     REG16(0x04000044)
#define REG_WININ     REG16(0x04000048)
#define REG_WINOUT    REG16(0x0400004A)
#define REG_BLDCNT    REG16(0x04000050)
#define REG_BLDALPHA  REG16(0x04000052)
#define REG_BLDY      REG16(0x04000054)

#define REG_SOUND1CNT_L REG16(0x04000060)
#define REG_SOUND1CNT_H REG16(0x04000062)
#define REG_SOUND1CNT_X REG16(0x04000064)
#define REG_SOUND2CNT_L REG16(0x04000068)
#define REG_SOUND2CNT_H REG16(0x0400006C)
#define REG_SOUND3CNT_L REG16(0x04000070)
#define REG_SOUND3CNT_H REG16(0x04000072)
#define REG_SOUND3CNT_X REG16(0x04000074)
#define REG_SOUND4CNT_L REG16(0x04000078)
#define REG_SOUND4CNT_H REG16(0x0400007C)
#define REG_SOUNDCNT_L  REG16(0x04000080)
#define REG_SOUNDCNT_H  REG16(0x04000082)
#define REG_SOUNDCNT_X  REG16(0x04000084)
#define REG_FIFO_A      REG32(0x040000A0)
#define REG_DMA1SAD     REG32(0x040000BC)
#define REG_DMA1DAD     REG32(0x040000C0)
#define REG_DMA1CNT_H   REG16(0x040000C6)
#define REG_TM0CNT_L    REG16(0x04000100)
#define REG_TM0CNT_H    REG16(0x04000102)
#define REG_WAVE_RAM(n) REG32(0x04000090 + 4 * (n))

#define REG_KEYINPUT  REG16(0x04000130)
#define REG_IE        REG16(0x04000200)
#define REG_IF        REG16(0x04000202)
#define REG_WAITCNT   REG16(0x04000204)
#define REG_IME       REG16(0x04000208)

#define DISP_MODE0 0x0000
#define DISP_OBJ_1D 0x0040
#define DISP_BLANK 0x0080
#define DISP_BG0 0x0100
#define DISP_BG1 0x0200
#define DISP_BG2 0x0400
#define DISP_BG3 0x0800
#define DISP_OBJ 0x1000
#define DISP_WIN0 0x2000

#define KEY_A 0x001
#define KEY_B 0x002
#define KEY_SELECT 0x004
#define KEY_START 0x008
#define KEY_RIGHT 0x010
#define KEY_LEFT 0x020
#define KEY_UP 0x040
#define KEY_DOWN 0x080
#define KEY_R 0x100
#define KEY_L 0x200

#define PAL_BG   ((volatile u16 *)0x05000000)
#define PAL_OBJ  ((volatile u16 *)0x05000200)
#define VRAM_BG_TILES  ((volatile u32 *)0x06000000)
#define VRAM_OBJ_TILES ((volatile u32 *)0x06010000)
#define SCREENBLOCK(n) ((volatile u16 *)(0x06000000 + 0x800 * (n)))
#define OAM ((volatile u16 *)0x07000000)
#define SRAM ((volatile u8 *)0x0E000000)

void bios_vblank_wait(void);   /* crt0.s */

#endif
