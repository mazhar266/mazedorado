"""Buildings, market, transport and wetland plants. All distances in metres."""
import random
from math import cos, sin, tau, degrees, atan2
from geometry import Mesh, save, pole, plank, oval, card, rot, cylinder, lathe, np

rng = random.Random(386)


def house(name, width, depth, roof, wall, sign=None):
    m = Mesh()
    w, d = width/2, depth/2
    # Open front doorway and a deep shaded veranda.
    plank(m,(width+.34,.16,depth+1.58),(0,.047,.57),"wall",shade=(144,145,131))
    for side in (-1,1):
        plank(m,(.13,2.77,depth),(w*side,1.43,0),wall)
        half = (w-.98)/2
        plank(m,(half*2,2.77,.12),((.98+half)*side,1.43,d),wall)
        for z in (-d,d,d+1.36):
            pole(m,(w*side,0,z),(w*side,2.91 if z<=d else 2.43,z),.075)
        # Recessed windows with hinged shutters.
        x = side*(.98+half)
        plank(m,(1.39,1.28,.074),(x,1.54,d+.092),"paint",shade=(23,30,27))
        for i in range(-3,4):
            plank(m,(.026,1.25,.04),(x+i*.195,1.54,d+.14),"paint",shade=(111,91,64))
        for s in (-1,1):
            plank(m,(.57,1.28,.062),(x+s*.954,1.54,d+.29),"wood",(0,-s*31,0),shade=(108,146,136))
            plank(m,(1.53,.1,.18),(x,1.54+s*.67,d+.14))
        plank(m,(.122,2.73,.19),(.99*side,1.45,d+.045))
        plank(m,(.088,2.52,.092),(1.6*side,1.26,d+1.33))
    plank(m,(width,2.77,.13),(0,1.43,-d),wall)
    plank(m,(2.08,.43,.16),(0,2.6,d),wall)
    plank(m,(width+.6,.16,.13),(0,2.37,d+1.35))
    for side in (-1,1):
        slope = atan2(1.34,d+.49)
        plank(m,(width+.97,.165,(d+.49)/cos(slope)),(0,3.54,(d+.49)*side/2),
              roof,(side*degrees(slope),0,0),uv=2.6)
        for x in (-w,w):
            c = [(x,2.75,0),(x,2.75,side*d),(x,4.14,0)]
            m.add("paint",c+c[::-1],color=(102,71,47))
    plank(m,(width+.86,.106,1.67),(0,2.64,d+.92),roof,(18,0,0))
    plank(m,(width+1,.15,.23),(0,4.21,0))
    if sign:
        plank(m,(3.75,.78,.11),(0,2.59,d+1.78),sign,uv=None)
        for x in (-2.4,2.4):
            for z in (-1.6,.64):
                plank(m,(2,.076,.57),(x,.87,z))
                for s in (-.88,.88):
                    plank(m,(.12,.76,.44),(x+s,.5,z))
    else:
        for i in range(3):
            lathe([(.128,0),(.23,.17),(.21,.32),(.096,.4),(.124,.46)],12,
                  (w-1.42+.45*i,.125,d+.46),color=(142,75+i*5,41),mesh=m)
    save(name,m)


def market():
    m = Mesh()
    for x in (-2,2):
        for z in (-1.12,1.12):
            pole(m,(x,0,z),(x,2.6,z),.065)
    plank(m,(4.62,.08,2.94),(0,2.56,0),"tin",(8,0,0))
    plank(m,(4,.83,1.23),(0,.415,0))
    for i in range(5):
        x = i*.77-1.54
        lathe([(.22,0),(.35,.25),(.35,.29)],12,(x,.83,0),color=(122,90,42),mesh=m)
        for j in range(17):
            oval(m,(x+rng.uniform(-.18,.18),1.132+rng.random()*.076,rng.uniform(-.18,.18)),
                 (.096,.083,.086),[(162,99,36),(93,108,31),(131,48,22)][i%3])
    save("stall",m)
    m = Mesh()
    for i in range(5):
        y = .117+i*.196
        for x in (-.55,.55):
            oval(m,(x+rng.uniform(-.06,.06),y,0),(.634,.157,.396),(153-i*3,132-i*3,84),2,(0,7*i,0),"weave")
    save("bags",m)
    m = Mesh()
    for i in range(13):
        pole(m,(i*.26,0,0),(i*.26,rng.uniform(.91,1.28),0),.043)
    for y in (.34,.837):
        pole(m,(-.13,y,.04),(3.3,y,.04))
    save("fence",m)
    m = Mesh()
    plank(m,(.88,.72,.69),(0,.36,0))
    for x in (-.394,.394):
        for z in (-.346,.346):
            plank(m,(.082,.77,.073),(x,.38,z))
    save("crate",m)
    m = Mesh()
    lathe([(.12,0),(.15,.06),(.075,.12),(.111,.32),(.053,.43)],14,color=(66,54,34),mesh=m)
    cylinder(.096,.199,16,(0,.127,0),color=(255,238,141),material="lamp",mesh=m)
    for side in (-1,1):
        pole(m,(side*.135,.031,0),(side*.106,.481,0),.011,(55,49,32))
    save("lantern",m)
    m = Mesh()
    plank(m,(.47,.05,.334),(0,.023,0),"paper",uv=None)
    save("book",m)
    m = Mesh()
    plank(m,(.59,.369,.29),(0,.195,0),"weave",shade=(188,174,128))
    for w,h in ((.22,.065),(.065,.22)):
        plank(m,(w,h,.015),(0,.2,.153),"paint",shade=(126,33,26))
    save("medicine",m)


def transit():
    m = Mesh()
    for s in (-1,1):
        grid, uv = [], []
        for y, width in ((-.17,.41),(.017,.84),(.53,1.11),(.64,1.15)):
            row, tex = [], []
            for t in np.linspace(-1,1,29):
                row.append([t*5.42,y+.75*t**4,s*width*(1-abs(t)**2.32)])
                tex.append((t*3,1-y))
            grid.append(row)
            uv.append(tex)
        m.grid("wood",grid,uv,flip=s<0,color=(98,81,69))
        m.grid("wood",grid,uv,flip=s>0)
    for i in range(-11,12):
        t = i/12
        plank(m,(.435,.072,2.022*(1-abs(t)**2.32)),(t*5.42,.352+.75*t**4,0),"wood",(0,0,25*t**3))
    for i in range(-4,5):
        x=i*.51
        for j in range(14):
            a,b=j*tau/28,(j+1)*tau/28
            pole(m,(x,.45+1.42*sin(a),1.04*cos(a)),(x,.45+1.42*sin(b),1.04*cos(b)),.026)
    for j in range(16):
        a,b=j*tau/32,(j+1)*tau/32
        plank(m,(3.91,.094,.295),(0,.45+1.42*sin((a+b)/2),1.04*cos((a+b)/2)),"straw",
              (90-degrees((a+b)/2),0,0))
    save("boat",m)
    m = Mesh()
    for i in range(21):
        plank(m,(3.76,.17,.37),(0,-.074,i*.389-3.89))
    for x in (-1.87,1.87):
        for z in (-3.82,0,3.82):
            pole(m,(x,-2,z),(x,.84,z),.084)
    save("jetty",m)
    m = Mesh()
    for i in range(16):
        plank(m,(.21,.11,2.44),(-5.66+.746*i,.135,0))
    for z in (-.72,.72):
        plank(m,(12,.127,.106),(0,.233,z),"paint",shade=(69,52,42))
    save("track",m)
    m = Mesh()
    for side in (-1,1):
        for y in (.1,2.65):
            plank(m,(15,.186,.17),(0,y,side*2.6),"paint",shade=(68,59,48))
        for i in range(6):
            x = i*3-7.5
            plank(m,(.17,2.56,.17),(x,1.36,side*2.6),"paint",shade=(75,64,52))
            if i<5:
                plank(m,(.153,3.92,.17),(x+1.5,1.36,side*2.6),"paint",(0,0,50*(-1)**i),(70,59,47))
    save("truss",m)


def grove():
    m = Mesh()
    for i in range(11):
        x,z = rng.uniform(-1,1),rng.uniform(-1,1)
        h = rng.uniform(4.5,8.7)
        lean = rng.uniform(-.18,.18)
        pole(m,(x,-.15,z),(x+h*lean,h,z),.058,(86,96,44),taper=.59)
        for j in range(1,13):
            y = j*h/13
            a = x+y*lean
            pole(m,(a,y,z),(a,y+.035,z),.063,(58,58,25))
            if j>5:
                side = (-1)**j
                b = a+side*.84
                pole(m,(a,y,z),(b,y+.48,z),.018,(79,86,39),taper=.19)
                card(m,"foliage",[(b-.82,y,z),(b+.82,y,z),(b+.91,y+1,z+.61),(b-.91,y+1,z+.61)],normal=(0,1,0))
    save("bamboo",m)
    m = Mesh()
    pole(m,(0,-.12,0),(.15,3.9,.05),.289,mat="bark",shade=(245,246,225),taper=.58)
    for i in range(15):
        a = i*2.4
        reach = rng.uniform(1,3.76)
        tip = np.array([reach*sin(a),rng.uniform(3.71,6.54),reach*cos(a)])
        pole(m,(.08,1.86+i*.111,0),tip,.113,mat="bark",shade=(220,221,216),taper=.22)
        for j in range(9):
            b = j*1.35
            c = tip+[sin(b)*1.45,rng.uniform(-.62,1.77),cos(b)*1.45]
            width = np.array([cos(b),0,-sin(b)])*1.59
            up = np.array([sin(b)*.98,1.34,cos(b)*.98])
            tint = rng.randrange(157,256)
            card(m,"foliage",[c-width-up,c+width-up,c+width+up,c-width+up],(tint,)*3,normal=(0,1,0))
    save("mango",m)
    for plant,h,count,length in [("palm",9,18,4.44),("banana",2.4,10,2.88)]:
        m = Mesh()
        pole(m,(0,-.1,0),(0,h,0),.215,mat="bark",shade=(244,238,185),taper=.63)
        for i in range(count):
            turn = rot(y=i*137.5)
            rise = rng.uniform(.72,2)
            along = np.linspace(0,1,13)
            points,uv = [],[]
            for t in along:
                p = (t*length,h+(t*rise-t*t*1.39)*length,0)
                width = .04+.51*sin(t*tau/2)**.47
                points.append([turn@(np.array(p)+[0,-abs(z)*.13,z*width]) for z in (-1,0,1)])
                uv.append([(t,0),(t,.5),(t,1)])
            mat = "palm" if plant=="palm" else "paint"
            tint = (246,241,207) if plant=="palm" else (rng.randint(48,88),rng.randint(87,130),38)
            m.grid(mat,points,uv,color=tint,flip=True)
            if plant=="banana": m.grid(mat,points,uv,color=tint)
        save(plant,m)
    for mat,size,height in (("grass",1.17,.54),("paddy",1.18,.96),("foliage",1.16,1.8)):
        m = Mesh()
        for i in range(16):
            p = rng.uniform(-1.6,1.6)
            q = rng.uniform(-1.6,1.6)
            for a in (i,i+1.57):
                delta = np.array([cos(a)*size/2,0,sin(a)*size/2])
                base = np.array([p,-.026,q])
                top = base + [.08,rng.uniform(.67,1.3)*height,0]
                card(m,mat,[base-delta,base+delta,top+delta,top-delta],normal=(0,1,0))
        save("jute" if mat=="foliage" else mat,m)


def belongings():
    # A two-wheeled cart, saris drying in the yard, and a collapsed tea stall.
    m = Mesh()
    for side in (-1,1):
        x = side*.98
        for i in range(24):
            a,b = i*tau/24,(i+1)*tau/24
            p,q = (x,.73+.69*cos(a),.69*sin(a)),(x,.73+.69*cos(b),.69*sin(b))
            pole(m,p,q,.062,(89,66,42))
            if i%2==0: pole(m,p,(x,.73,0),.032,(123,93,61))
        for y in (.89,1.04,1.19):
            plank(m,(.066,.116,2.4),(side*.794,y,0))
        for z in (-1.1,0,1.1):
            pole(m,(side*.79,.79,z),(side*.79,1.4,z),.045)
        pole(m,(side*.62,.754,0),(side*.62,.05,3.54),.068)
    pole(m,(-1.11,.73,0),(1.11,.73,0),.136)
    plank(m,(1.59,.097,2.5),(0,.786,0))
    for i in range(5):
        oval(m,((i%2-.5)*.64,1.075,i*.405-.98),(.32,.23,.55),(170,151,108),2,(0,21*i,0),"weave")
    save("cart",m)
    m = Mesh()
    for x in (-2.85,2.85):
        pole(m,(x,0,0),(x,2.48,0),.054)
        pole(m,(x,2.26,0),(0,2.019,0),.013)
    for i,color in enumerate([(130,53,36),(189,164,101),(54,109,112),(185,174,131)]):
        grid,uv=[],[]
        for j in range(9):
            row,coord=[],[]
            for k in range(25):
                x = (i-2)*1.32+.08+k*.047
                row.append([x,2.037+abs(x)*.082-j*.157,.062*cos(k*.85)+j*.014*sin(k*.38)])
                coord.append([k/24,j/8])
            grid.append(row)
            uv.append(coord)
        for flip in (False,True): m.grid("weave",grid,uv,color=color,flip=flip)
    save("line",m)
    m = Mesh()
    for i in range(7):
        plank(m,(.218,.111,3.27),(i*.57-1.6,.18+i*.033,.36),"wood",(2,i*11-33,-5))
    for x in (-1,1):
        pole(m,(x*1.7,0,-1.23),(x*1.64,2.03,-1.21),.074)
    plank(m,(4.36,.1,3.38),(.03,1.226,.022),"tin",(34,0,0),shade=(122,107,96))
    save("wreck",m)


def build():
    house("home",7,5,"tin","wall")
    house("hut",6,4,"straw","wood")
    house("school",13,7,"tin","wall","school")
    house("clinic",9,6,"tin","wood","clinic")
    house("station",11,6,"tin","wall","station")
    house("market",8,5,"straw","wood","market")
    m = Mesh()
    plank(m,(10,4,8),(0,2,0),"wall")
    oval(m,(0,4,0),(3.36,2.86,3.36),(164,166,135),3)
    for s in (-1,1):
        cylinder(.46,6.51,16,(s*4.74,0,3.73),mesh=m,color=(189,178,143))
        oval(m,(s*4.74,6.48,3.73),(.62,.95,.62),(69,93,76),2)
    for i in range(-2,3):
        plank(m,(1.21,2.46,.1),(i*1.8,1.23,4),"paint",shade=(42,56,46))
        oval(m,(i*1.8,2.42,4),(.608,.61,.09),(42,56,46),2)
    save("mosque",m)
    market()
    belongings()
    transit()
    grove()


if __name__ == "__main__":
    build()
