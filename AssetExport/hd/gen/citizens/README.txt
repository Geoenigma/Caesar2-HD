SIX MORE CITIZENS, FOUR OF THEM WOMEN (sheet PEOPLE)

out\PEOPLE\000..143.png   64 x 64, picture = 24 * person + 3 * heading + step
   persons   0 matron (rose dress, olive wrap, hair up)      1 young woman (grey-blue dress, long dark hair)
             2 working woman (brown dress, apron, headscarf, basket)
             3 noble lady (plum wrap over her head, cream dress)
             4 workman (short plain tunic, sack on the shoulder)   5 old man in a long toga
   headings  0 right-up, 1 right, 2 right-down, 3 down, 4 left-down, 5 left, 6 left-up, 7 up
   steps     0 stride, 1 passing, 2 other stride (shown as 0 1 2 1)

TO PAINT THEM YOURSELF
   sheet\PEOPLE_sheet.png   all six, 24 x 6; sheet\PERSON_0..5.png: one person each, 8 x 3 (better for a drawing tool).
   Keep the layout, the flat green ground and the feet on the faint line.  Then, in this folder:
      python import_sheet.py my_sheet.png          the whole sheet
      python import_sheet.py my_person.png 2       only person 2
   Any overall size, PNG or JPEG.  The pictures so far are kept in source\out_<date>.
   No bright green clothes: green is taken out as ground.

HOW THEY WERE MADE
   model_citizens.py   builds and poses the figures and renders them with Blender, without a window.
   make_citizens.py    runs it, gives the renders the painted look, writes out, sheet and preview, checks the set.
                       "python make_citizens.py post" does the same without rendering again.
   Colours and shapes are the numbers in look0 .. look5 of model_citizens.py.
   make_citizens.py overwrites out\PEOPLE: do not run it after importing a sheet of your own.

preview\   PEOPLE_moving.webp (walking, beside citizen 137), PEOPLE_large.png, PEOPLE_64.png
