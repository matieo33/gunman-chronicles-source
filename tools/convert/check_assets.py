# Compares the port with the original: sounds, textures of the maps, and what maps and models name but nobody shipped.
# python -I tools/convert/check_assets.py   (from the root of the repository; read only)
import struct,glob,os,re,zipfile,io,collections
O='original-retail/rewolf/'; P='C:/Dev/gunman_test/'
def tree(r): return {os.path.relpath(os.path.join(d,f),r).replace('\\','/').lower() for d,_,fs in os.walk(r) for f in fs}
print('paks/other folders in retail:',[p for p in glob.glob('original-retail/**/*.pak',recursive=True)],[d for d in os.listdir('original-retail') if os.path.isdir('original-retail/'+d)])
os_=tree(O+'sound'); ps=tree(P+'sound'); print('sounds original',len(os_),'port',len(ps),'missing in port',sorted(os_-ps)[:20])
# textures of the converted maps
mats=tree(P+'materials'); miss=collections.defaultdict(set); n=0; other=set()
maps=sorted(glob.glob(P+'maps/*.bsp'))
for m in maps:
    b=open(m,'rb').read(); lump=lambda i:struct.unpack_from('<2i',b,8+16*i)
    o,l=lump(43); names=[x.decode('latin1').lower() for x in b[o:o+l].split(b'\0') if x]
    o,l=lump(40)
    try: pak={x.lower() for x in zipfile.ZipFile(io.BytesIO(b[o:o+l])).namelist()}
    except Exception as e: pak=set()
    for t in names:
        n+=1; v=t.replace('\\','/')+'.vmt'
        if v not in mats and 'materials/'+v not in pak: miss[t].add(os.path.basename(m))
print('maps',len(maps),'textures checked',n,'missing',{k:len(v) for k,v in miss.items()})
# vmt -> vtf
bad=set()
for v in mats:
    if v.endswith('.vmt'):
        s=open(P+'materials/'+v,encoding='latin1').read().lower()
        for t in re.findall(r'"?\$(?:basetexture|bumpmap|detail|envmapmask)"?\s+"?([^"\s]+)',s):
            t=t.replace('\\','/'); t=t[:-4] if t.endswith('.vtf') else t
            if t+'.vtf' not in mats and not t.startswith('_rt') and t!='env_cubemap': bad.add((v,t))
print('vmt',sum(v.endswith('.vmt') for v in mats),'without picture',len(bad),sorted(bad)[:12])
# models, sprites, sounds named by the original maps
ent=collections.defaultdict(set)
for m in glob.glob(O+'maps/*.bsp'):
    b=open(m,'rb').read(); o,l=struct.unpack_from('<2i',b,4)
    for x in re.findall(r'"([^"\n]+\.(?:wav|mdl|spr))"',b[o:o+l].decode('latin1').lower()): ent[x.replace('\\','/').lstrip('/*!')].add(os.path.basename(m).lower())
ot=tree('original-retail/rewolf')
a=[(x,sorted(v)) for x,v in ent.items() if x not in ot and 'sound/'+x not in ot]
print('named by maps',len(ent),'\n missing in the ORIGINAL already',len(a)); [print('   ',x,v[:4]) for x,v in sorted(a)]
pt=tree(P+'original')|tree(P+'models') if os.path.isdir(P+'original') else tree(P+'models')
allp=tree(P); base={os.path.basename(x).rsplit('.',1)[0] for x in allp}
print(' in the original but not in the port:',[x for x in ent if (x in ot or 'sound/'+x in ot) and os.path.basename(x).rsplit('.',1)[0] not in base])
# sounds named by the models
ev=collections.defaultdict(set)
for m in glob.glob(O+'models/**/*.mdl',recursive=True):
    for x in re.findall(rb'[\x21-\x7e]{3,60}\.wav',open(m,'rb').read()): ev[x.decode().lower().replace('\\','/').lstrip('*/')].add(os.path.basename(m))
c=[(x,sorted(v)) for x,v in ev.items() if x not in os_]
print('sounds named by models',len(ev),'missing in the original',len(c)); [print('   ',x,v[:3]) for x,v in sorted(c)]
