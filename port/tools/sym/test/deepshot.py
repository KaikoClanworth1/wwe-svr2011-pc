"""py deepshot.py <run> [text in the picture's name, "burst"]: which update each picture shows (by time stamps against the 'sym: vehicle' lines), and how far off the vehicle he is there (nearest first). Good to a few updates: look at the picture too"""
import re,gzip,glob,sys
def op(f): return (gzip.open if f.endswith('.gz') else open)(f,'rt',encoding='utf-8',errors='replace')
def T(s): h,m,x=s.split(':'); return int(h)*3600+int(m)*60+float(x)
def look(run,want='deep'):
    R=f'E:/SvR2011 Work/hctp/runs/{run}/'
    g=op(glob.glob(R+'game.log*')[0]).read().splitlines(); u=op(glob.glob(R+'hctp_updates.log*')[0]).read().splitlines()
    n={}; pts=[]; off={}; out=[]
    for l in u:
        if m:=re.match(r'note (\d+) (sym: vehicle .*)',l): n.setdefault(m[2],int(m[1]))
        if m:=re.match(r'note (\d+) vehicle (\d+) at .*fighter (\d) .* (-?[\d.]+) off its outline',l): off.setdefault(int(m[1]),{})[m[2],m[3]]=float(m[4])
    for l in g:
        if (m:=re.match(r'\[\S+ ([\d:.]+)\].*?(sym: vehicle .*)',l)) and m[2] in n: pts.append((T(m[1]),n[m[2]]))
    for l in g:
        if (m:=re.match(r"\[\S+ ([\d:.]+)\].*script shot '([^']+)' -> (\S+)",l)) and want in m[2]:
            t=T(m[1]); a=max((p for p in pts if p[0]<=t),default=None); b=min((p for p in pts if p[0]>=t and (not a or p[1]>a[1])),default=None)
            if not a or not b: continue
            k=round(a[1]+(t-a[0])*(b[1]-a[1])/(b[0]-a[0])); out.append((m[2],m[3],k,off.get(k),a[1],b[1]))
    return out
if __name__=='__main__':
    for name, file, k, off, a, b in sorted(look(*sys.argv[1:]), key=lambda r: min((r[3] or {('', ''): 99}).values()))[:12]:
        print(f'{file} {name}: about update {k} (stamps {a} to {b}), ' + (', '.join(f'fighter {i} {q:.1f} off vehicle {v}' for (v, i), q in off.items()) if off else 'touches none'))
