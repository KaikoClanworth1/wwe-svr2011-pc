"""Does a room's model stand between the match camera and a man? Before (texture rule) and after (the disc's sides), men on a grid of
25, the camera 120 to 450 away, 20 degrees to each side: py sight_lines.py <SYM unpacked> <mods folder> <room> .. (from the repo's root). The four rooms whose
camera keeps its heading are taken as looking from +z [not checked against the game]."""
import sys,collections,glob,math,numpy as np
sys.path.insert(0,'port/tools/sym/test'); import room_view as V
import svr08_stage as s8, sym_tables as T, os
U,MODS=sys.argv[1:3]
cam={}
for f in glob.glob(MODS+'/sym*/hctp.txt'):
    for l in open(f,encoding='utf8'):
        w=l.split()
        if w[:1]==['cam']: cam[int(w[1])]=({k:[float(v) for v in x.split(',')] for k,x in (q.split('=') for q in w[2:])})
down={120:11,122:8,134:8,123:10,124:9.5,136:9.5,125:11.5,126:19.5,132:16.5,138:9.5}
def hits(R,keep,e,p):
    d=p-e; L=np.linalg.norm(d); d=d/L
    a=R.tri[keep]; e1=a[:,1]-a[:,0]; e2=a[:,2]-a[:,0]; h=np.cross(d,e2); det=(e1*h).sum(1)
    with np.errstate(all='ignore'):
        f=1/det; s=e-a[:,0]; b=f*(s*h).sum(1); q=np.cross(s,e1); c=f*(q@d); z=f*(e2*q).sum(1)
    ok=(abs(det)>1e-9)&(b>=0)&(c>=0)&(b+c<=1)&(z>1)&(z<L-6)
    ix=np.flatnonzero(keep)[ok]
    return [(R.own[i],R.names[R.tex[i]]) for i in ix if R.tb.get(R.names[R.tex[i]]) is not None and (R.tb[R.names[R.tex[i]]][...,3]>200).mean()>.6]
for r in map(int,sys.argv[3:]):
    A,B=V.Room(U,r,True),V.Room(U,r); st=U+'/bg/stg_%04d'%r; dx,dz=T.offset(st)
    C=np.array([s8.tri_corners(q) for q in s8.hmd_read(open(st+'/00999.hmd','rb').read())]).reshape(-1,3,3)
    C=np.stack([dx-C[...,0],C[...,1],dz-C[...,2]],-1); n=np.cross(C[:,1]-C[:,0],C[:,2]-C[:,0]); n/=np.linalg.norm(n,axis=1)[:,None]+1e-9
    fl=C[(abs(n[:,1])>.9)]; pts=[]
    for x in np.arange(C[...,0].min()+10,C[...,0].max(),25):
        for z in np.arange(C[...,2].min()+10,C[...,2].max(),25):
            for t in fl:
                a,b,c=t; M=np.array([[b[0]-a[0],c[0]-a[0]],[b[2]-a[2],c[2]-a[2]]])
                if abs(np.linalg.det(M))<1e-6: continue
                u,v=np.linalg.solve(M,[x-a[0],z-a[2]])
                if u>=0 and v>=0 and u+v<=1:
                    y=a[1]+u*(b[1]-a[1])+v*(c[1]-a[1])
                    if -80<y<5: pts.append((x,y-10,z)); break
            else: pts.append((x,-10,z))
    turned=collections.Counter()
    for i in np.flatnonzero(A.one&~B.one&~B.w): turned[int(B.own[i]),B.names[B.tex[i]]]+=np.linalg.norm(B.n[i])/2
    print(r,'both sides now, drawn in play, over 2000 square units:',[(a,b,int(c)) for (a,b),c in turned.most_common() if c>2000])
    res=collections.Counter(); why=collections.Counter()
    for p in pts:
        p=np.array(p); pv=cam[r].get('pivot')
        h=np.array([p[0]-pv[0],0,p[2]-pv[2]]) if pv else np.array([0,0,1.]); h/=np.linalg.norm(h); a=math.radians(down.get(r,20.3))
        for D,t in [(D,t) for D in (120,180,260,340,450) for t in (-.35,0,.35)]:
            g=np.array([h[0]*math.cos(t)-h[2]*math.sin(t),0,h[0]*math.sin(t)+h[2]*math.cos(t)])
            e=p+D*(g*math.cos(a)+np.array([0,-math.sin(a),0])); q=[]
            for R in (A,B):
                k=~R.w&(~R.one|(np.einsum('ij,ij->i',R.tri[:,0]-e,R.n)>0)); q.append(hits(R,k,e,p))
            res[('seen','hidden')[bool(q[0])]+' -> '+('seen','hidden')[bool(q[1])]]+=1
            if q[1] and not q[0]:
                for m in set(q[1]): why[m]+=1
    print(r,len(pts),dict(res),[(int(a),b,c) for (a,b),c in why.most_common(6)],flush=True)
