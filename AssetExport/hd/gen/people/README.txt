NEW PEOPLE FROM THE TWO UPSCALED SHEETS (source\)

make_people.py   builds everything into out\ (PIL + numpy, same result each run).
                 One part only:  python make_people.py city   or   python make_people.py AF2KNFB
preview.py       draws preview\ (old above, new below) and checks sizes, empty pictures and leftover green.

out\LTLMEN1B     168 city pictures, 64 x 64: sets 0 27 54 81 110 137 166, picture = set + 3 * heading + step.
                 161-165 (the waving rioter and the rest) are not made: the sheets have no such pose. Keep the present ones.
out\RO2SWDA      178 pictures, 4 x the old size, from the Roman sheet.
out\AF2KNFB (= EG2SWDB), AR2SWDB, GM2SWDA, GL2SWDA (= BR2SWDA), HN2SWDB (= PA2SWDB)
                 178 pictures each, 4 x the old size: the brown man in each people's colours.

HOW
- Figures are cut by place, not by the printed numbers (those are garbled).
- Places 4, 9 and 14 of every row are blurred in the sheets; they borrow the neighbour whose old picture is most alike.
- Headings right-up, left-up and up are repainted as seen from behind (hair or helmet, closed collar, cloak over the back).
- Every figure stands on the old figure's feet, so nothing hops.
- Blades missing from the brown sheet are taken from the Roman in the same picture; crests of AR2SWDB and GL2SWDA too.

NOT POSSIBLE FROM THESE SHEETS
- Spears, bows, slings, horsemen, elephants. AR2SWDB holds a SPEAR in the old art; here it has a short sword.
- The hired-troop recolours (names ending in X).
- Round and oval shields: all shields are the sheets' tall one, in the old colours. In the right-hand headings the
  brown man wears a cloak in the shield's colour instead of carrying the shield.
