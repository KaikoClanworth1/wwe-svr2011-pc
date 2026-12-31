"""SYM's turning camera (CCamGame20) and ours in the Corridor: how much of the picture lies over the wall or past the floor."""
import math, numpy as np
RW,HW,RF=131.,45.,205.        # block's front, its top (= the black lid), the floor's outer edge
def share(eye,right,up,fwd,tx,ty0,ty1):
    # tx: half width, ty0 / ty1: bottom, top (tan). -> shares: wall+floor, lid, black over the lid / beside, black under the floor's edge
    X,Y=np.meshgrid(np.linspace(-tx,tx,320),np.linspace(ty0,ty1,240))
    d=fwd+X[...,None]*right+Y[...,None]*up
    n=np.zeros(5)
    ox,oy,oz=eye; dx,dy,dz=d[...,0],d[...,1],d[...,2]
    a=dx*dx+dz*dz;b=ox*dx+oz*dz;c=ox*ox+oz*oz-RW*RW;D=b*b-a*c
    t=np.where(D>0,(-b-np.sqrt(np.maximum(D,0)))/a,np.inf); y=oy+t*dy
    wall=(D>0)&(t>0)&(y<=HW)&(y>=0)
    tf=np.where(dy<0,-oy/np.where(dy<0,dy,1),np.inf); rf=np.where(np.isfinite(tf),np.hypot(ox+np.where(np.isfinite(tf),tf,0)*dx,oz+np.where(np.isfinite(tf),tf,0)*dz),1e9)
    floor=~wall&(rf<=RF)&(tf<np.where(wall,0,np.inf))
    tl=np.where(dy<0,(HW-oy)/np.where(dy<0,dy,1),np.inf); g=(tl>0)&np.isfinite(tl); rl=np.where(g,np.hypot(ox+np.where(g,tl,0)*dx,oz+np.where(g,tl,0)*dz),1e9)
    lid=~wall&(rl<=RW)
    floor&=~lid
    rest=~(wall|floor|lid)
    near=rest&(tf*np.hypot(dx,dz)<math.hypot(ox,oz)-RF+60)&np.isfinite(tf)
    m=lambda q:100*q.mean()
    mid=X[0].size//2
    col=lid[:,mid]|rest[:,mid]
    return dict(room=m(wall|floor),lid=m(lid),under=m(near),other=m(rest&~near),top_mid=100*(col&(Y[:,mid]>0)).mean(),low_mid=100*(near[:,mid]).mean())
def basis(theta):   # eye at +z looking to -z, down by theta; y up
    f=np.array([0,-math.sin(theta),-math.cos(theta)]);u=np.array([0,math.cos(theta),-math.sin(theta)]);return np.array([1.,0,0]),u,f
def men(S,r):
    h=min(math.pi/2,math.asin(min(1,S/2/r))); return [np.array([s*r*math.sin(h),10.,r*math.cos(h)]) for s in(-1,1)]
def sym(S,r,H):
    M=men(S,r); far=r; P=np.array([0,-.2*far,0.]); mz=M[0][2]
    th=math.atan2(22+.2*mz,mz) if mz>1 else .23; D=mz+120; pitch0=th
    F,Fy=1536*512/640,1536*.54
    for i in range(6000):
        R,U,W=basis(th); E=P-D*W
        sp=[]
        for m in M:
            v=m-E; z=v@W; sp.append((v@R*F/z, 2*(32-Fy*(v@U)/z), 10*F/z))
        x=(sp[0][0]+sp[1][0])/2; y=(sp[0][1]+sp[1][1])/2; dist=math.hypot(sp[0][0]-sp[1][0],sp[0][1]-sp[1][1]); rad=max(.5*(sp[0][2]+sp[1][2]+dist),1.7*sp[0][2])
        if rad>240: D+=D*(.001+.0006*(rad-240))
        if rad<235: D-=D*(.001+.0005*(235-rad))
        k=250/D; t=th
        # y > 0: the men are low in the picture -> the eye comes down (it swings about the point; dead band 30 lines)
        if y>30: t=th-.01*((y-30)/10)*k*1
        if y<-30: t=th+.01*((-y-30)/10)*k
        th+=.12*(t-th)
    z=np.mean([(m-E)@W for m in M])
    return dict(D=D,z=z,pitch=math.degrees(th),start=math.degrees(pitch0),eye=E,y=y,rad=rad,s=share(E,R,U,W,256/F,-(H/2-32)/Fy,(H/2+32)/Fy))
def ours(S,r,fy=4000.,asp=1.6,cap=1500.):
    M=men(S,r); T=(M[0]+M[1])/2+np.array([0,3.,0]); d=min(cap,max(100,(S+12)*2.5)); th=math.radians(11.25)
    R,U,W=basis(th);E=T-d*W; ty=600/fy
    return dict(D=d,eye=E,s=share(E,R,U,W,ty*asp,-ty,ty))
if __name__=='__main__':
    f=lambda s:' '.join('%s %5.1f'%(k,v) for k,v in s.items())
    for r in(150,175,195):
        for S in(25,60,100,142,200,300):
            if S>2*r: continue
            for H in(224,256):
                a=sym(S,r,H);print('r%d S%3d SYM h%d dist %4.0f pitch %4.1f (men on the axis %.1f) eye up %3.0f out %3.0f | %s | y %.0f rad %.0f'%(r,S,H,a['z'],a['pitch'],a['start'],a['eye'][1],a['eye'][2],f(a['s']),a['y'],a['rad']))
            for n,asp in(('4:3',4/3),('16:10',1.6)):
                b=ours(S,r,asp=asp);print('          ours %-5s dist %4.0f pitch 11.2 eye up %3.0f out %3.0f | %s'%(n,b['D'],b['eye'][1],b['eye'][2],f(b['s'])))
