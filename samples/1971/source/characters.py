"""Build the cast, rig and animation library in glTF coordinates (front is -Z)."""
from geometry import ROOT, Mesh, plank, oval, pole, lathe, write_glb, np, json
from math import sin, cos, radians, tau
import struct

cast = {
    # shirt, lower garment, complexion, height, build
    "rafiq": ((52,78,101),(66,57,45),(150,89,51),1,1),
    "hasan": ((137,126,87),(52,72,68),(134,78,48),.98,.93),
    "patrol": ((116,109,66),(85,81,56),(151,96,60),1.01,1.05),
    "amina": ((42,97,96),(51,113,102),(158,92,53),.94,.97),
    "medic": ((222,210,177),(196,186,159),(133,78,44),.95,.94),
    "farmer": ((179,155,122),(54,80,87),(127,73,43),.98,1.12),
    "weaver": ((135,59,40),(173,96,47),(152,93,52),.92,1.09),
    "porter": ((78,100,77),(108,73,51),(119,68,38),1.02,.92)
}
clips = dict(idle=3,walk=.94,run=.74,sprint=.61,crouch=1.1,sneak=1.1,prone=1,crawl=1,
             aim=2,fire=.31,reload=1.7,switch=.56,hit=.35,down=.79,interact=1.1,
             jump=.66,vault=.64,swim=1.3,cover=2,wave=2)


def outfit(name,short):
    shirt,pants,skin,_,_ = cast[name]
    hair = (32,25,21)
    armed = name in ("rafiq","hasan","patrol")
    sari = name in ("amina","medic","weaver")
    bones,parts = {},{}

    def joint(key, parent, x,y,z):
        bones[key] = (parent,np.array([x,y,z]))
        parts[key] = Mesh()
        return parts[key]

    def cloth(mesh,profile,at,tint,flat=.78,mat="weave"):
        part = lathe(profile,20,color=tint,material=mat,angle=70)
        mesh.merge(part,at=at,scale=(1,1,flat))

    hip = joint("hips",None,0,.92,0)
    cloth(hip,[(.153,-.09),(.188,0),(.163,.114)],(0,.92,0),pants)
    torso = joint("torso","hips",0,1,0)
    cloth(torso,[(.184,-.055),(.165,.042),(.181,.059),(.174,.078),(.186,.108),
                 (.17,.134),(.213,.318),(.219,.394),(.174,.449),(.084,.473)],
          (0,1,0),shirt,.68)
    head = joint("head","torso",0,1.49,-.035)
    pole(torso,(0,1.42,0),(0,1.61,-.028),.07,skin)
    cloth(head,[(.056,0),(.086,.048),(.098,.103),(.091,.177),(.067,.204)],
          (0,1.508,-.052),skin,1.134,"paint")
    oval(head,(0,1.697,-.037),(.113,.079,.139),hair,2)
    oval(head,(0,1.649,.026),(.108,.113,.091),hair,2)
    for i in range(34):
        oval(head,(sin(i*2.4)*.081,1.684+sin(i)*.012,-.04+cos(i*2.4)*.107),
             (.029,.053,.027),hair,1,(0,0,i*17))
    for i in range(17):
        oval(head,(sin(i*2.4)*.054,1.737+sin(i)*.009,-.058+cos(i*2.4)*.065),
             (.039,.041,.046),(37,29,25),1,(0,0,-28))
    for s in (-1,1):
        oval(head,(s*.094,1.59,-.026),(.017,.036,.023),skin)
        oval(head,(s*.041,1.615,-.153),(.019,.007,.006),hair)
        oval(head,(s*.041,1.634,-.151),(.03,.005,.006),hair)
    oval(head,(0,1.594,-.164),(.017,.033,.024),skin)
    oval(head,(0,1.556,-.155),(.029,.006,.006),(99,48,32))
    if name in ("farmer","hasan","rafiq"):
        oval(head,(0,1.566,-.158),(.042,.009,.007),hair)
    if name=="patrol":
        cloth(head,[(.115,0),(.119,.042),(.084,.082),(.001,.087)],(0,1.676,-.036),shirt,1.22)
        oval(head,(0,1.686,-.163),(.122,.015,.082),pants)
    if sari:
        oval(head,(0,1.62,.12),(.074,.073,.06),hair,2)
        cloth(torso,[(.235,0),(.162,.24),(.22,.42),(.11,.535)],
              (0,1,.046),pants,.69)
        plank(torso,(.137,.57,.03),(-.036,1.249,-.137),"weave",(0,0,33),pants)
        plank(torso,(.021,.52,.034),(.033,1.254,-.14),"paint",(0,0,33),(193,153,75))
    if not armed:
        cloth(hip,[(.227,0),(.24,.041),(.201,.21),(.216,.32),(.172,.69),(.18,.77)],
              (0,.195,0),pants,1)
        cloth(hip,[(.241,0),(.241,.029)],(0,.219,0),(206,180,118),1)
    else:
        leather = (77,48,30)
        cloth(torso,[(.181,0),(.177,.065)],(0,.98,0),leather)
        for i in [-1,1]:
            plank(torso,(.064,.629,.03),(0,1.222,.137*i),"weave",(0,0,-36), (166,128,80))
            plank(torso,(.09,.135,.11),(.174*i,1.015,-.094),"weave",shade=leather)
        plank(torso,(.291,.253,.146),(-.129,1.04,.151),"weave",(0,0,-10),(131,105,66))
        plank(torso,(.307,.104,.157),(-.119,1.112,.162),"weave",(0,0,-10),(157,126,79))
        for x in (-.18,-.069):
            plank(torso,(.024,.147,.02),(x,1.056,.243),"paint",shade=leather)
        if name!="patrol":
            scarf = joint("scarf","torso",-.149,1.454,.104)
            cloth(torso,[(.163,0),(.187,.024),(.146,.051),(.159,.066),(.112,.111)],
                  (0,1.414,0),(255,255,255),.91,"scarf")
            for z in (-1,1):
                plank(scarf,(.119,.363,.04),(-.144,1.294,z*.159),"scarf",(-z*5,0,-7),uv=None)
                for i in range(7):
                    pole(scarf,(-.213+i*.015,1.12,z*.172),(-.213+i*.015,1.083,z*.178),.004,(121,33,19))
        gun = joint("grip","torso",.14,1.38,-.144)
        tip = -.79 if short else -1.15
        joint("muzzle","grip",.14,1.355,tip)
        plank(gun,(.065,.104,.57),(.14,1.338,-.409),"wood")
        plank(gun,(.061,.058,.46),(.14,1.379,-.514),"paint",shade=(54,52,47))
        pole(gun,(.14,1.361,-.52),(.14,1.361,tip),.023,(47,46,41))
        plank(gun,(.066,.18 if short else .13,.106),(.14,1.252,-.388),"paint",shade=(44,43,39))
    for s in (-1,1):
        tag = str(s)
        a = joint("arm"+tag,"torso",s*.206,1.387,0)
        elbow = (s*.208,1.158,-.26 if s<0 else -.154) if armed else (s*.235,1.1,0)
        wrist = ((.14,1.287,-.51) if s<0 else (.14,1.292,-.305)) if armed else (s*.23,.865,-.105)
        oval(a,(s*.199,1.38,0),(.078,.08,.096),shirt,2,mat="weave")
        pole(a,(s*.207,1.39,0),elbow,.082,shirt,"weave",.76,14)
        oval(a,elbow,(.074,.055,.071),shirt,2,mat="weave")
        pole(a,elbow,wrist,.059,skin,taper=.61,sides=12)
        oval(a,wrist,(.047,.048,.068),skin,2)
        if armed:
            for i in range(4):
                oval(a,(wrist[0]-.028*s,wrist[1]+.027,wrist[2]-.03+i*.021),(.018,.04,.012),skin)
        leg = joint("leg"+tag,"hips",s*.097,.905,0)
        shin = joint("shin"+tag,"leg"+tag,s*.097,.493,-.009)
        if armed:
            cloth(leg,[(.07,-.023),(.083,.041),(.074,.056),(.084,.075),(.112,.344),(.089,.458)],
                  (s*.097,.491,0),pants,1)
        cloth(shin,[(.049,0),(.068,.106),(.072,.124),(.06,.14),(.078,.216),
                    (.074,.289),(.068,.316),(.08,.341),(.075,.433)],
              (s*.097,.095,0),pants if armed else skin,1)
        oval(shin,(s*.097,.067,-.052),(.069,.07,.143),hair,2)
        pole(shin,(s*.097,.068,0),(s*.097,.225,0),.067,hair,taper=1.06)
    return bones,parts


def pose(clip,t,armed):
    phase,beat = t*tau,sin(t*tau/2)
    angles = {}
    height = .92
    crouch = clip in ("crouch","sneak","cover")
    prone = clip in ("prone","crawl","swim")
    stride = dict(walk=27,run=44,sprint=55,sneak=22,crawl=18,swim=16).get(clip,0)
    lean = 0
    if crouch: height,lean=.633,-24
    if prone: height,lean=.204,-82
    if clip=="down": height,lean=.92-t**2*.75,87*t
    if stride: height+=.04*abs(cos(phase))-.031
    angles["hips"] = (lean if prone or clip=="down" else 0,0,0)
    angles["torso"] = (0 if prone or clip=="down" else lean-3-stride*.22+1.6*sin(phase),
                       stride*.12*sin(phase),0)
    angles["head"] = (53 if prone else -lean*.54+stride*.13,4*cos(phase),0)
    if armed:
        angles["grip"] = (0,0,0)
        angles["scarf"] = (6+stride*.31*(1+sin(phase)),0,stride*.14*cos(phase))
    for s in (-1,1):
        swing = stride*s*cos(phase)
        bend = (88 if crouch else 8)+max(0,s*sin(phase))*stride*1.35
        thigh = (46 if crouch else 5)+swing+max(0,s*sin(phase))*stride*.48
        if clip in ("jump","vault"):
            thigh += (84 if s==1 else 28)*beat
            bend += 65*beat
        angles["leg"+str(s)] = (thigh,0,0)
        angles["shin"+str(s)] = (-bend,0,0)
        angles["arm"+str(s)] = (0 if armed else -swing*.77,0,0)
    if armed and clip in ("idle","walk","run","sprint","jump","interact","crouch","sneak","cover","swim"):
        angles["grip"] = (-38,0,0)
        angles["arm-1"] = (-28,0,0)
        angles["arm1"] = (-23,0,0)
    if clip=="wave": angles["arm1"] = (115,0,20+15*cos(phase))
    if clip=="aim": angles["torso"] = (0,0,0)
    if clip=="fire": angles["torso"] = (7*beat,0,0)
    if clip=="hit": angles["torso"] = (16*beat,0,8*beat)
    if clip=="interact": angles["torso"] = (-55*beat,0,0)
    if clip in ("reload","switch"):
        angles["torso"] = (-16*beat,13*beat,0)
        angles["arm1"] = (32*beat,0,0)
        angles["grip"] = (12*beat,20*beat,24*beat)
    return height,angles


def quaternion(x,y,z):
    a,b,c = [radians(i)*.5 for i in (x,y,z)]
    return [sin(a)*cos(b)*cos(c)+cos(a)*sin(b)*sin(c),
            cos(a)*sin(b)*cos(c)-sin(a)*cos(b)*sin(c),
            cos(a)*cos(b)*sin(c)+sin(a)*sin(b)*cos(c),
            cos(a)*cos(b)*cos(c)-sin(a)*sin(b)*sin(c)]


def bake(name,short=False):
    bones,parts = outfit(name,short)
    mesh = Mesh()
    # Preserve skin groups through the kit's vertex weld by reserving UV tiles.
    for index,m in enumerate(parts.values()):
        for p,n,uv,c in m.parts.values():
            for a in uv: a[:,0] += 16*index
        mesh.merge(m)
    path = ROOT/"models"/(("carbine" if short else name)+".glb")
    write_glb(path,mesh)
    raw = path.read_bytes()
    end = 20+struct.unpack_from("<I",raw,12)[0]
    doc = json.loads(raw[20:end])
    binary = bytearray(raw[end+8:])

    def append(values,kind,byte=False):
        a = np.array(values,dtype="u1" if byte else "<f4")
        view = dict(buffer=0,byteOffset=len(binary),byteLength=a.nbytes)
        doc["bufferViews"].append(view)
        binary.extend(a.tobytes())
        info = dict(bufferView=len(doc["bufferViews"])-1,componentType=5121 if byte else 5126,
                    type=kind,count=len(a))
        if kind=="SCALAR": info.update(min=[0],max=[float(a[-1])])
        doc["accessors"].append(info)
        return len(doc["accessors"])-1

    for p in doc["meshes"][0]["primitives"]:
        attr = p["attributes"]
        info = doc["accessors"][attr["TEXCOORD_0"]]
        off = doc["bufferViews"][info["bufferView"]]["byteOffset"]
        n = info["count"]
        uv = np.frombuffer(binary,dtype="<f4",count=n*2,offset=off).reshape(-1,2)
        joints = np.zeros((n,4),dtype=np.uint8)
        joints[:,0] = np.round(uv[:,0]/16)
        uv[:,0] -= 16*joints[:,0].astype(float)
        del uv
        attr["JOINTS_0"] = append(joints,"VEC4",True)
        attr["WEIGHTS_0"] = append([[1,0,0,0]]*n,"VEC4")
    nodes = doc["nodes"]
    nodes[0]["skin"] = 0
    indices = {b:i+1 for i,b in enumerate(bones)}
    inverse = []
    for key,(parent,pos) in bones.items():
        local = pos-bones[parent][1] if parent else pos
        nodes.append(dict(name=key,translation=local.tolist()))
        if parent: nodes[indices[parent]].setdefault("children",[]).append(indices[key])
        matrix = np.eye(4)
        matrix[3,:3] = -pos
        inverse.append(matrix.flatten())
    doc["scenes"][0]["nodes"].append(1)
    doc["skins"] = [dict(joints=list(indices.values()),skeleton=1,inverseBindMatrices=append(inverse,"MAT4"))]
    doc["animations"] = []
    for clip,length in clips.items():
        channels,samplers = [],[]
        frames = np.linspace(0,1,17)
        times = append(frames*length,"SCALAR")
        poses = [pose(clip,t,"grip" in indices) for t in frames]
        for key in ["offset"]+list(indices):
            if key=="offset":
                values = [[0,h,0] for h,_ in poses]
            elif key in poses[0][1]:
                values = [quaternion(*a[key]) for _,a in poses]
            else: continue
            translate = key=="offset"
            target = dict(node=1 if translate else indices[key],path="translation" if translate else "rotation")
            channels.append(dict(sampler=len(samplers),target=target))
            samplers.append(dict(input=times,output=append(values,"VEC3" if translate else "VEC4")))
        doc["animations"].append(dict(name=clip,channels=channels,samplers=samplers))
    doc["buffers"][0]["byteLength"] = len(binary)
    meta = json.dumps(doc,separators=(",",":")).encode()
    meta += b" "*(-len(meta)%4)
    path.write_bytes(struct.pack("<4sIII4s",b"glTF",2,28+len(meta)+len(binary),len(meta),b"JSON")+
                     meta+struct.pack("<I4s",len(binary),b"BIN\0")+binary)


if __name__=="__main__":
    for actor in cast: bake(actor)
    bake("rafiq",True)
