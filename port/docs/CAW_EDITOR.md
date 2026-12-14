# Edit Superstar (launcher, Saves tab)

This edits a Created Superstar's profile outside the game:
- name and short name;
- gender and weight class;
- the seven attributes;
- the height.

Code: `launcher/caw_edit.c`.
Test command: `SvR2011 Launcher.exe --edit-caw <saves folder> [<NNCreateSuperStar.cas> key=value...]`.
Picture of the window: `--capture saves <file.bmp> --caw-edit [<n>]`.

## Where a Created Superstar's profile is

A Created Superstar is `NNCreateSuperStar.cas`, plus its record in `SaveData.dat`.

The record is in two places:
- in the .cas at 0x1483C4;
- in SaveData.dat at 0x13FB8 + slot * 0x6BC (50 slots; the slot is the u16 at record +0x20).

The game shows and keeps **SaveData.dat's copy**:
- the CAW list and the editor's ATTRIBUTES page read it;
- when the player saves in the game's editor, the .cas record is rewritten from it.

In a real save the two copies are not byte-identical, so every field is written into both, one at a time.

| record offset | field | notes |
|---|---|---|
| +0x00..+0x06 | the 7 attributes, one byte each | shown + 1 (stored 0-99 = 1-100) |
| +0x08..+0x0E | the maximum attributes | set by the weight class; left alone |
| +0x20 | slot (u16) | never changed |
| +0x22 | name, ASCII, 68 bytes | the editor writes 31 characters at most |
| +0x391 | the name again, UTF-16BE | the .cas's copy only; SaveData.dat's copy is empty |
| +0xAA | short name, ASCII, 38 bytes | |
| +0xD0 | gender | 1 = diva |
| +0xD1 | weight class | 1 Cruiserweight, 2 Light heavyweight, 3 Heavyweight, 4 Super heavyweight |
| +0x6A0 | height slider, 0-255 = 5'3" .. 7'2" | .cas only (file 0x148A64); 155 = 6'4" |

Byte order of the attributes: grapple, submission, speed, technical, durability, charisma, strikes.
The game's page lists them as Grapple, Strikes, Submission, Durability, Technical, Speed, Charisma.

The weight in lbs isn't stored: the game's height panel works it out.

## Checksums

The .cas checksum (sub_828CBE28) is stored three times: at +12, +0x148FC8 and +0x148DBC.
- It sums the record region as plain bytes (sub_828CB7E8: record bytes 0..3075, except 2552..2555).
- So an edit moves the checksum by the change in the region's byte sum.

SaveData.dat holds that checksum again at record +0x65C. The game checks it: "Created Superstar save data is
damaged or missing" if it is wrong.

SaveData.dat's own checksum is at +0x18: the byte sum of 0x1C..0x812DC.

## How the launcher writes

- Refused while the game runs.
- Also refused while `Saves\.mount` holds files: the game didn't close, and its next start moves them back.
- Nothing is written if a checksum already disagrees. That's a damaged file, and the editor doesn't "fix" it.
- Values are kept to what the game's own editor allows:
  - attributes 1-100;
  - weight class 1-4;
  - height 0-255;
  - printable ASCII names.
- Both files are copied to `<game>\SaveBackups\<date time> (Superstar edit)` first.
- Both are written through a `.new` file. If SaveData.dat can't be written, the .cas is put back.

## Tested (13 Dec 2026)

The game's view, on a private copy of a test save:
- Attributes marked in each copy separately showed SaveData.dat's values, + 1, in the order above.
- Stored values over 99 are not clamped on the ATTRIBUTES page: 255 shows 256 and the bar overflows. OVERALL
  stops at 100. The editor offers 1-100 only.
- The height byte: six RIGHT presses moved 155 -> 161 (6'4" -> 6'5"). A stored 255 loads as 7'2".
- Weight class 1 shows Cruiserweight. 3 shows Heavyweight.

In-game proof, 13 Dec 2026 (launcher 3a3cc439, a private test save). The launcher edited Created Superstar 2
(name PROOF EDIT, short PROOF, Super heavyweight, height 230, attributes 91/82/73/64/55/46/100). Then:
- the game loaded it: "checksums agree (with SaveData.dat)";
- its list showed PROOF EDIT;
- the HEIGHT page showed 6'11" and Super Heavyweight;
- ATTRIBUTES showed Grapple 91, Strikes 82, Submission 73, Durability 64, Technical 55, Speed 46, Charisma 100,
  OVERALL 81;
- a one-on-one match with it against Kane ran 45 s with no crash, and the game quit cleanly.
