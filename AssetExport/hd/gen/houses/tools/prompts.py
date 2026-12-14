import os
here=os.path.dirname(os.path.abspath(__file__))
common=("This image is a sheet of small isometric building sprites from a 1990s Roman city-building game, enlarged, on a flat magenta "
"background. Repaint every building as high-definition, richly detailed, realistic painted game art, as if it were the same sprite drawn "
"at eight times the resolution: crisp individual roof tiles, stone and plaster texture, clean windows, doors and columns. Keep EXACTLY the "
"same layout: same image size, every building at the same position and size with the same outline, the same 2:1 isometric top-down "
"projection, the same roofs, walls, courtyards and openings in the same places, the same colours, light from the upper left. Each building "
"stands on a diamond-shaped plot: keep the plot's straight 2:1 edges and what lies along them (grass, pale paving). Do not add, remove, "
"move or redesign anything. Flat pure magenta (255,0,255) everywhere outside the sprites: no shadows, glow, text or borders on it. ")
spec={
'houses':"Top row: straw and reed huts on grass, from one open shelter to a large thatched communal hut, then small tiled cottages. "
 "Bottom row: cottages and long houses with brown tiled gable roofs, white plaster walls and a red painted base; the last two are square "
 "stone houses around a sunken courtyard with inward-sloping red tiled roofs. Grass is plain natural green, the same on every plot.",
'insulae':"Roman apartment blocks (insulae). Top row: yellow plaster blocks of three and four floors with rows of small windows, "
 "red tiled roofs around a light well, grey paving. Bottom row: the SAME large pale stone block four times, with tall arched entrances, "
 "a parapet and a flat roof terrace paved in a pink and cream chequer; only what stands on the roof differs (nothing, a small "
 "tiled hut, a long tiled loggia, a group of tiled rooms). Draw the block identically each time.",
'domus':"Roman town houses (domus): single-storey houses with orange terracotta tiled roofs around open inner courtyards and small green "
 "gardens, plaster walls, on a pale cream stone pavement that runs along the plot's edges.",
'villas':"Large Roman villas: several wings with orange terracotta tiled roofs, walled gardens with lawns, shrubs, stone tables and a "
 "small blue pool, colonnades, plaster and stone walls, on a pale cream stone pavement that runs along the plot's edges.",
'palaces':"Two Roman palaces: the SAME walled palace twice, with pale yellow stone outer walls, rows of narrow windows, square towers "
 "with pointed orange tiled caps, dark trees along the left wall, a gate in the right wall, grass at the foot of the walls. "
 "Only the inner garden court differs: the left one is open lawn, the right one is filled with extra tiled buildings and a small tower. "
 "Draw walls and towers identically."}
for k,v in spec.items():
    p=common+v; assert len(p)<=2000,(k,len(p)); open(f'{here}/prompt_{k}.txt','w').write(p); print(k,len(p))
