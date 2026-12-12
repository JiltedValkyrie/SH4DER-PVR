---
title: "High scores [hiscore]: a score table saved on the memory card"
tags: [effect, routine, hiscore, memory card, save, game]
updated: 2026-12-08
sources: [include/sh4der_hiscore.h, src/sh4der_hiscore.c, test/hiscore_test.c, wiki/reference.md "Hiscore tuning"]
---
# High scores [hiscore]: a score table saved on the memory card

**What you will learn:** how to keep a game's best scores in a table, save it on the Dreamcast's memory card, load it again at the next start, and show a small picture on the card's own screen.
**For:** a programmer whose game needs a high-score list and who does not want to write the save file by hand.

> **In plain words.** A high-score list is a short table: three initials and a score per row, best at the top. To keep it after the console is switched off, it is written as one small file on the memory card. That file has to carry a name and an icon, so the console's own file list shows it properly. It also has to survive bad luck: a card pulled out mid-save, a full card, or no card at all. This helper does those parts. Your game says what the file is called and how many rows it wants, and decides what the screen looks like.

## What it looks like

On the television, nothing by itself: your game draws its own score list from the table. On the memory card's small screen (48 by 32 pixels, black and white), the ready-made table drawing looks like this:

```
AAA  52300
JIL  48110
MAY  20500
```

## How to add it

1. **Describe the file once.** Fill a `sh4der_hiscore_file_t`. It does not change while the game runs.

   | Field | What to give |
   |---|---|
   | `name` | The file's name on the card, 12 characters at most |
   | `desc_short` | The short description in the console's file list, 16 characters at most |
   | `desc_long` | The long description, 32 characters at most |
   | `app_id` | Your program's name, 16 characters at most |
   | `magic` | Four characters of your own that begin the data. They mark the file as this game's and this version's |
   | `icon_pal` | The icon's 16 colours, each 16 bits: four bits each of alpha, red, green and blue |
   | `icon` | The icon, 32 by 32 pixels, 512 bytes. `sh4der_hiscore_icon_pack` makes it from 32 strings of 32 hexadecimal digits, one digit per pixel |

2. **Make the table and load it at boot.**

   ```c
   static sh4der_hiscore_t scores;

   sh4der_hiscore_init(&scores, 5);
   sh4der_hiscore_load(&scores, &file);
   ```

   The 5 is how many rows the table has. A missing file, a damaged one or another game's gives an empty table. If your rows carry extra bytes (step 4), check that they make sense after the load. If they do not, call `sh4der_hiscore_init` again to empty the table.

3. **At the end of a game, ask whether the score gets in.** `sh4der_hiscore_rank(&scores, score)` returns the row the score would take, with 0 as the best, or -1 when it does not enter the table. A score of 0 never enters. A score equal to one already in the table goes under it.

4. **Let the player enter initials, then put the score in.**

   ```c
   uint8_t extra[SH4DER_HISCORE_EXTRA] = { difficulty, level };
   sh4der_hiscore_insert(&scores, initials, score, extra);
   ```

   The initials are three characters, each a capital letter or a space. `extra` is five bytes per row that belong to your game: a difficulty, a level reached, a number of players. Pass `NULL` when you have none. The rows under the new one move down, and the last row falls off a full table.

5. **Save.** `sh4der_hiscore_save(&scores, &file);` Do this on a still screen. The card is slow, and the picture stops moving while it is written.

6. **Tell the player where the table is kept.** After a load or a save, `scores.status` is one of these:

   | Status | What it means |
   |---|---|
   | `SH4DER_HISCORE_OK` | The table is on the card |
   | `SH4DER_HISCORE_NO_CARD` | No memory card is plugged in. The table lasts until the console is switched off |
   | `SH4DER_HISCORE_FULL` | The card has no room for the file |
   | `SH4DER_HISCORE_FAILED` | The card refused the write |

7. **Show something on the card's screen (optional).** Write one function that draws the picture for the card plugged into a given controller port:

   ```c
   static void card_picture(unsigned port, uint8_t *pix, void *user) {
       sh4der_hiscore_lcd_table(pix, &scores);
   }
   ```

   Then call `sh4der_hiscore_screens(card_picture, NULL, now_seconds);` once per drawn frame. The picture arrives empty. It is 48 by 32 bytes, one per pixel, the top row first. The helper sends it only when it differs from what the card already shows.

   | Call | What it draws |
   |---|---|
   | `sh4der_hiscore_lcd_dot(pix, x, y)` | One pixel |
   | `sh4der_hiscore_lcd_text(pix, x, y, text, scale)` | Text with its top left corner at x, y. A scale of 2 doubles the size |
   | `sh4der_hiscore_lcd_text_mid(pix, y, text, scale)` | Text centred across the screen |
   | `sh4der_hiscore_lcd_table(pix, &scores)` | The first five rows as initials and a score |
   | `sh4der_hiscore_number(buffer, value)` | A number as text, for the calls above |

   The font is 4 pixels wide and 5 high. It has the digits, A to Z, and `- : . ! ? _`. A small `x` draws a small cross; other small letters draw as capitals.

8. **Build.** Compile `src/sh4der_hiscore.c` with your program.

## Variants

- **No card screen.** Skip step 7.
- **More than one table** (one per difficulty, for example). Use one file per table, each with its own name and magic. Or keep one table and store the difficulty in a row's extra bytes.
- **A longer list.** Up to `SH4DER_HISCORE_ROWS_MAX` rows. The card's screen shows the first five.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_HISCORE_ROWS_MAX` | 10 | Most rows in one table |
| `SH4DER_HISCORE_EXTRA` | 5 | Your game's own bytes per row |
| `SH4DER_HISCORE_HEAD` | 12 | Bytes at the start of the saved data: the magic, the row count and a checksum |
| `SH4DER_HISCORE_ROW` | 12 | Bytes per saved row |
| `SH4DER_HISCORE_DATA_MAX` | 132 | Bytes of saved data for the largest table |
| `SH4DER_HISCORE_LCD_W` | 48 | Width of the card's screen in pixels |
| `SH4DER_HISCORE_LCD_H` | 32 | Height of the card's screen in pixels |
| `SH4DER_HISCORE_LCD_BYTES` | 192 | Bytes of one picture as it is sent to the card |
| `SH4DER_HISCORE_SEND_S` | 1.0 | Least time between two pictures sent to the same card, in seconds |
| `SH4DER_HISCORE_CHECK_S` | 0.2 | How often a card's picture is drawn again to see whether it changed, in seconds |

## Pitfalls

- **Save on a still screen.** A save stalls the frame. Never save during play.
- **Change the magic when you change the table.** If a new version of your game has a different number of rows, or its extra bytes mean something else, give it a new magic. The old file then loads as an empty table. With the old magic it would load with the wrong meaning.
- **A table of a different size does not load.** The file is checked against the size you gave `sh4der_hiscore_init`.
- **The first card is the one used.** With several memory cards plugged in, the table is always loaded from and saved to the first one the console finds.
- **The initials are not a string.** They are three characters with no ending zero. Copy three bytes; do not print them with `%s`.
- **Scores past 999999 show as 999999** in the ready-made table drawing. The saved score is the full 32-bit number.
- **Your extra bytes are not checked for meaning.** The checksum catches a damaged file. It does not know that your difficulty must be 0, 1 or 2. Check after loading.

## Related

- [Menu logic [menu]](menu.md): the rules for a title menu or an options list.
- [Names](names.md): the effect names, and which kind of effect each one is.
