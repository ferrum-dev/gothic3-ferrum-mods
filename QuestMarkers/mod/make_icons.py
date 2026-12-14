# Generates the QuestMarkers images (own work, may be published with the mod).
import os
from PIL import Image, ImageDraw, ImageFont
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'images')
os.makedirs(out, exist_ok=True)
S = 4  # supersampling
def font(px):
    for f in ('arialbd.ttf', 'arial.ttf'):
        try: return ImageFont.truetype(f, px)
        except OSError: pass
    return ImageFont.load_default()
def marker(name, fill, glyph):
    n = 32 * S
    im = Image.new('RGBA', (n, n), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.ellipse((1*S, 1*S, 31*S, 31*S), fill=(0, 0, 0, 200))
    d.ellipse((3*S, 3*S, 29*S, 29*S), fill=fill)
    f = font(22*S)
    b = d.textbbox((0, 0), glyph, font=f)
    d.text(((n-(b[2]-b[0]))/2-b[0], (n-(b[3]-b[1]))/2-b[1]), glyph, font=f, fill=(20, 20, 20, 255))
    im.resize((32, 32), Image.LANCZOS).save(os.path.join(out, name))
marker('QM_Ready.png',   (80, 230, 80, 255),  '?')
marker('QM_Blocked.png', (255, 160, 40, 255), '?')
marker('QM_Running.png', (240, 220, 60, 255), '…')
marker('QM_Take.png',    (90, 170, 255, 255), '!')
# quest target: magenta crosshair (red is the player)
n = 32*S; im = Image.new('RGBA', (n, n), (0,0,0,0)); d = ImageDraw.Draw(im)
d.ellipse((1*S,1*S,31*S,31*S), fill=(0,0,0,200)); d.ellipse((3*S,3*S,29*S,29*S), fill=(205,80,230,255))
d.ellipse((8*S,8*S,24*S,24*S), outline=(255,255,255,255), width=3*S); d.ellipse((13*S,13*S,19*S,19*S), fill=(255,255,255,255))
im.resize((32,32), Image.LANCZOS).save(os.path.join(out, 'QM_Target.png'))
# quest target kinds (1.12.0): the same magenta disc, a symbol of what to do; order = qml::ETargetIcon from 1
def symfont(f, px):
    try: return ImageFont.truetype(f, px)
    except OSError: return font(px)
def target(name, glyph, fname='seguisym.ttf', px=19, dy=0):
    n = 32*S; im = Image.new('RGBA', (n, n), (0,0,0,0)); d = ImageDraw.Draw(im)
    d.ellipse((1*S,1*S,31*S,31*S), fill=(0,0,0,200)); d.ellipse((3*S,3*S,29*S,29*S), fill=(205,80,230,255))
    f = symfont(fname, px*S)
    b = d.textbbox((0, 0), glyph, font=f)
    d.text(((n-(b[2]-b[0]))/2-b[0], (n-(b[3]-b[1]))/2-b[1]+dy*S), glyph, font=f, fill=(20, 15, 25, 255))
    im.resize((32,32), Image.LANCZOS).save(os.path.join(out, name))
target('QM_T_Kill.png',    '\u2620', 'seguiemj.ttf', 19)      # skull: kill
target('QM_T_Fight.png',   '\u2694', 'seguiemj.ttf', 19)      # crossed swords: defeat, arena, sparring
target('QM_T_Drive.png',   '\U0001F3C3', 'seguisym.ttf', 19)  # runner: drive away
target('QM_T_Escort.png',  '\U0001F465', 'seguisym.ttf', 19)  # two people: bring / follow an NPC
target('QM_T_Place.png',   '\u2691', 'seguisym.ttf', 18)      # flag: where to bring / go
target('QM_T_Talk.png',    '\U0001F4AC', 'seguisym.ttf', 18)  # speech bubble: find and talk
target('QM_T_Item.png',    '\U0001F48E', 'seguisym.ttf', 18)  # gem: an item to find
target('QM_T_Plunder.png', '\U0001F4B0', 'seguisym.ttf', 19)  # money bag: rob
target('QM_T_Free.png',    '\U0001F3F0', 'seguisym.ttf', 18)  # castle: free a place
target('QM_T_Spell.png',   '\u2728', 'seguisym.ttf', 19)      # sparkles: cast a spell on
# player: white ring with red core
n = 32*S; im = Image.new('RGBA', (n, n), (0,0,0,0)); d = ImageDraw.Draw(im)
d.ellipse((2*S,2*S,30*S,30*S), fill=(0,0,0,220)); d.ellipse((5*S,5*S,27*S,27*S), fill=(255,255,255,255)); d.ellipse((10*S,10*S,22*S,22*S), fill=(220,30,30,255))
im.resize((32,32), Image.LANCZOS).save(os.path.join(out, 'QM_Player.png'))
# hover ring
im = Image.new('RGBA', (n, n), (0,0,0,0)); d = ImageDraw.Draw(im)
d.ellipse((1*S,1*S,31*S,31*S), outline=(255,255,255,255), width=3*S)
im.resize((32,32), Image.LANCZOS).save(os.path.join(out, 'QM_Ring.png'))
# backgrounds (stretched): panel and tooltip
Image.new('RGBA', (8, 8), (10, 8, 6, 215)).save(os.path.join(out, 'QM_Panel.png'))
Image.new('RGBA', (8, 8), (0, 0, 0, 255)).save(os.path.join(out, 'QM_Black.png'))
Image.new('RGBA', (8, 8), (255, 255, 255, 40)).save(os.path.join(out, 'QM_Hilite.png'))
print(sorted(os.listdir(out)))
# 1.13.15: already talked - grey disc with a tick (Segoe UI Symbol: Arial has no tick)
n = 32*S; im = Image.new('RGBA', (n, n), (0,0,0,0)); d = ImageDraw.Draw(im)
d.ellipse((1*S,1*S,31*S,31*S), fill=(0,0,0,200)); d.ellipse((3*S,3*S,29*S,29*S), fill=(150,150,150,255))
f = symfont('seguisym.ttf', 20*S); b = d.textbbox((0, 0), '\u2714', font=f)
d.text(((n-(b[2]-b[0]))/2-b[0], (n-(b[3]-b[1]))/2-b[1]), '\u2714', font=f, fill=(25,25,25,255))
im.resize((32,32), Image.LANCZOS).save(os.path.join(out, 'QM_Done.png'))
# 1.13.25: not yet (nothing to talk about now) - grey disc with an hourglass
n = 32*S; im = Image.new('RGBA', (n, n), (0,0,0,0)); d = ImageDraw.Draw(im)
d.ellipse((1*S,1*S,31*S,31*S), fill=(0,0,0,200)); d.ellipse((3*S,3*S,29*S,29*S), fill=(150,150,150,255))
f = symfont('seguisym.ttf', 18*S); b = d.textbbox((0, 0), '⌛', font=f)
d.text(((n-(b[2]-b[0]))/2-b[0], (n-(b[3]-b[1]))/2-b[1]), '⌛', font=f, fill=(25,25,25,255))
im.resize((32,32), Image.LANCZOS).save(os.path.join(out, 'QM_Later.png'))
