# The sleep pictures: where each came from

The works of art WxOS, and PxOS when its Sleep screen is Pictures, show
while the device sleeps (docs/wxos.md, "Sleep pictures"; docs/power.md,
"The sleep screen").

Each is by a maker who died more than 100 years ago, and each was taken from
a faithful reproduction of a flat work (a print or a drawing) that Wikimedia
Commons marks as public domain. None is under a Creative Commons licence that
asks for attribution. They are credited here all the same.

Each `KEY.cpp` is what `scripts/sleep_picture.py` made from the source named
in its header, with the arguments written there, its pixels deflated;
`KEY.png` is the same pixels to look at. To make one again, download the
source from its page below and run the command from the `.cpp` file's
header, with the source's path. `sleep_picture.py --repack KEY` writes
`KEY.cpp` again from `KEY.png` alone, and `--check` (run by
`host_test.sh`) fails unless every `KEY.cpp` inflates to its `KEY.png`.

## great-wave: Great Wave

- Title: The Great Wave off Kanagawa (Kanagawa oki nami ura), from the
  series Thirty-six Views of Mount Fuji
- Maker: Katsushika Hokusai (1760 to 1849)
- Year: about 1830 to 1832
- Page: https://commons.wikimedia.org/wiki/File:Tsunami_by_hokusai_19th_century.jpg
  (the Metropolitan Museum of Art's impression, JP1847)
- Licence on the page: "Public domain"
- Used: the 1,920 px wide rendering Commons serves of it; the right-hand
  part, the wave's crest with Fuji under it, cropped to 3:5.

## sudden-shower: Sudden Shower

- Title: Sudden Shower over Shin-Ōhashi Bridge and Atake (Ōhashi Atake no
  yūdachi), from the series One Hundred Famous Views of Edo
- Maker: Utagawa Hiroshige (1797 to 1858)
- Year: 1857
- Page: https://commons.wikimedia.org/wiki/File:Hiroshige_Atake_sous_une_averse_soudaine.jpg
  (from the Brooklyn Museum's online collection)
- Licence on the page: "Public domain"
- Used: the file as Commons holds it, 919 x 1,435 px; the print inside its
  margin, cropped to 3:5. The landscape of the set.

## peacock-skirt: Peacock Skirt

- Title: The Peacock Skirt, an illustration for Oscar Wilde's Salome
- Maker: Aubrey Beardsley (1872 to 1898)
- Year: 1894, as the page gives it (Salome's illustrations were published
  that year)
- Page: https://commons.wikimedia.org/wiki/File:The_Peacock_Skirt_-_Aubrey_Beardsley.jpg
  (from the Harvard Art Museums' collection)
- Licence on the page: "Public domain"
- Used: the file as Commons holds it, 730 x 1,002 px; inside the drawing's
  ruled frame, cropped to 3:5.

## Tried and dropped

- Gustave Doré's engravings for The Rime of the Ancient Mariner (1876):
  the fine hatching averages to gray at 480 x 800, and the dither turns
  the gray to noise, so the plate reads as mud.
- Albrecht Dürer's Melencolia I (1514): the same, and the Metropolitan
  Museum's reproduction on Commons is marked CC0, not public domain.
- Hiroshige's Fukagawa Susaki and Jūmantsubo (1857): the only copy found
  on Commons was a 500 px photograph.
